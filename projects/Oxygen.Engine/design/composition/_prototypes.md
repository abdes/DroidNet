# Composition: prototypes

- **Purpose:** Code that was tried and works, to begin the implementation with.
  It is deleted together with [what the code does today](_today.md), when the
  design is built.
- **Reviewed:** Not yet

[What was tried](#what-was-tried) · [What is missing](#what-is-missing) ·
[Readers](#readers) · [ResourceTable](#resourcetable) ·
[Composition](#composition) · [The stress test](#the-stress-test)

The [design](README.md) decides, and not this code. It stands alone, without
anything from the engine, and does the difficult parts: finding without a lock,
destroying at the right moment, and checking what a component needs while others
change the same thing. It is written for C++20.

## What was tried

The stress test below runs 21 threads on the same tables and things. They add,
remove, replace, find, loop, lock, hold and copy at once. It was compiled with
MSVC for x64, with optimization, and once more with AddressSanitizer. In up to
20 seconds, millions of items were made, and each was destroyed exactly once, by
a thread that may do so.

The test can fail. With readers that do not wait, and with a lamp that is shared
without its place, it says so at once.

| Part                            | Decisions that it shows                                                                                             |
| ------------------------------- | ------------------------------------------------------------------------------------------------------------------- |
| [Readers](#readers)             | An item is destroyed when nobody can be looking at it. A scope can end on another thread                            |
| [ResourceTable](#resourcetable) | Items never move. An old handle finds nothing, and neither does one of another table                                |
| [Composition](#composition)     | An entry keeps its type. Components are made and destroyed without a lock. They are shared only with what they need |

## What is missing

This is in the design, and not in the code:

- The thing that decides: `Allows`, and what it always has.
- The ComponentStore, who has what, and to which thread it belongs.
- To clone, the type description, and `HoldComponent` and the locked access for
  a component.
- The kind of an item in a handle, the checks of a debug build, the warning
  about scopes that stay open, and `RearrangeExclusive`.
- Real error messages. The prototype gives an outcome, and the engine throws
  with the names.

What to look at when it is taken over:

- **A component is in its table a moment before it is in its thing.** A loop
  over the table can meet it before it knows what it needs. The design wants it
  to be found only when it is ready. `EmplaceWith` is the place to do it.
- `UpdateDependencies` gets a `std::function`. The engine has a way of its own
  for this, and keeps it.
- An entry has a `std::vector` for what its type needs. That belongs in the type
  description, once for each type.
- The store of the time in `ReadingScope`, and the changes of `state` and
  `live`, have to stay sequentially consistent. Everything rests on this order.

## Readers

```cpp
#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <limits>
#include <mutex>
#include <utility>
#include <vector>

// Whoever keeps items that others may still look at after their removal.
class ItemKeeper {
public:
  virtual ~ItemKeeper() = default;
  virtual auto Destroy(std::uint64_t item) -> void = 0;
};

class ReadingDomain {
public:
  ReadingDomain() = default;
  ReadingDomain(const ReadingDomain&) = delete;
  auto operator=(const ReadingDomain&) -> ReadingDomain& = delete;

  ~ReadingDomain()
  {
    Collect();
    for (auto* record = records_.load(); record != nullptr;) {
      delete std::exchange(record, record->next);
    }
  }

  // The item can no longer be found. It is destroyed when no scope is open that
  // could have found it. Only a thread that may run destructors collects.
  auto Retire(ItemKeeper& keeper, std::uint64_t item, bool collect) -> void
  {
    {
      const std::scoped_lock lock(mutex_);
      retired_.push_back({ &keeper, item, now_.fetch_add(1) });
    }
    if (collect) {
      Collect();
    }
  }

  auto Collect() -> void
  {
    for (;;) {
      Retired next {};
      {
        const std::scoped_lock lock(mutex_);
        if (retired_.empty() || retired_.front().when >= OldestScope()) {
          return;
        }
        next = retired_.front();
        retired_.pop_front();
      }
      next.keeper->Destroy(next.item); // without the lock: it may use us again
    }
  }

  // The keeper ends. By then nobody looks at its items.
  auto CollectAllOf(ItemKeeper& keeper) -> void
  {
    std::vector<Retired> leaving;
    {
      const std::scoped_lock lock(mutex_);
      std::erase_if(retired_, [&](const Retired& retired) {
        if (retired.keeper != &keeper) {
          return false;
        }
        leaving.push_back(retired);
        return true;
      });
    }
    for (const auto& retired : leaving) {
      keeper.Destroy(retired.item);
    }
  }

  auto WaitingCount() -> std::size_t
  {
    const std::scoped_lock lock(mutex_);
    return retired_.size();
  }

private:
  friend class ReadingScope;

  // Belongs to a scope and not to a thread, so a scope can end elsewhere.
  struct alignas(64) Record {
    std::atomic<std::uint64_t> since { 0 }; // 0: no scope is open
    std::atomic<bool> used { true };
    Record* next { nullptr };
  };
  struct Retired {
    ItemKeeper* keeper { nullptr };
    std::uint64_t item { 0 };
    std::uint64_t when { 0 };
  };

  auto OldestScope() const -> std::uint64_t
  {
    auto oldest = std::numeric_limits<std::uint64_t>::max();
    for (auto* r = records_.load(); r != nullptr; r = r->next) {
      if (const auto since = r->since.load(); since != 0 && since < oldest) {
        oldest = since;
      }
    }
    return oldest;
  }

  static inline std::atomic<std::uint64_t> next_id_ { 1 };

  std::atomic<Record*> records_ { nullptr };
  std::atomic<std::uint64_t> now_ { 1 };
  const std::uint64_t id_ { next_id_.fetch_add(1) };
  std::mutex mutex_;
  std::deque<Retired> retired_;
};

class ReadingScope {
public:
  explicit ReadingScope(ReadingDomain& domain)
    : record_(TakeRecord(domain))
  {
    // Must stay sequentially consistent: either a removal sees this scope, or
    // this scope sees the removal.
    record_->since.store(domain.now_.load());
  }
  ReadingScope(ReadingScope&& other) noexcept
    : record_(std::exchange(other.record_, nullptr))
  {
  }
  ReadingScope(const ReadingScope&) = delete;
  auto operator=(const ReadingScope&) -> ReadingScope& = delete;
  auto operator=(ReadingScope&&) -> ReadingScope& = delete;

  ~ReadingScope()
  {
    if (record_ != nullptr) {
      record_->since.store(0, std::memory_order_release);
      record_->used.store(false, std::memory_order_release);
    }
  }

private:
  using Record = ReadingDomain::Record;

  static auto TryTake(Record& record) -> bool
  {
    auto expected = false;
    return !record.used.load(std::memory_order_relaxed)
      && record.used.compare_exchange_strong(expected, true);
  }

  static auto TakeRecord(ReadingDomain& domain) -> Record*
  {
    // The record that this thread used last is nearly always free. The id, and
    // not the address, says whether it is of this domain.
    thread_local Record* last { nullptr };
    thread_local std::uint64_t last_domain { 0 };
    if (last_domain == domain.id_ && TryTake(*last)) {
      return last;
    }
    last_domain = domain.id_;
    for (auto* r = domain.records_.load(); r != nullptr; r = r->next) {
      if (TryTake(*r)) {
        return last = r;
      }
    }
    auto* record = new Record;
    record->next = domain.records_.load();
    while (!domain.records_.compare_exchange_weak(record->next, record)) { }
    return last = record;
  }

  Record* record_;
};
```

## ResourceTable

```cpp
#pragma once

#include <algorithm>
#include <bit>
#include <cstddef>
#include <memory>
#include <new>
#include <shared_mutex>

#include "readers.h"

struct Handle {
  std::uint32_t place { ~0U };
  // The number of the table, then a count: odd while an item is there.
  std::uint32_t state { 0 };
  auto operator==(const Handle&) const -> bool = default;
};

template <typename T> class ResourceTable final : public ItemKeeper {
  static constexpr std::uint32_t kChunkSize = 512;
  static constexpr std::uint32_t kWords = kChunkSize / 64;
  static constexpr std::uint32_t kCountMask = 0xFFFFFF;

  struct Raw {
    alignas(T) std::byte bytes[sizeof(T)];
  };
  struct Chunk {
    explicit Chunk(std::uint32_t table_number)
    {
      for (auto& s : state) {
        s.store(table_number << 24);
      }
    }
    ~Chunk() { delete[] items.load(); }

    std::atomic<std::uint64_t> live[kWords] {}; // can be found
    std::atomic<std::uint32_t> state[kChunkSize] {};
    std::atomic<std::uint32_t> holds[kChunkSize] {}; // 1 for the owners
    std::atomic<Raw*> items { nullptr };
    std::shared_mutex content; // for locked access
    // From here on under the mutex of the table.
    std::uint64_t taken[kWords] {};
    std::uint32_t owners[kChunkSize] {};
    std::uint32_t count { 0 };
  };

public:
  // Keeps one item, and holds up nothing else.
  class Held {
  public:
    Held() = default;
    Held(Held&& other) noexcept
      : table_(std::exchange(other.table_, nullptr))
      , place_(other.place_)
      , item_(std::exchange(other.item_, nullptr))
    {
    }
    auto operator=(Held&& other) noexcept -> Held&
    {
      std::swap(table_, other.table_);
      std::swap(place_, other.place_);
      std::swap(item_, other.item_);
      return *this;
    }
    ~Held()
    {
      if (table_ != nullptr) {
        table_->LetGo(place_, false);
      }
    }
    explicit operator bool() const { return item_ != nullptr; }
    auto operator->() const -> T* { return item_; }
    auto operator*() const -> T& { return *item_; }

  private:
    friend class ResourceTable;
    Held(ResourceTable* table, std::uint32_t place, T* item)
      : table_(table)
      , place_(place)
      , item_(item)
    {
    }
    ResourceTable* table_ { nullptr };
    std::uint32_t place_ { 0 };
    T* item_ { nullptr };
  };

  explicit ResourceTable(ReadingDomain& readers, std::uint32_t number = 0)
    : readers_(readers)
    , number_(number)
  {
  }
  ~ResourceTable() override
  {
    readers_.CollectAllOf(*this);
    for (std::uint32_t c = 0; c < chunk_count_.load(); ++c) {
      auto* chunk = ChunkAt(c);
      ForEachLive(*chunk, [&](std::uint32_t at) { ItemAt(*chunk, at)->~T(); });
      delete chunk;
    }
    for (auto& segment : segments_) {
      delete[] segment.load();
    }
  }
  ResourceTable(const ResourceTable&) = delete;
  auto operator=(const ResourceTable&) -> ResourceTable& = delete;

  template <typename... Args> auto Emplace(Args&&... args) -> Handle
  {
    return EmplaceWith([&](void* memory, Handle /*handle*/) {
      ::new (memory) T(std::forward<Args>(args)...);
    });
  }

  // `make` constructs the item in the memory that it gets, without a lock. It
  // is told the handle, by which nobody can find the item yet.
  template <typename Make> auto EmplaceWith(Make&& make) -> Handle
  {
    const auto [chunk, chunk_number, at] = TakePlace();
    const Handle handle {
      .place = chunk_number * kChunkSize + at,
      .state = chunk->state[at].load(std::memory_order_relaxed) + 1,
    };
    try {
      make(&chunk->items.load(std::memory_order_relaxed)[at], handle);
    } catch (...) {
      const std::scoped_lock lock(mutex_);
      GiveBack(*chunk, chunk_number, at);
      throw;
    }
    chunk->holds[at].store(1, std::memory_order_relaxed);
    chunk->state[at].store(handle.state);
    chunk->live[at / 64].fetch_or(Bit(at));
    return handle;
  }

  // One more owner. False when the item has gone.
  auto Share(Handle handle) -> bool
  {
    const std::scoped_lock lock(mutex_);
    const auto [chunk, at] = PlaceOf(handle);
    if (!IsRight(chunk, at, handle)) {
      return false;
    }
    ++chunk->owners[at];
    return true;
  }

  // One owner less. With the last one, nobody finds the item from now on. It is
  // destroyed when nobody can be looking at it.
  auto Erase(Handle handle) -> bool
  {
    {
      const std::scoped_lock lock(mutex_);
      const auto [chunk, at] = PlaceOf(handle);
      if (!IsRight(chunk, at, handle)) {
        return false;
      }
      if (--chunk->owners[at] != 0) {
        return true;
      }
      chunk->state[at].store(handle.state + 1);
      chunk->live[at / 64].fetch_and(~Bit(at));
    }
    LetGo(handle.place, true);
    return true;
  }

  auto OwnerCount(Handle handle) const -> std::uint32_t
  {
    const std::scoped_lock lock(mutex_);
    const auto [chunk, at] = PlaceOf(handle);
    return IsRight(chunk, at, handle) ? chunk->owners[at] : 0;
  }

  // Locked: safe also for what is inside the item.
  template <typename Use> auto Read(Handle handle, Use&& use) const -> bool
  {
    const ReadingScope scope(readers_);
    const auto [chunk, at] = PlaceOf(handle);
    if (chunk == nullptr) {
      return false;
    }
    const std::shared_lock lock(chunk->content);
    if (!IsRight(chunk, at, handle)) {
      return false;
    }
    use(std::as_const(*ItemAt(*chunk, at)));
    return true;
  }
  template <typename Use> auto Write(Handle handle, Use&& use) -> bool
  {
    const ReadingScope scope(readers_);
    const auto [chunk, at] = PlaceOf(handle);
    if (chunk == nullptr) {
      return false;
    }
    const std::unique_lock lock(chunk->content);
    if (!IsRight(chunk, at, handle)) {
      return false;
    }
    use(*ItemAt(*chunk, at));
    return true;
  }

  // Reading: the item stays for as long as the scope, or as it is held.
  auto Find(const ReadingScope& /*scope*/, Handle handle) const -> T*
  {
    return FindExclusive(handle);
  }
  template <typename Visit>
  auto ForEach(const ReadingScope& /*scope*/, Visit&& visit) const -> void
  {
    const auto count = chunk_count_.load(std::memory_order_acquire);
    for (std::uint32_t c = 0; c < count; ++c) {
      auto& chunk = *ChunkAt(c);
      for (std::uint32_t word = 0; word < kWords; ++word) {
        auto live = chunk.live[word].load();
        if (live == 0) {
          continue; // the memory of the items may be gone
        }
        T* const items = ItemAt(chunk, word * 64);
        if (live == ~0ULL) {
          for (std::uint32_t i = 0; i < 64; ++i) {
            visit(items[i]);
          }
          continue;
        }
        for (; live != 0; live &= live - 1) {
          visit(items[std::countr_zero(live)]);
        }
      }
    }
  }
  auto Hold(Handle handle) -> Held
  {
    const ReadingScope scope(readers_);
    T* const item = Find(scope, handle);
    if (item == nullptr) {
      return {};
    }
    const auto [chunk, at] = PlaceOf(handle);
    auto& holds = chunk->holds[at];
    for (auto count = holds.load(); count != 0;) { // 0: it is going already
      if (holds.compare_exchange_weak(count, count + 1)) {
        return { this, handle.place, item };
      }
    }
    return {};
  }

  // Exclusive: the caller knows that nobody can remove the item meanwhile.
  auto FindExclusive(Handle handle) const -> T*
  {
    const auto [chunk, at] = PlaceOf(handle);
    return IsRight(chunk, at, handle) ? ItemAt(*chunk, at) : nullptr;
  }

  // Handles in the order of `less`. Nothing moves.
  template <typename Less>
  auto Sorted(const ReadingScope& /*scope*/, Less&& less) const
    -> std::vector<Handle>
  {
    std::vector<std::pair<const T*, Handle>> found;
    const auto count = chunk_count_.load(std::memory_order_acquire);
    for (std::uint32_t c = 0; c < count; ++c) {
      auto& chunk = *ChunkAt(c);
      ForEachLive(chunk, [&](std::uint32_t at) {
        if (const auto state = chunk.state[at].load(); (state & 1) != 0) {
          found.emplace_back(
            ItemAt(chunk, at), Handle { c * kChunkSize + at, state });
        }
      });
    }
    std::ranges::sort(found,
      [&](const auto& a, const auto& b) { return less(*a.first, *b.first); });
    std::vector<Handle> handles;
    handles.reserve(found.size());
    for (const auto& [item, handle] : found) {
      handles.push_back(handle);
    }
    return handles;
  }

  auto Destroy(std::uint64_t item) -> void override
  {
    const auto place = static_cast<std::uint32_t>(item);
    auto* chunk = ChunkAt(place / kChunkSize);
    ItemAt(*chunk, place % kChunkSize)->~T();
    const std::scoped_lock lock(mutex_);
    GiveBack(*chunk, place / kChunkSize, place % kChunkSize);
  }

private:
  static constexpr auto Bit(std::uint32_t at) { return 1ULL << (at % 64); }

  static auto ItemAt(Chunk& chunk, std::uint32_t at) -> T*
  {
    auto* const items = chunk.items.load(std::memory_order_acquire);
    return std::launder(reinterpret_cast<T*>(&items[at]));
  }
  static auto IsRight(const Chunk* chunk, std::uint32_t at, Handle handle)
    -> bool
  {
    return chunk != nullptr && (handle.state & 1) != 0
      && chunk->state[at].load() == handle.state;
  }
  template <typename Visit>
  static auto ForEachLive(Chunk& chunk, Visit&& visit) -> void
  {
    for (std::uint32_t at = 0; at < kChunkSize; ++at) {
      if ((chunk.live[at / 64].load() & Bit(at)) != 0) {
        visit(at);
      }
    }
  }

  // The directory never moves: segment s has 8 << s chunks.
  static auto SegmentOf(std::uint32_t chunk)
    -> std::pair<std::uint32_t, std::uint32_t>
  {
    const auto s
      = static_cast<std::uint32_t>(std::bit_width(chunk / 8 + 1)) - 1;
    return { s, chunk - 8 * ((1U << s) - 1) };
  }
  auto ChunkAt(std::uint32_t number) const -> Chunk*
  {
    if (number >= chunk_count_.load(std::memory_order_acquire)) {
      return nullptr;
    }
    const auto [segment, offset] = SegmentOf(number);
    return segments_[segment].load(std::memory_order_acquire)[offset].load(
      std::memory_order_acquire);
  }
  auto PlaceOf(Handle handle) const -> std::pair<Chunk*, std::uint32_t>
  {
    return { ChunkAt(handle.place / kChunkSize), handle.place % kChunkSize };
  }

  struct Place {
    Chunk* chunk;
    std::uint32_t chunk_number;
    std::uint32_t at;
  };
  // The lowest place that is empty.
  auto TakePlace() -> Place
  {
    const std::scoped_lock lock(mutex_);
    std::uint32_t word = 0;
    while (word < with_room_.size() && with_room_[word] == 0) {
      ++word;
    }
    const auto number = word < with_room_.size() ? word * 64
        + static_cast<std::uint32_t>(std::countr_zero(with_room_[word]))
                                                 : chunk_count_.load();
    if (number == chunk_count_.load()) {
      AddChunk(number);
    }
    auto& chunk = *ChunkAt(number);
    if (chunk.items.load() == nullptr) {
      chunk.items.store(new Raw[kChunkSize], std::memory_order_release);
    }
    std::uint32_t taken_word = 0;
    while (~chunk.taken[taken_word] == 0) {
      ++taken_word;
    }
    const auto at = taken_word * 64
      + static_cast<std::uint32_t>(std::countr_zero(~chunk.taken[taken_word]));
    chunk.taken[at / 64] |= Bit(at);
    chunk.owners[at] = 1;
    ++chunk.count;
    NoteRoom(chunk, number);
    return { &chunk, number, at };
  }
  auto AddChunk(std::uint32_t number) -> void
  {
    const auto [segment, offset] = SegmentOf(number);
    if (segments_[segment].load() == nullptr) {
      segments_[segment].store(
        new std::atomic<Chunk*>[std::size_t { 8 } << segment] { });
    }
    segments_[segment].load()[offset].store(
      new Chunk(number_), std::memory_order_release);
    chunk_count_.store(number + 1, std::memory_order_release);
    if (with_room_.size() <= number / 64) {
      with_room_.push_back(0);
    }
  }
  auto GiveBack(Chunk& chunk, std::uint32_t number, std::uint32_t at) -> void
  {
    // A place whose count is full is never used again.
    if ((chunk.state[at].load() & kCountMask) < kCountMask - 1) {
      chunk.taken[at / 64] &= ~Bit(at);
    }
    if (--chunk.count == 0) {
      delete[] chunk.items.exchange(nullptr);
    }
    NoteRoom(chunk, number);
  }
  auto NoteRoom(const Chunk& chunk, std::uint32_t number) -> void
  {
    const auto full = std::ranges::all_of(
      chunk.taken, [](std::uint64_t word) { return ~word == 0; });
    if (full) {
      with_room_[number / 64] &= ~Bit(number);
    } else {
      with_room_[number / 64] |= Bit(number);
    }
  }
  auto LetGo(std::uint32_t place, bool collect) -> void
  {
    auto* chunk = ChunkAt(place / kChunkSize);
    if (chunk->holds[place % kChunkSize].fetch_sub(1) == 1) {
      readers_.Retire(*this, place, collect);
    }
  }

  ReadingDomain& readers_;
  const std::uint32_t number_;
  std::atomic<std::atomic<Chunk*>*> segments_[24] {};
  std::atomic<std::uint32_t> chunk_count_ { 0 };
  mutable std::mutex mutex_;
  std::vector<std::uint64_t> with_room_; // one bit for each chunk
};
```

## Composition

```cpp
#pragma once

#include <functional>
#include <optional>

#include "resource_table.h"

using TypeId = std::uint64_t;

class Component {
public:
  using Lookup = std::function<Component*(TypeId)>;
  virtual ~Component() = default;
  // Told when it comes into a thing, and when something it needs is exchanged.
  virtual auto UpdateDependencies(const Lookup& /*find*/) -> void { }
};

// How the components of one type are shared and let go, wherever they lie.
class ComponentHome {
public:
  virtual ~ComponentHome() = default;
  virtual auto Share(Handle handle, Component* component) -> bool = 0;
  virtual auto Release(Handle handle, Component* component) -> void = 0;
  virtual auto IsShared(Handle handle, Component* component) -> bool = 0;
};

template <typename T> class ComponentTable final : public ComponentHome {
public:
  explicit ComponentTable(ReadingDomain& readers)
    : table_(readers)
  {
  }
  template <typename... Args> auto Make(Args&&... args) -> std::pair<Handle, T*>
  {
    const auto handle = table_.Emplace(std::forward<Args>(args)...);
    return { handle, table_.FindExclusive(handle) };
  }
  auto Share(Handle handle, Component* /*c*/) -> bool override
  {
    return table_.Share(handle);
  }
  auto Release(Handle handle, Component* /*c*/) -> void override
  {
    table_.Erase(handle);
  }
  auto IsShared(Handle handle, Component* /*c*/) -> bool override
  {
    return table_.OwnerCount(handle) > 1;
  }
  auto Table() -> ResourceTable<T>& { return table_; }

private:
  ResourceTable<T> table_;
};

// Memory of its own, for types of which there are few.
template <typename T>
class ComponentsApart final : public ComponentHome, public ItemKeeper {
  struct Box : T {
    using T::T;
    std::atomic<std::uint32_t> owners { 1 };
  };
  static auto BoxOf(Component* component) -> Box*
  {
    return static_cast<Box*>(component);
  }

public:
  explicit ComponentsApart(ReadingDomain& readers)
    : readers_(readers)
  {
  }
  template <typename... Args> auto Make(Args&&... args) -> std::pair<Handle, T*>
  {
    return { Handle {}, new Box(std::forward<Args>(args)...) };
  }
  auto Share(Handle /*h*/, Component* component) -> bool override
  {
    BoxOf(component)->owners.fetch_add(1);
    return true;
  }
  auto Release(Handle /*h*/, Component* component) -> void override
  {
    if (BoxOf(component)->owners.fetch_sub(1) == 1) {
      readers_.Retire(*this, reinterpret_cast<std::uint64_t>(component), true);
    }
  }
  auto IsShared(Handle /*h*/, Component* component) -> bool override
  {
    return BoxOf(component)->owners.load() > 1;
  }
  auto Destroy(std::uint64_t item) -> void override
  {
    delete BoxOf(reinterpret_cast<Component*>(item));
  }

private:
  ReadingDomain& readers_;
};

enum class Outcome : std::uint8_t {
  kDone,
  kAlreadyThere,
  kNotThere,
  kNeedIsMissing,
  kIsNeeded,
  kNeededByShared, // whoever needs it is shared with another thing
  kNeedIsNotShared,
};

class Composition {
public:
  Composition() = default;
  Composition(const Composition&) = delete;
  auto operator=(const Composition&) -> Composition& = delete;
  ~Composition()
  {
    Clear();
    for (auto* block = first_.next.load(); block != nullptr;) {
      delete std::exchange(block, block->next.load());
    }
  }

  // No lock: an entry keeps its type, so one finds a T or nothing.
  template <typename T> auto Find() const -> T*
  {
    auto* entry = EntryOf(T::ClassTypeId());
    return entry != nullptr ? static_cast<T*>(entry->component.load())
                            : nullptr;
  }

  // The component is made and destroyed without a lock, so its constructor may
  // ask this composition, or add to it. All is checked before, and once more
  // after.
  template <typename T, typename Home, typename... Args>
  auto Add(Home& home, Args&&... args) -> Outcome
  {
    if (const auto refused = WhyNotAdd<T>()) {
      return *refused;
    }
    const auto [handle, component] = home.Make(std::forward<Args>(args)...);
    std::unique_lock lock(mutex_);
    if (const auto refused = WhyNotAdd<T>()) {
      lock.unlock();
      home.Release(handle, component);
      return *refused;
    }
    component->UpdateDependencies(Lookup());
    auto& entry = EntryFor(T::ClassTypeId());
    entry.handle = handle;
    entry.home = &home;
    entry.needs = T::Needs();
    entry.component.store(component);
    entry.type.store(T::ClassTypeId(), std::memory_order_release);
    return Outcome::kDone;
  }

  template <typename T> auto Remove() -> Outcome
  {
    std::unique_lock lock(mutex_);
    auto* entry = EntryOf(T::ClassTypeId());
    if (entry == nullptr || entry->component.load() == nullptr) {
      return Outcome::kNotThere;
    }
    if (FindUser(T::ClassTypeId(), [](Entry&) { return true; }) != nullptr) {
      return Outcome::kIsNeeded;
    }
    auto* const component = entry->component.exchange(nullptr);
    const auto handle = entry->handle;
    auto* const home = entry->home;
    lock.unlock(); // the destructor may run in here
    home->Release(handle, component);
    return Outcome::kDone;
  }

  // Those that need it stay, and are told.
  template <typename T, typename Home, typename... Args>
  auto Replace(Home& home, Args&&... args) -> Outcome
  {
    if (Find<T>() == nullptr) {
      return Outcome::kNotThere;
    }
    const auto [handle, component] = home.Make(std::forward<Args>(args)...);
    std::unique_lock lock(mutex_);
    auto* entry = EntryOf(T::ClassTypeId());
    auto refused = std::optional<Outcome> {};
    if (entry == nullptr || entry->component.load() == nullptr) {
      refused = Outcome::kNotThere;
    } else if (FindUser(T::ClassTypeId(),
                 [](Entry& user) {
                   return user.home->IsShared(
                     user.handle, user.component.load());
                 })
      != nullptr) {
      refused = Outcome::kNeededByShared;
    }
    if (refused) {
      lock.unlock();
      home.Release(handle, component);
      return *refused;
    }
    component->UpdateDependencies(Lookup());
    auto* const old = entry->component.exchange(component);
    const auto old_handle = std::exchange(entry->handle, handle);
    auto* const old_home = std::exchange(entry->home, &home);
    FindUser(T::ClassTypeId(), [&](Entry& user) {
      user.component.load()->UpdateDependencies(Lookup());
      return false; // go on to the next
    });
    lock.unlock();
    old_home->Release(old_handle, old);
    return Outcome::kDone;
  }

  // The same component as the other one has. Only together with what it needs.
  template <typename T> auto Share(const Composition& other) -> Outcome
  {
    const std::scoped_lock lock(mutex_, other.mutex_);
    auto* theirs = other.EntryOf(T::ClassTypeId());
    if (theirs == nullptr || theirs->component.load() == nullptr) {
      return Outcome::kNotThere;
    }
    if (Find<T>() != nullptr) {
      return Outcome::kAlreadyThere;
    }
    for (const auto need : theirs->needs) {
      if (At(need) != other.At(need)) {
        return Outcome::kNeedIsNotShared;
      }
    }
    TakeFrom(*theirs);
    return Outcome::kDone;
  }

  // For a copy that has just been made: the same components.
  auto ShareAll(const Composition& other) -> void
  {
    const std::scoped_lock lock(mutex_, other.mutex_);
    other.ForEachEntry([&](Entry& theirs) {
      if (theirs.component.load() != nullptr) {
        TakeFrom(theirs);
      }
      return false;
    });
  }

  // Those that need others go first.
  auto Clear() -> void
  {
    for (;;) {
      std::unique_lock lock(mutex_);
      auto* entry = ForEachEntry([&](Entry& e) {
        return e.component.load() != nullptr
          && FindUser(e.type.load(), [](Entry&) { return true; }) == nullptr;
      });
      if (entry == nullptr) {
        return;
      }
      auto* const component = entry->component.exchange(nullptr);
      const auto handle = entry->handle;
      auto* const home = entry->home;
      lock.unlock();
      home->Release(handle, component);
    }
  }

private:
  struct Entry {
    std::atomic<TypeId> type { 0 }; // set once, and never changed
    std::atomic<Component*> component { nullptr };
    // From here on under the mutex.
    Handle handle;
    ComponentHome* home { nullptr };
    std::vector<TypeId> needs;
  };
  struct Block {
    Entry entries[6];
    std::atomic<Block*> next { nullptr };
  };

  // Goes on until `visit` says true, and gives that entry.
  template <typename Visit> auto ForEachEntry(Visit&& visit) const -> Entry*
  {
    for (auto* b = &first_; b != nullptr; b = b->next.load()) {
      for (auto& entry : b->entries) {
        if (entry.type.load(std::memory_order_acquire) == 0) {
          return nullptr;
        }
        if (visit(entry)) {
          return &entry;
        }
      }
    }
    return nullptr;
  }
  auto EntryOf(TypeId type) const -> Entry*
  {
    return ForEachEntry([&](Entry& e) { return e.type.load() == type; });
  }
  auto EntryFor(TypeId type) -> Entry&
  {
    if (auto* entry = EntryOf(type)) {
      return *entry;
    }
    auto* block = &first_;
    for (;; block = block->next.load()) {
      for (auto& entry : block->entries) {
        if (entry.type.load() == 0) {
          return entry;
        }
      }
      if (block->next.load() == nullptr) {
        block->next.store(new Block, std::memory_order_release);
      }
    }
  }
  template <typename Accept>
  auto FindUser(TypeId needed, Accept&& accept) const -> Entry*
  {
    return ForEachEntry([&](Entry& e) {
      return e.component.load() != nullptr
        && std::ranges::find(e.needs, needed) != e.needs.end() && accept(e);
    });
  }
  auto At(TypeId type) const -> Component*
  {
    auto* entry = EntryOf(type);
    return entry != nullptr ? entry->component.load() : nullptr;
  }
  auto Lookup() const -> Component::Lookup
  {
    return [this](TypeId type) { return At(type); };
  }
  template <typename T> auto WhyNotAdd() const -> std::optional<Outcome>
  {
    if (Find<T>() != nullptr) {
      return Outcome::kAlreadyThere;
    }
    for (const auto need : T::Needs()) {
      if (At(need) == nullptr) {
        return Outcome::kNeedIsMissing;
      }
    }
    return std::nullopt;
  }
  auto TakeFrom(Entry& theirs) -> void
  {
    theirs.home->Share(theirs.handle, theirs.component.load());
    auto& entry = EntryFor(theirs.type.load());
    entry.handle = theirs.handle;
    entry.home = theirs.home;
    entry.needs = theirs.needs;
    entry.component.store(theirs.component.load());
    entry.type.store(theirs.type.load(), std::memory_order_release);
  }

  mutable Block first_;
  mutable std::mutex mutex_;
};
```

## The stress test

```cpp
#include <chrono>
#include <cstdio>
#include <random>
#include <source_location>
#include <thread>

#include "composition.h"

namespace {

constexpr std::uint64_t kAlive = 0x600DC0DE600DC0DE;
std::atomic<long> made { 0 };
std::atomic<long> gone { 0 };
std::atomic<long> faults { 0 };
thread_local bool may_destroy = false; // a thread that only reads never does

auto Check(
  bool ok, std::source_location where = std::source_location::current()) -> void
{
  if (!ok && faults.fetch_add(1) < 10) {
    std::fprintf(stderr, "FAULT in line %u\n", where.line());
  }
}

template <TypeId kType> struct Item : Component {
  static auto ClassTypeId() -> TypeId { return kType; }
  static auto Needs() -> std::vector<TypeId> { return {}; }
  explicit Item(std::uint64_t i)
    : id(i)
  {
    ++made;
  }
  ~Item() override
  {
    Check(may_destroy && alive == kAlive);
    alive = 0;
    ++gone;
  }
  std::uint64_t id;
  std::uint64_t a { 0 };
  std::uint64_t b { 0 };
  std::uint64_t alive { kAlive };
};
using Place = Item<1>;
using Script = Item<3>;
struct Lamp : Item<2> {
  using Item::Item;
  static auto Needs() -> std::vector<TypeId> { return { 1 }; }
  auto UpdateDependencies(const Lookup& find) -> void override
  {
    place = static_cast<Place*>(find(1));
  }
  std::atomic<Place*> place { nullptr };
};
struct Asks : Item<4> { // its constructor asks, and adds another one
  Asks(Composition& thing, ComponentTable<Place>& places)
    : Item(1)
  {
    Check(thing.Find<Place>() == nullptr);
    Check(thing.Add<Place>(places, 77) == Outcome::kDone);
  }
};
struct Fails : Item<5> {
  explicit Fails(std::uint64_t i)
    : Item(i)
  {
    throw 1;
  }
};

auto Pack(Handle h) { return std::uint64_t { h.place } << 32 | h.state; }
auto Unpack(std::uint64_t v)
{
  return Handle { static_cast<std::uint32_t>(v >> 32),
    static_cast<std::uint32_t>(v) };
}

auto OneByOne() -> void
{
  ReadingDomain readers;
  ResourceTable<Place> x(readers, 1);
  ResourceTable<Place> y(readers, 2);
  const auto a = x.Emplace(1);
  const auto b = y.Emplace(2);
  Check(a.place == b.place && y.FindExclusive(a) == nullptr && !y.Erase(a));
  const long before = gone;
  Check(x.Erase(a) && gone == before + 1 && !x.Erase(a));
  {
    const ReadingScope scope(readers);
    const auto* item = y.Find(scope, b);
    y.Erase(b);
    Check(gone == before + 1 && item->alive == kAlive);
    Check(y.Find(scope, b) == nullptr);
  }
  readers.Collect();
  Check(gone == before + 2);
  const auto c = x.Emplace(3);
  Check(x.FindExclusive(a) == nullptr); // the same place, another count
  {
    const auto held = x.Hold(c);
    x.Erase(c);
    Check(gone == before + 2 && held->alive == kAlive);
  }
  readers.Collect();
  Check(gone == before + 3);
  std::vector<Handle> all;
  for (std::uint64_t i = 0; i < 5000; ++i) {
    all.push_back(x.Emplace((i * 7919) % 5000));
  }
  const ReadingScope scope(readers);
  std::uint64_t sum = 0;
  x.ForEach(scope, [&](Place& item) { sum += item.id; });
  Check(sum == 5000ULL * 4999 / 2);
  const auto sorted = x.Sorted(
    scope, [](const Place& l, const Place& r) { return l.id < r.id; });
  for (std::uint64_t i = 0; i < 5000; ++i) {
    Check(x.Find(scope, sorted[i])->id == i);
  }
}

auto Things() -> void
{
  ReadingDomain readers;
  ComponentTable<Place> places(readers);
  ComponentsApart<Lamp> lamps(readers);
  ComponentsApart<Asks> asks(readers);
  ComponentTable<Fails> fails(readers);
  Composition crane;
  Check(crane.Add<Lamp>(lamps, 1) == Outcome::kNeedIsMissing);
  Check(crane.Add<Asks>(asks, crane, places) == Outcome::kDone);
  Check(crane.Find<Place>()->id == 77);
  Check(crane.Add<Place>(places, 1) == Outcome::kAlreadyThere);
  Check(crane.Add<Lamp>(lamps, 1) == Outcome::kDone);
  Check(crane.Find<Lamp>()->place == crane.Find<Place>());
  Check(crane.Remove<Place>() == Outcome::kIsNeeded);
  Check(crane.Replace<Place>(places, 78) == Outcome::kDone);
  Check(crane.Find<Lamp>()->place.load()->id == 78);
  try {
    crane.Add<Fails>(fails, 1);
    Check(false);
  } catch (int) {
    Check(crane.Find<Fails>() == nullptr);
  }
  Composition other;
  Check(other.Share<Lamp>(crane) == Outcome::kNeedIsNotShared);
  Check(other.Share<Place>(crane) == Outcome::kDone);
  Check(other.Share<Lamp>(crane) == Outcome::kDone);
  Check(other.Find<Lamp>() == crane.Find<Lamp>());
  Check(crane.Replace<Place>(places, 79) == Outcome::kNeededByShared);
  crane.Clear();
  Check(other.Find<Lamp>()->alive == kAlive);
  Check(other.Find<Lamp>()->place.load()->alive == kAlive);
}

auto AllAtOnce(std::chrono::milliseconds time) -> void
{
  ReadingDomain readers;
  ResourceTable<Place> table(readers);
  ComponentTable<Place> places(readers);
  ComponentTable<Lamp> lamps(readers);
  ComponentsApart<Script> scripts(readers);
  constexpr int kItems = 3000;
  constexpr std::uint64_t kStay = 400; // these are never removed
  std::vector<std::atomic<std::uint64_t>> handles(kItems);
  std::atomic<std::uint64_t> id { 0 };
  for (auto& h : handles) {
    h = Pack(table.Emplace(++id));
  }
  std::vector<Composition> things(16);
  std::atomic<bool> stop { false };
  std::vector<std::thread> threads;
  const auto start = [&](int count, bool destroys, auto work) {
    for (int i = 0; i < count; ++i) {
      threads.emplace_back(
        [&, work, destroys, seed = static_cast<unsigned>(threads.size())] {
          may_destroy = destroys;
          std::mt19937 random(seed);
          while (!stop.load(std::memory_order_relaxed)) {
            work(random);
          }
        });
    }
  };
  start(3, true, [&](auto& random) { // exchange items
    auto& slot = handles[kStay + random() % (kItems - kStay)];
    auto old = slot.load();
    const auto fresh = table.Emplace(++id);
    table.Erase(
      slot.compare_exchange_strong(old, Pack(fresh)) ? Unpack(old) : fresh);
  });
  start(4, false, [&](auto& random) { // find
    const ReadingScope scope(readers);
    for (int i = 0; i < 40; ++i) {
      const auto handle = Unpack(handles[random() % kItems]);
      if (const auto* item = table.Find(scope, handle)) {
        Check(item->alive == kAlive);
      }
    }
  });
  start(2, false, [&](auto&) { // what stays is passed over exactly once
    const ReadingScope scope(readers);
    std::vector<int> seen(kStay + 1);
    table.ForEach(scope, [&](Place& item) {
      Check(item.alive == kAlive);
      if (item.id <= kStay) {
        ++seen[item.id];
      }
    });
    Check(std::count(seen.begin() + 1, seen.end(), 1)
      == static_cast<std::ptrdiff_t>(kStay));
  });
  start(2, false, [&](auto& random) { // locked
    const auto handle = Unpack(handles[random() % kItems]);
    table.Write(handle, [](Place& item) {
      ++item.a;
      ++item.b;
    });
    table.Read(handle, [](const Place& item) { Check(item.a == item.b); });
  });
  start(2, false, [&](auto& random) { // hold
    const auto held = table.Hold(Unpack(handles[random() % kItems]));
    std::this_thread::yield();
    Check(!held || held->alive == kAlive);
  });
  start(1, false, [&](auto&) { // a scope ends on another thread
    ReadingScope scope(readers);
    const auto* item = table.Find(scope, Unpack(handles[1000]));
    std::thread([item, moved = std::move(scope)] {
      Check(item == nullptr || item->alive == kAlive);
    }).join();
  });
  start(3, true, [&](auto& random) { // change things
    auto& thing = things[random() % things.size()];
    switch (random() % 7) {
    case 0:
      thing.Add<Place>(places, ++id);
      break;
    case 1:
      thing.Add<Lamp>(lamps, ++id);
      break;
    case 2:
      thing.Add<Script>(scripts, ++id);
      break;
    case 3:
      thing.Remove<Place>();
      break;
    case 4:
      thing.Remove<Lamp>();
      break;
    case 5:
      thing.Remove<Script>();
      break;
    default:
      thing.Replace<Place>(places, ++id);
      break;
    }
  });
  start(3, false, [&](auto& random) { // look at things
    const ReadingScope scope(readers);
    const auto& thing = things[random() % things.size()];
    if (const auto* place = thing.Find<Place>()) {
      Check(place->alive == kAlive);
    }
    if (const auto* script = thing.Find<Script>()) {
      Check(script->alive == kAlive);
    }
    if (const auto* lamp = thing.Find<Lamp>()) {
      Check(lamp->alive == kAlive);
    }
  });
  start(1, true, [&](auto& random) { // copy things
    Composition copy;
    copy.ShareAll(things[random() % things.size()]);
    std::this_thread::yield();
    const auto* lamp = copy.Find<Lamp>();
    Check(lamp == nullptr || lamp->place.load() == copy.Find<Place>());
  });
  std::this_thread::sleep_for(time);
  stop = true;
  for (auto& thread : threads) {
    thread.join();
  }
  for (auto& thing : things) {
    thing.Clear();
  }
  readers.Collect();
  Check(readers.WaitingCount() == 0);
}

} // namespace

auto main(int argc, char** argv) -> int
{
  may_destroy = true;
  OneByOne();
  Things();
  AllAtOnce(std::chrono::milliseconds(argc > 1 ? std::atoi(argv[1]) : 3000));
  Check(made == gone);
  std::printf("made %ld, destroyed %ld, faults %ld\n", made.load(), gone.load(),
    faults.load());
  return faults != 0 ? 1 : 0;
}
```
