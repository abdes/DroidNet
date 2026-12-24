//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <atomic>
#include <chrono>
#include <cstdint>
#include <random>
#include <stop_token>
#include <thread>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ReadingDomain.h>
#include <Oxygen/Base/ResourceHandle.h>
#include <Oxygen/Base/ResourceTable.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::ReadingDomain;
using oxygen::ReadingScope;
using oxygen::ResourceHandle;
using oxygen::ResourceTable;

namespace {

constexpr auto kDuration = std::chrono::milliseconds { 1'500 };
constexpr auto kThreadsOfAKind = 4;
constexpr std::uint64_t kAlive = 0x600D'C0DE'600D'C0DE;

std::atomic<std::int64_t> made { 0 }; // NOLINT(*-non-const-global-*)
std::atomic<std::int64_t> gone { 0 }; // NOLINT(*-non-const-global-*)
std::atomic<std::int64_t> faults { 0 }; // NOLINT(*-non-const-global-*)
// A thread that only looks never runs a destructor.
thread_local bool may_destroy { false }; // NOLINT(*-non-const-global-*)

auto Expect(const bool ok) -> void { faults += ok ? 0 : 1; }

struct Item {
  Item() { ++made; }
  ~Item()
  {
    Expect(may_destroy && alive == kAlive);
    alive = 0;
    ++gone;
  }
  OXYGEN_MAKE_NON_COPYABLE(Item)
  OXYGEN_MAKE_NON_MOVABLE(Item)

  std::uint64_t alive { kAlive };
  // Always changed together, with a lock.
  std::uint64_t one { 0 };
  std::uint64_t two { 0 };
};

//! A handle that threads can exchange.
class SharedHandle {
public:
  [[nodiscard]] auto Get() const -> ResourceHandle
  {
    return ResourceHandle::FromHandle(value_.load());
  }
  auto Exchange(const ResourceHandle& handle) -> ResourceHandle
  {
    return ResourceHandle::FromHandle(value_.exchange(handle.Handle()));
  }

private:
  std::atomic<ResourceHandle::HandleT> value_ {
    ResourceHandle(ResourceHandle::kInvalidIndex).Handle(),
  };
};

//! Threads find, loop, hold and write, while others add, share and remove.
NOLINT_TEST(ResourceTableStressTest, EverybodySeesWholeItemsAndAllAreDestroyed)
{
  may_destroy = true;
  {
    ReadingDomain readers;
    ResourceTable<Item> table(1, 0, readers);
    std::vector<SharedHandle> handles(1'500);
    std::atomic stop { false };

    const auto change = [&](std::mt19937& random) -> void {
      auto& handle = handles.at(random() % handles.size());
      if (random() % 4 == 0) {
        if (const auto shared = handle.Get(); table.Share(shared)) {
          table.Erase(shared);
        }
      } else {
        table.Erase(handle.Exchange(table.Emplace()));
      }
    };
    const auto look = [&](std::mt19937& random) -> void {
      const ReadingScope scope(readers);
      for (int i = 0; i < 50; ++i) {
        const auto handle = handles.at(random() % handles.size()).Get();
        const auto* const item = table.Find(scope, handle);
        Expect(item == nullptr || item->alive == kAlive);
      }
      if (random() % 50 == 0) {
        table.ForEach(scope,
          [](const Item& item) -> void { Expect(item.alive == kAlive); });
      }
    };
    const auto hold = [&](std::mt19937& random) -> void {
      const auto handle = handles.at(random() % handles.size()).Get();
      if (const auto held = table.Hold(handle)) {
        std::this_thread::yield();
        Expect(held->alive == kAlive);
      }
    };
    const auto lock = [&](std::mt19937& random) -> void {
      const auto handle = handles.at(random() % handles.size()).Get();
      if (random() % 2 == 0) {
        table.Write(handle, [](Item& item) -> void {
          Expect(item.alive == kAlive && item.one == item.two);
          ++item.one;
          ++item.two;
        });
      } else {
        table.Read(handle,
          [](const Item& item) -> void { Expect(item.one == item.two); });
      }
    };

    std::vector<std::jthread> threads;
    const auto start = [&](const auto& work, const bool destroys) -> void {
      for (int i = 0; i < kThreadsOfAKind; ++i) {
        threads.emplace_back([&, destroys, seed = threads.size()] -> void {
          may_destroy = destroys;
          std::mt19937 random(static_cast<unsigned int>(seed));
          while (!stop) {
            work(random);
          }
        });
      }
    };
    start(change, true);
    start(look, false);
    start(hold, false);
    start(lock, false);

    std::this_thread::sleep_for(kDuration);
    stop = true;
    threads.clear();

    for (auto& handle : handles) {
      table.Erase(handle.Get());
    }
    readers.Collect();
    EXPECT_TRUE(table.IsEmpty());
    EXPECT_EQ(readers.WaitingCount(), 0U);
  }
  EXPECT_EQ(faults, 0);
  EXPECT_GT(made, 1'000);
  EXPECT_EQ(made, gone);
}

//! Whoever knows the handle can remove the item as soon as it is there.
NOLINT_TEST(ResourceTableStressTest, ItemCanBeRemovedAsSoonAsItIsFound)
{
  constexpr auto kNone = ResourceHandle(ResourceHandle::kInvalidIndex);
  may_destroy = true;
  ReadingDomain readers;
  ResourceTable<Item> table(1, 0, readers);
  SharedHandle next;
  const std::jthread remove([&](const std::stop_token& stop) -> void {
    may_destroy = true;
    while (!stop.stop_requested()) {
      if (table.Erase(next.Get())) {
        next.Exchange(kNone);
      }
    }
  });

  int found { 0 };
  const auto end = std::chrono::steady_clock::now() + kDuration;
  while (std::chrono::steady_clock::now() < end) {
    const auto prepared = table.PrepareWith(
      [](const ResourceHandle& /*handle*/) -> Item { return {}; });
    next.Exchange(prepared.handle);
    table.Publish(prepared.handle);
    while (next.Get() != kNone) { }
    table.ForEach(
      ReadingScope(readers), [&](const Item& /*item*/) -> void { ++found; });
  }

  EXPECT_EQ(found, 0);
  EXPECT_TRUE(table.IsEmpty());
}

} // namespace
