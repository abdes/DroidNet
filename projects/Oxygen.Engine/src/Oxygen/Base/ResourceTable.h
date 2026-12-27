//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <new>
#include <shared_mutex>
#include <utility>
#include <vector>

#include <Oxygen/Base/Detail/TableChecks.h>
#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ReadingDomain.h>
#include <Oxygen/Base/ResourceHandle.h>

namespace oxygen {

using HandleSet = std::vector<ResourceHandle>;

//! The old and the new handle of each item that has moved to another table.
using HandlePairs = std::vector<std::pair<ResourceHandle, ResourceHandle>>;

//! Keeps items of one kind, each at an address that never changes.
/*!
 Items are found by a handle, in constant time and without a lock. A handle of
 an item that was removed finds nothing, however often its place was used again.
 The same holds for a handle of another table.

 There are three ways to an item, from safe to fast:

 - **Locked**: `Read` and `Write`. Safe also for what is inside the item.
 - **Reading**: with a `ReadingScope`, or a `Held` item. The item stays in
   memory. Who may write into it has to be agreed between those who use it.
 - **Exclusive**: the caller knows that no other thread uses the table.

 Everything can be called from any thread, except what is exclusive, and the end
 of the table. Constructors and destructors of items run without a lock, so they
 may use the table.

 An item that has a function `OnRemoved()` is told as soon as nobody finds it
 any more. It may live on, for as long as somebody looks at it or holds it.

 ### How items lie in memory

 They lie in chunks of 512 places. A removed item leaves a hole, and the next
 new item takes the lowest one. Loops have no order that means anything.

 @see ReadingDomain, ResourceHandle
*/
// Threads read the directory, the chunks and their items without a lock. So
// these are plain pointers, and the table gives back their memory itself.
// NOLINTBEGIN(cppcoreguidelines-owning-memory)
// NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic)
// NOLINTBEGIN(portability-template-virtual-member-function)
template <typename T> class ResourceTable final : public ItemKeeper {
  static constexpr std::uint32_t kChunkSize = 512;
  static constexpr std::uint32_t kWordBits = 64;
  static constexpr std::uint32_t kWords = kChunkSize / kWordBits;
  static constexpr std::uint64_t kFullWord = ~std::uint64_t { 0 };
  using Bits = std::array<std::uint64_t, kWords>;

public:
  using ResourceTypeT = ResourceHandle::ResourceTypeT;
  using CustomT = ResourceHandle::CustomT;

  //! The items of one chunk that are live, for loops that share the work.
  class LiveItems {
  public:
    template <typename Visit> auto ForEach(const Visit& visit) const -> void
    {
      for (std::uint32_t word = 0; word < kWords; ++word) {
        auto* const first = items_ + (std::size_t { word } * kWordBits);
        if (live_.at(word) == kFullWord) {
          for (std::uint32_t i = 0; i < kWordBits; ++i) {
            visit(first[i]);
          }
          continue;
        }
        for (auto live = live_.at(word); live != 0; live &= live - 1) {
          visit(first[std::countr_zero(live)]);
        }
      }
    }

  private:
    friend class ResourceTable;
    LiveItems(T* const items, const Bits& live)
      : items_(items)
      , live_(live)
    {
    }
    T* items_;
    Bits live_;
  };

  //! An item that nobody can find yet.
  struct Prepared {
    ResourceHandle handle;
    T* item;
  };

  //! @param kind What the items are. It is in each handle.
  //! @param number Tells tables of the same kind apart. It is in each handle.
  //! @param readers All who look at the items. Tables that are looked at
  //! together have the same.
  ResourceTable(
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters): both are numbers.
    const ResourceTypeT kind, const CustomT number, ReadingDomain& readers)
    : readers_(readers)
    , kind_(kind)
    , number_(number)
  {
  }

  //! Destroys all items. By then nobody may use the table or hold an item.
  ~ResourceTable() override
  {
    // As always, the destructor of an item may use the table.
    readers_.CollectAllOf(*this);
    while (!IsEmpty()) {
      Clear();
      readers_.CollectAllOf(*this);
    }

    for (std::uint32_t number = 0; number < chunk_count_.load(); ++number) {
      auto* const chunk = ChunkAt(number);
      DCHECK_EQ_F(chunk->used_places, 0U,
        "a table ends while somebody holds an item of it");
      delete chunk;
    }
    for (auto& segment : segments_) {
      delete[] segment.load();
    }
  }

  OXYGEN_MAKE_NON_COPYABLE(ResourceTable)
  OXYGEN_MAKE_NON_MOVABLE(ResourceTable)

  [[nodiscard]] auto GetItemType() const noexcept -> ResourceTypeT
  {
    return kind_;
  }
  [[nodiscard]] auto GetReaders() const noexcept -> ReadingDomain&
  {
    return readers_;
  }
  [[nodiscard]] auto Size() const noexcept -> std::size_t
  {
    return live_count_.load(std::memory_order_relaxed);
  }
  [[nodiscard]] auto IsEmpty() const noexcept -> bool { return Size() == 0; }

  //=== Add and remove ===----------------------------------------------------//

  //! Make an item from these arguments.
  /*!
   If its constructor throws, the table is as it was.
  */
  template <typename... Args> auto Emplace(Args&&... args) -> ResourceHandle
  {
    return EmplaceWith([&](const ResourceHandle& /*handle*/) -> T {
      return T(std::forward<Args>(args)...);
    });
  }

  //! Make an item that knows its own handle.
  /*!
   @param make Gets the handle, and returns the item. Nobody finds the item by
   this handle before the call returns.
  */
  template <typename Make> auto EmplaceWith(Make&& make) -> ResourceHandle
  {
    const auto prepared = PrepareWith(std::forward<Make>(make));
    Publish(prepared.handle);
    return prepared.handle;
  }

  //! Make an item that nobody finds until it is published.
  /*!
   For whoever has more to do before others may see it. One of `Publish` and
   `Discard` has to follow.
  */
  template <typename Make> auto PrepareWith(Make&& make) -> Prepared
  {
    const auto place = TakePlace();
    const auto handle = HandleOf(place);
    auto* const memory = ItemAt(*place.chunk, place.at);
    try {
      ::new (static_cast<void*>(memory)) T(std::forward<Make>(make)(handle));
    } catch (...) {
      const std::scoped_lock lock(mutex_);
      GiveBack(place);
      throw;
    }
    return { .handle = handle, .item = memory };
  }

  auto Publish(const ResourceHandle& handle) -> void
  {
    // Whoever finds the item can remove it at once, and has to wait until all
    // of this is done.
    const std::scoped_lock lock(mutex_);
    const auto place = PlaceOf(handle);
    place.chunk->holds.at(place.at).store(1, std::memory_order_relaxed);
    place.chunk->tags.at(place.at).store(TagOf(handle));
    place.chunk->live.at(place.at / kWordBits).fetch_or(BitOf(place.at));
    live_count_.fetch_add(1, std::memory_order_relaxed);
  }

  auto Discard(const ResourceHandle& handle) -> void
  {
    Destroy(handle.Index());
  }

  //! One more owner of the item. Returns false when it has gone.
  auto Share(const ResourceHandle& handle) -> bool
  {
    ExpectNobodyElse();
    const std::scoped_lock lock(mutex_);
    const auto place = PlaceOf(handle);
    if (!IsLive(place, handle)) {
      return false;
    }
    ++place.chunk->owners.at(place.at);
    return true;
  }

  //! One owner less. Returns false when the item had gone already.
  /*!
   When the last owner lets go, nobody finds the item any more. It is destroyed
   when nobody can be looking at it.
  */
  auto Erase(const ResourceHandle& handle) -> bool
  {
    return LetOwnersGo(handle, Leaving::kOneOwner);
  }

  //! Remove all items, whoever owns them.
  auto Clear() -> void
  {
    const auto handles
      = LiveHandles(ReadingScope(readers_, "ResourceTable::Clear"));
    for (const auto& handle : handles) {
      LetOwnersGo(handle, Leaving::kAllOwners);
    }
  }

  [[nodiscard]] auto OwnerCount(const ResourceHandle& handle) const
    -> std::uint32_t
  {
    const std::scoped_lock lock(mutex_);
    const auto place = PlaceOf(handle);
    return IsLive(place, handle) ? place.chunk->owners.at(place.at) : 0;
  }

  [[nodiscard]] auto Contains(const ResourceHandle& handle) const -> bool
  {
    return IsLive(PlaceOf(handle), handle);
  }

  //=== Locked ===------------------------------------------------------------//

  //! Look at an item while nobody writes into it.
  /*!
   @param use Gets the item. It must not ask this table for a lock again.
   @return False when the item has gone. Then `use` is not called.
  */
  template <typename Use>
  auto Read(const ResourceHandle& handle, Use&& use) const -> bool
  {
    return WithLock<std::shared_lock<std::shared_mutex>>(
      handle, [&](const T& item) -> void { std::forward<Use>(use)(item); });
  }

  //! Change an item while nobody else looks at it with a lock.
  //! @copydetails Read
  template <typename Use>
  auto Write(const ResourceHandle& handle, Use&& use) -> bool
  {
    return WithLock<std::unique_lock<std::shared_mutex>>(
      handle, std::forward<Use>(use));
  }

  //! The lock of `Read` and `Write`, for whoever needs those of several items.
  /*!
   Other items may have the same one. It exists as long as the table.
  */
  [[nodiscard]] auto ContentLockOf(const ResourceHandle& handle) const
    -> std::shared_mutex&
  {
#ifndef NDEBUG
    detail::LockedAccessCheck::ExpectNone(this, handle.Index());
#endif
    return PlaceOf(handle).chunk->content;
  }

  //=== Reading ===-----------------------------------------------------------//

  //! The item, or null when it has gone. It stays for as long as the scope.
  [[nodiscard]] auto Find(
    const ReadingScope& scope, const ResourceHandle& handle) const -> T*
  {
    ExpectScopeOfReaders(scope);
    ExpectNobodyElse();
    return FindLive(handle);
  }

  //! Visit each item that is live from the beginning of the loop to its end.
  /*!
   One that is added or removed meanwhile may be visited or not.
  */
  template <typename Visit>
  auto ForEach(const ReadingScope& scope, const Visit& visit) const -> void
  {
    ForEachChunk(
      scope, [&](const LiveItems& items) -> void { items.ForEach(visit); });
  }

  //! The same, chunk by chunk, so that several threads can share the loop.
  template <typename Visit>
  auto ForEachChunk(const ReadingScope& scope, const Visit& visit) const -> void
  {
    ExpectScopeOfReaders(scope);
    ExpectNobodyElse();
    const auto chunks = chunk_count_.load(std::memory_order_acquire);
    for (std::uint32_t number = 0; number < chunks; ++number) {
      auto& chunk = *ChunkAt(number);
      // The bits first: while one of them is set, the items have their memory.
      if (const auto live = LiveBitsOf(chunk); CountOf(live) != 0) {
        visit(LiveItems(ItemAt(chunk, 0), live));
      }
    }
  }

  //! Keep one item in memory for any time. Empty when it has gone.
  [[nodiscard]] auto Hold(const ResourceHandle& handle) const -> Held<T>
  {
    const ReadingScope scope(readers_);
    auto* const item = Find(scope, handle);
    if (item == nullptr) {
      return {};
    }
    const auto place = PlaceOf(handle);
    auto& holds = place.chunk->holds.at(place.at);
    for (auto held = holds.load(); held != 0;) { // 0: it is going already
      if (holds.compare_exchange_weak(held, held + 1)) {
        // To hold an item is a matter of its place, and not of the table.
        return Held<T>(
          const_cast<ResourceTable&>(*this), // NOLINT(*-const-cast)
          handle.Index(), item);
      }
    }
    return {};
  }

  //! The handles of all items, in the order of `less`. Nothing moves.
  template <typename Less>
  [[nodiscard]] auto Sorted(const ReadingScope& scope, Less&& less) const
    -> HandleSet
  {
    auto handles = LiveHandles(scope);
    std::ranges::sort(handles, std::forward<Less>(less),
      [this](const ResourceHandle& handle) -> const T& {
        const auto place = PlaceOf(handle);
        return *ItemAt(*place.chunk, place.at);
      });
    return handles;
  }

  //=== Exclusive ===---------------------------------------------------------//

  //! The item, or null when it has gone.
  /*!
   It is good for as long as nobody removes it, which only the caller can know.
  */
  [[nodiscard]] auto FindExclusive(const ResourceHandle& handle) const -> T*
  {
    ExpectNobodyElse();
    return FindLive(handle);
  }

  //! Move all items into another table, in the order of `less`.
  /*!
   A loop over the other table is then as fast as it can be. All handles and
   pointers of this one are dead.

   @return For each item, its old handle and its new one.
  */
  template <typename Less>
  auto RearrangeExclusive(ResourceTable& to, Less&& less) -> HandlePairs
  {
    DCHECK_NE_F(&to, this, "a table cannot be rearranged into itself");
#ifndef NDEBUG
    const detail::AloneCheck::Claim alone_here(alone_);
    const detail::AloneCheck::Claim alone_there(to.alone_);
#endif
    HandlePairs pairs;
    pairs.reserve(Size());
    {
      const ReadingScope scope(readers_, "ResourceTable::RearrangeExclusive");
      for (const auto& old : Sorted(scope, std::forward<Less>(less))) {
        const auto moved = to.Emplace(std::move(*FindLive(old)));
        for (auto more = OwnerCount(old); more > 1; --more) {
          to.Share(moved);
        }
        pairs.emplace_back(old, moved);
      }
    }
    Clear();
    return pairs;
  }

  //=== For the readers and for those who hold an item ===--------------------//

  auto Destroy(const Item item) -> void override
  {
    const auto place = PlaceAt(static_cast<std::uint32_t>(item));
    std::destroy_at(ItemAt(*place.chunk, place.at));

    const std::scoped_lock lock(mutex_);
    auto handle = HandleOf(place);
    if (handle.Generation() == ResourceHandle::kGenerationMax) {
      // Never used again, so that no old handle finds something else.
      LeaveEmpty(place);
      return;
    }
    handle.NewGeneration();
    place.chunk->tags.at(place.at).store(FreeTagOf(handle));
    GiveBack(place);
  }

  auto LetGo(const Item item) -> void override
  {
    if (ReleaseHold(PlaceAt(static_cast<std::uint32_t>(item)))) {
      readers_.RetireLater(*this, item);
    }
  }

private:
  //=== Tags ===--------------------------------------------------------------//

  // The upper half of a handle: the kind of the item, the number of the table,
  // and how often the place was used. Each place has the tag of the handle that
  // finds its item, or the same with the free bit when there is nothing to
  // find. So one comparison says whether a handle is right.
  using Tag = std::uint32_t;
  static constexpr auto kIndexBits = 32U;
  static_assert(ResourceHandle::kIndexMax == ~std::uint32_t { 0 },
    "the index has to be the lower half of a handle");

  static auto TagOf(const ResourceHandle& handle) -> Tag
  {
    return static_cast<Tag>(handle.Handle() >> kIndexBits);
  }
  static auto FreeTagOf(ResourceHandle handle) -> Tag
  {
    handle.SetFree(true);
    return TagOf(handle);
  }

  //=== Chunks ===------------------------------------------------------------//

  struct ItemMemory {
    alignas(T) std::array<std::byte, sizeof(T)> bytes;
  };

  struct Chunk {
    explicit Chunk(const Tag first_tag)
    {
      for (auto& tag : tags) {
        tag.store(first_tag, std::memory_order_relaxed);
      }
    }
    ~Chunk() { delete[] items.load(); }
    OXYGEN_MAKE_NON_COPYABLE(Chunk)
    OXYGEN_MAKE_NON_MOVABLE(Chunk)

    std::array<std::atomic<std::uint64_t>, kWords> live {};
    std::array<std::atomic<Tag>, kChunkSize> tags {};
    // Those who hold the item, and one more for all owners together.
    std::array<std::atomic<std::uint32_t>, kChunkSize> holds {};
    std::atomic<ItemMemory*> items { nullptr };
    std::shared_mutex content; // for locked access

    // From here on under the mutex of the table.
    Bits taken {};
    std::array<std::uint32_t, kChunkSize> owners {};
    std::uint32_t used_places { 0 };
  };

  struct Place {
    Chunk* chunk; // null for a place that the table does not have
    std::uint32_t chunk_number;
    std::uint32_t at;
  };

  // The directory of chunks never moves either. Its segments double in size.
  using ChunkPointer = std::atomic<Chunk*>;
  static constexpr std::uint32_t kFirstSegment = 8;
  static constexpr std::uint32_t kSegments = 21; // enough for all indices

  struct InDirectory {
    std::uint32_t segment;
    std::uint32_t offset;
  };
  static auto WhereIs(const std::uint32_t chunk_number) -> InDirectory
  {
    const auto segment = static_cast<std::uint32_t>(
      std::bit_width((chunk_number / kFirstSegment) + 1) - 1);
    const auto before = kFirstSegment * ((1U << segment) - 1);
    return { .segment = segment, .offset = chunk_number - before };
  }

  static auto BitOf(const std::uint32_t at) -> std::uint64_t
  {
    return std::uint64_t { 1 } << (at % kWordBits);
  }
  static auto CountOf(const Bits& bits) -> std::uint32_t
  {
    std::uint32_t sum { 0 };
    for (const auto word : bits) {
      sum += static_cast<std::uint32_t>(std::popcount(word));
    }
    return sum;
  }
  static auto LiveBitsOf(const Chunk& chunk) -> Bits
  {
    Bits bits;
    std::ranges::transform(chunk.live, bits.begin(),
      [](const auto& word) -> std::uint64_t { return word.load(); });
    return bits;
  }
  static auto ItemAt(const Chunk& chunk, const std::uint32_t at) -> T*
  {
    auto* const items = chunk.items.load(std::memory_order_acquire);
    // NOLINTNEXTLINE(*-reinterpret-cast): it is the memory of an item.
    return std::launder(reinterpret_cast<T*>(items + at));
  }

  [[nodiscard]] auto ChunkAt(const std::uint32_t number) const -> Chunk*
  {
    if (number >= chunk_count_.load(std::memory_order_acquire)) {
      return nullptr;
    }
    const auto [segment, offset] = WhereIs(number);
    return segments_[segment].load(std::memory_order_acquire)[offset].load(
      std::memory_order_acquire);
  }
  [[nodiscard]] auto PlaceAt(const std::uint32_t index) const -> Place
  {
    return {
      .chunk = ChunkAt(index / kChunkSize),
      .chunk_number = index / kChunkSize,
      .at = index % kChunkSize,
    };
  }
  [[nodiscard]] auto PlaceOf(const ResourceHandle& handle) const -> Place
  {
    return PlaceAt(handle.Index());
  }
  // The handle that finds the item in this place, once it can be found.
  static auto HandleOf(const Place& place) -> ResourceHandle
  {
    const auto tag = place.chunk->tags.at(place.at).load();
    const auto index = (place.chunk_number * kChunkSize) + place.at;
    auto handle = ResourceHandle::FromHandle(
      (ResourceHandle::HandleT { tag } << kIndexBits) | index);
    handle.SetFree(false);
    return handle;
  }
  static auto IsLive(const Place& place, const ResourceHandle& handle) -> bool
  {
    return place.chunk != nullptr && !handle.IsFree()
      && place.chunk->tags[place.at].load() == TagOf(handle);
  }
  [[nodiscard]] auto FindLive(const ResourceHandle& handle) const -> T*
  {
    const auto place = PlaceOf(handle);
    return IsLive(place, handle) ? ItemAt(*place.chunk, place.at) : nullptr;
  }
  [[nodiscard]] auto LiveHandles(const ReadingScope& scope) const -> HandleSet
  {
    ExpectScopeOfReaders(scope);
    HandleSet handles;
    handles.reserve(Size());
    const auto places
      = chunk_count_.load(std::memory_order_acquire) * kChunkSize;
    for (std::uint32_t index = 0; index < places; ++index) {
      const auto place = PlaceAt(index);
      if (const auto handle = HandleOf(place); IsLive(place, handle)) {
        handles.push_back(handle);
      }
    }
    return handles;
  }

  //=== Places: taken and given back under the mutex ===----------------------//

  auto TakePlace() -> Place
  {
    ExpectNobodyElse();
    const std::scoped_lock lock(mutex_);
    const auto number = LowestChunkWithRoom();
    if (number == chunk_count_.load()) {
      AddChunk();
    }
    auto& chunk = *ChunkAt(number);
    if (chunk.items.load() == nullptr) {
      chunk.items.store(new ItemMemory[kChunkSize], std::memory_order_release);
    }
    const auto at = LowestZero(chunk.taken);
    chunk.taken.at(at / kWordBits) |= BitOf(at);
    chunk.owners.at(at) = 1;
    ++chunk.used_places;
    NoteRoomIn(number);
    return { .chunk = &chunk, .chunk_number = number, .at = at };
  }

  auto GiveBack(const Place& place) -> void
  {
    place.chunk->taken.at(place.at / kWordBits) &= ~BitOf(place.at);
    NoteRoomIn(place.chunk_number);
    LeaveEmpty(place);
  }
  static auto LeaveEmpty(const Place& place) -> void
  {
    if (--place.chunk->used_places == 0) {
      delete[] place.chunk->items.exchange(nullptr);
    }
  }

  auto AddChunk() -> void
  {
    ResourceHandle first(0, kind_);
    first.SetCustom(number_);
    auto chunk = std::make_unique<Chunk>(FreeTagOf(first));

    const auto number = chunk_count_.load();
    with_room_.resize((number / kWordBits) + 1);
    const auto [segment, offset] = WhereIs(number);
    if (segments_.at(segment).load() == nullptr) {
      segments_.at(segment).store(
        new ChunkPointer[std::size_t { kFirstSegment } << segment] {},
        std::memory_order_release);
    }
    segments_.at(segment).load()[offset].store(
      chunk.release(), std::memory_order_release);
    chunk_count_.store(number + 1, std::memory_order_release);
  }

  [[nodiscard]] auto LowestChunkWithRoom() const -> std::uint32_t
  {
    const auto word = std::ranges::find_if(
      with_room_, [](const auto bits) -> bool { return bits != 0; });
    if (word == with_room_.end()) {
      return chunk_count_.load();
    }
    return static_cast<std::uint32_t>(
      (std::distance(with_room_.begin(), word) * kWordBits)
      + std::countr_zero(*word));
  }
  static auto LowestZero(const Bits& bits) -> std::uint32_t
  {
    const auto word = std::ranges::find_if(
      bits, [](const auto value) -> bool { return value != kFullWord; });
    return static_cast<std::uint32_t>(
      (std::distance(bits.begin(), word) * kWordBits) + std::countr_one(*word));
  }
  auto NoteRoomIn(const std::uint32_t chunk_number) -> void
  {
    auto& word = with_room_.at(chunk_number / kWordBits);
    if (CountOf(ChunkAt(chunk_number)->taken) < kChunkSize) {
      word |= BitOf(chunk_number);
    } else {
      word &= ~BitOf(chunk_number);
    }
  }

  //=== Owners, holds and locks ===-------------------------------------------//

  enum class Leaving : std::uint8_t { kOneOwner, kAllOwners };

  auto LetOwnersGo(const ResourceHandle& handle, const Leaving leaving) -> bool
  {
    ExpectNobodyElse();
    const auto place = PlaceOf(handle);
    {
      const std::scoped_lock lock(mutex_);
      if (!IsLive(place, handle)) {
        return false;
      }
      auto& owners = place.chunk->owners.at(place.at);
      owners = leaving == Leaving::kAllOwners ? 0 : owners - 1;
      if (owners != 0) {
        return true;
      }
      place.chunk->tags.at(place.at).store(FreeTagOf(handle));
      place.chunk->live.at(place.at / kWordBits).fetch_and(~BitOf(place.at));
      live_count_.fetch_sub(1, std::memory_order_relaxed);
    }
    // The owners still have their hold, so it is there.
    if constexpr (requires(T& item) { item.OnRemoved(); }) {
      ItemAt(*place.chunk, place.at)->OnRemoved();
    }
    if (ReleaseHold(place)) {
      readers_.Retire(*this, handle.Index());
    }
    return true;
  }

  // True for the last one.
  static auto ReleaseHold(const Place& place) -> bool
  {
    return place.chunk->holds.at(place.at).fetch_sub(1) == 1;
  }

  template <typename Lock, typename Use>
  auto WithLock(const ResourceHandle& handle, Use&& use) const -> bool
  {
    ExpectNobodyElse();
    const ReadingScope scope(readers_);
    const auto place = PlaceOf(handle);
    if (place.chunk == nullptr) {
      return false;
    }
#ifndef NDEBUG
    const detail::LockedAccessCheck check(this, handle.Index());
#endif
    const Lock lock(place.chunk->content);
    if (!IsLive(place, handle)) {
      return false;
    }
    std::forward<Use>(use)(*ItemAt(*place.chunk, place.at));
    return true;
  }

  //=== Checks of a debug build ===-------------------------------------------//

  auto ExpectScopeOfReaders([[maybe_unused]] const ReadingScope& scope) const
    -> void
  {
    DCHECK_F(scope.IsOf(readers_),
      "the reading scope is not one of the readers of this table");
  }
  auto ExpectNobodyElse() const -> void
  {
#ifndef NDEBUG
    alone_.ExpectNobodyElse();
#endif
  }

  ReadingDomain& readers_;
  const ResourceTypeT kind_;
  const CustomT number_;

  std::array<std::atomic<ChunkPointer*>, kSegments> segments_ {};
  std::atomic<std::uint32_t> chunk_count_ { 0 };
  std::atomic<std::size_t> live_count_ { 0 };

  mutable std::mutex mutex_;
  std::vector<std::uint64_t> with_room_; // one bit for each chunk
#ifndef NDEBUG
  detail::AloneCheck alone_;
#endif
};
// NOLINTEND(portability-template-virtual-member-function)
// NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic)
// NOLINTEND(cppcoreguidelines-owning-memory)

} // namespace oxygen
