//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <utility>
#include <vector>

#include <Oxygen/Base/Compilers.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/api_export.h>

namespace oxygen {

//! Has items that others may still look at after their removal.
/*!
 An item is a number that means something to its keeper only.

 @see ReadingDomain, Held
*/
class ItemKeeper {
public:
  using Item = std::uint64_t;

  ItemKeeper() = default;
  virtual ~ItemKeeper() = default;

  OXYGEN_MAKE_NON_COPYABLE(ItemKeeper)
  OXYGEN_MAKE_NON_MOVABLE(ItemKeeper)

  //! Nobody can be looking at the item any more: destroy it.
  virtual auto Destroy(Item item) -> void = 0;

  //! Somebody who held the item lets go of it. Only a keeper that gives out a
  //! `Held` is ever asked.
  virtual auto LetGo(Item /*item*/) -> void { }
};

//! Knows when nobody can still be looking at something that was removed.
/*!
 Whoever looks at items without a lock is a reader, and says so with a
 `ReadingScope`. An item that is removed meanwhile can no longer be found, but
 it stays in memory until all scopes are closed that could have found it.

 Several keepers can have the same readers. Then one scope is good for all of
 them, and holds up the memory of all of them.

 Everything can be called from any thread. Destructors of items run only on a
 thread that retires one, or that calls `Collect`.
*/
class ReadingDomain {
public:
  //! So many items have to wait before the log names whoever holds them up.
  static constexpr std::size_t kManyWaiting = 10'000;

  OXYGEN_BASE_API ReadingDomain();
  OXYGEN_BASE_API ~ReadingDomain();

  OXYGEN_MAKE_NON_COPYABLE(ReadingDomain)
  OXYGEN_MAKE_NON_MOVABLE(ReadingDomain)

  //! Take care of an item that can no longer be found.
  /*!
   It is destroyed when no scope is open that could have found it. If there is
   none, this is before the call returns.
  */
  OXYGEN_BASE_API auto Retire(ItemKeeper& keeper, ItemKeeper::Item item)
    -> void;

  //! The same, but the item waits for the next `Collect`.
  /*!
   For a thread that only reads, and must not run destructors.
  */
  OXYGEN_BASE_API auto RetireLater(ItemKeeper& keeper, ItemKeeper::Item item)
    -> void;

  //! Destroy all items that nobody can be looking at any more.
  OXYGEN_BASE_API auto Collect() -> void;

  //! The keeper ends. By then, nobody may be looking at its items.
  /*!
   All that wait are destroyed, also those that a destructor retires meanwhile.
   If another thread is just destroying one, this waits until it has finished.
  */
  OXYGEN_BASE_API auto CollectAllOf(ItemKeeper& keeper) -> void;

  //! How many removed items are still in memory.
  OXGN_BASE_NDAPI auto WaitingCount() const -> std::size_t;

private:
  friend class ReadingScope;

  using Time = std::uint64_t;
  static constexpr Time kNoScope = 0;

  // Belongs to a scope and not to a thread, so a scope can end elsewhere. It is
  // used again by later scopes, and freed with the domain.
  static constexpr std::size_t kCacheLine = 64;
  // The padding is wanted: no two scopes write into the same cache line.
  OXYGEN_DIAGNOSTIC_PUSH
  OXYGEN_DIAGNOSTIC_DISABLE_MSVC(4324)
  struct alignas(kCacheLine) Record {
    std::atomic<Time> since { kNoScope };
    std::atomic<bool> used { true };
    std::atomic<const char*> name { "" };
    Record* next { nullptr };
  };
  OXYGEN_DIAGNOSTIC_POP

  struct Retired {
    ItemKeeper* keeper;
    ItemKeeper::Item item;
    Time when;
  };

  struct OldestScope {
    Time since;
    const char* name;
  };

  [[nodiscard]] auto FindOldestScope() const -> OldestScope;
  [[nodiscard]] auto TakeRecord() -> Record&;
  auto WarnIfManyWait() -> void;

  // Under the mutex. To collect gives it back while a destructor runs.
  auto Wait(ItemKeeper& keeper, ItemKeeper::Item item) -> void;
  auto Collect(std::unique_lock<std::mutex>& lock) -> void;
  auto TakeAllOf(const ItemKeeper& keeper) -> std::vector<ItemKeeper::Item>;

  const std::uint64_t id_; // never used again for another domain
  std::atomic<Record*> records_ { nullptr };
  std::atomic<Time> now_ { 1 };

  mutable std::mutex mutex_;
  std::deque<Retired> retired_; // the longest waiting is the first
  std::vector<const ItemKeeper*> destroying_; // once for each item
  std::condition_variable destroyed_;
  bool warned_ { false };
};

//! The time in which somebody reads without a lock.
/*!
 What could be found when it was opened is not destroyed before it is closed. It
 is for work, and not for waiting: whatever is removed meanwhile stays in
 memory. Whoever waits holds the one item that they need.

 To open and to close it never waits for anybody. It belongs to whoever has it:
 it can be moved, and closed on another thread.
*/
class ReadingScope {
public:
  //! @param name Shown in the log if this scope holds up too much. It has to
  //! live as long as the domain, as a string literal does.
  OXYGEN_BASE_API explicit ReadingScope(
    ReadingDomain& domain, const char* name = "");
  OXYGEN_BASE_API ~ReadingScope();

  OXYGEN_MAKE_NON_COPYABLE(ReadingScope)
  ReadingScope(ReadingScope&& other) noexcept
    : domain_(other.domain_)
    , record_(std::exchange(other.record_, nullptr))
  {
  }
  auto operator=(ReadingScope&&) -> ReadingScope& = delete;

  //! Whether it protects what these readers look at.
  [[nodiscard]] auto IsOf(const ReadingDomain& domain) const noexcept -> bool
  {
    return domain_ == &domain && record_ != nullptr;
  }

private:
  ReadingDomain* domain_;
  ReadingDomain::Record* record_;
};

//! Keeps one item in memory, for any time, and holds up nothing else.
/*!
 The item can be removed meanwhile. Then nobody else finds it any more.
*/
template <typename T> class Held {
public:
  Held() = default;

  //! Takes over one hold, which the keeper has counted already.
  Held(ItemKeeper& keeper, const ItemKeeper::Item item, T* const pointer)
    : keeper_(&keeper)
    , item_(item)
    , pointer_(pointer)
  {
  }

  ~Held()
  {
    if (keeper_ != nullptr) {
      keeper_->LetGo(item_);
    }
  }

  OXYGEN_MAKE_NON_COPYABLE(Held)
  Held(Held&& other) noexcept
    : keeper_(std::exchange(other.keeper_, nullptr))
    , item_(other.item_)
    , pointer_(std::exchange(other.pointer_, nullptr))
  {
  }
  auto operator=(Held&& other) noexcept -> Held&
  {
    std::swap(keeper_, other.keeper_);
    std::swap(item_, other.item_);
    std::swap(pointer_, other.pointer_);
    return *this;
  }

  [[nodiscard]] explicit operator bool() const noexcept
  {
    return pointer_ != nullptr;
  }
  [[nodiscard]] auto operator->() const noexcept -> T* { return pointer_; }
  [[nodiscard]] auto operator*() const noexcept -> T& { return *pointer_; }

private:
  ItemKeeper* keeper_ { nullptr };
  ItemKeeper::Item item_ { 0 };
  T* pointer_ { nullptr };
};

} // namespace oxygen
