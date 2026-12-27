//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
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

constexpr ResourceHandle::ResourceTypeT kCrate { 1 };
constexpr ResourceHandle::ResourceTypeT kLamp { 2 };
constexpr std::size_t kSeveralChunks { 1'300 };

struct Crate {
  explicit Crate(const int the_number, int* const count_destroyed = nullptr)
    : number(the_number)
    , destroyed(count_destroyed)
  {
  }
  ~Crate()
  {
    if (destroyed != nullptr) {
      ++*destroyed;
    }
  }
  OXYGEN_MAKE_NON_COPYABLE(Crate)
  OXYGEN_MAKE_NON_MOVABLE(Crate)

  int number;
  int* destroyed;
};

class ResourceTableTest : public testing::Test {
protected:
  [[nodiscard]] auto NumbersInLoop() -> std::vector<int>
  {
    std::vector<int> numbers;
    crates_.ForEach(ReadingScope(readers_),
      [&](const Crate& crate) -> void { numbers.push_back(crate.number); });
    return numbers;
  }

  // NOLINTBEGIN(*-non-private-member-variables-in-classes)
  ReadingDomain readers_;
  ResourceTable<Crate> crates_ { kCrate, 0, readers_ };
  int destroyed_ { 0 };
  // NOLINTEND(*-non-private-member-variables-in-classes)
};

//=== Handles ===-------------------------------------------------------------//

NOLINT_TEST_F(ResourceTableTest, EmptyTableFindsNothing)
{
  EXPECT_TRUE(crates_.IsEmpty());
  EXPECT_FALSE(crates_.Contains(ResourceHandle(0, kCrate)));
  EXPECT_FALSE(
    crates_.Contains(ResourceHandle(ResourceHandle::kInvalidIndex, kCrate)));
  EXPECT_TRUE(NumbersInLoop().empty());
}

NOLINT_TEST_F(ResourceTableTest, HandleFindsItsItem)
{
  const auto first = crates_.Emplace(1);
  const auto second = crates_.Emplace(2);

  EXPECT_NE(first, second);
  EXPECT_EQ(first.ResourceType(), kCrate);
  EXPECT_EQ(crates_.Size(), 2U);
  EXPECT_EQ(crates_.FindExclusive(first)->number, 1);
  EXPECT_EQ(crates_.Find(ReadingScope(readers_), second)->number, 2);
}

NOLINT_TEST_F(ResourceTableTest, HandleOfRemovedItemFindsNothing)
{
  const auto handle = crates_.Emplace(1, &destroyed_);

  EXPECT_TRUE(crates_.Erase(handle));

  EXPECT_EQ(destroyed_, 1);
  EXPECT_FALSE(crates_.Contains(handle));
  EXPECT_EQ(crates_.FindExclusive(handle), nullptr);
  EXPECT_FALSE(crates_.Erase(handle));
  EXPECT_TRUE(crates_.IsEmpty());
}

//! Places are not used for ever: their use count never begins again.
NOLINT_TEST_F(ResourceTableTest, OldHandleNeverFindsWhatCameLater)
{
  constexpr auto kUses = 100'000;
  const auto old = crates_.Emplace(0);
  crates_.Erase(old);

  std::uint32_t highest_place { 0 };
  for (int i = 1; i <= kUses; ++i) {
    const auto handle = crates_.Emplace(i);
    highest_place = std::max(highest_place, handle.Index());
    ASSERT_NE(handle, old);
    ASSERT_FALSE(crates_.Contains(old));
    crates_.Erase(handle);
  }
  EXPECT_EQ(highest_place, kUses / (ResourceHandle::kGenerationMax + 1U));
}

NOLINT_TEST_F(ResourceTableTest, HandleOfAnotherTableFindsNothing)
{
  ResourceTable<Crate> of_town(kCrate, 1, readers_);
  ResourceTable<Crate> of_lamps(kLamp, 0, readers_);
  const auto here = crates_.Emplace(1);
  const auto there = of_town.Emplace(2);
  const auto lamp = of_lamps.Emplace(3);
  ASSERT_EQ(here.Index(), there.Index());

  EXPECT_FALSE(of_town.Contains(here));
  EXPECT_FALSE(of_town.Erase(here));
  EXPECT_FALSE(crates_.Contains(there));
  EXPECT_FALSE(crates_.Contains(lamp));
  EXPECT_TRUE(of_town.Contains(there));
}

//=== Items stay where they are ===-------------------------------------------//

NOLINT_TEST_F(ResourceTableTest, ItemsKeepTheirAddresses)
{
  std::vector<std::pair<ResourceHandle, const Crate*>> kept;
  for (int i = 0; i < 1'000; ++i) {
    const auto handle = crates_.Emplace(i);
    kept.emplace_back(handle, crates_.FindExclusive(handle));
  }

  // NOLINTNEXTLINE(bugprone-random-generator-seed): the same each time.
  std::mt19937 random(1);
  std::vector<ResourceHandle> others;
  for (int i = 0; i < 10'000; ++i) {
    if (others.empty() || random() % 3 != 0) {
      others.push_back(crates_.Emplace(-1));
    } else {
      std::swap(others.at(random() % others.size()), others.back());
      crates_.Erase(others.back());
      others.pop_back();
    }
  }

  for (int i = 0; const auto& [handle, pointer] : kept) {
    ASSERT_EQ(crates_.FindExclusive(handle), pointer);
    ASSERT_EQ(pointer->number, i++);
  }
}

NOLINT_TEST_F(ResourceTableTest, LowestEmptyPlaceIsTakenFirst)
{
  std::vector<ResourceHandle> handles;
  handles.reserve(kSeveralChunks);
  for (std::size_t i = 0; i < kSeveralChunks; ++i) {
    handles.push_back(crates_.Emplace(0));
  }
  crates_.Erase(handles.at(900));
  crates_.Erase(handles.at(3));

  EXPECT_EQ(crates_.Emplace(0).Index(), 3U);
  EXPECT_EQ(crates_.Emplace(0).Index(), 900U);
  EXPECT_EQ(crates_.Emplace(0).Index(), kSeveralChunks);
}

//=== Loops ===---------------------------------------------------------------//

NOLINT_TEST_F(ResourceTableTest, LoopVisitsEachItemOnceAndNoHoles)
{
  std::vector<int> expected;
  std::vector<ResourceHandle> odd;
  for (int i = 0; std::cmp_less(i, kSeveralChunks); ++i) {
    const auto handle = crates_.Emplace(i);
    if (i % 2 != 0) {
      odd.push_back(handle);
    } else {
      expected.push_back(i);
    }
  }
  for (const auto& handle : odd) {
    crates_.Erase(handle);
  }

  EXPECT_THAT(NumbersInLoop(), testing::UnorderedElementsAreArray(expected));
}

NOLINT_TEST_F(ResourceTableTest, ChunksShareALoopWithoutOverlap)
{
  for (int i = 0; std::cmp_less(i, kSeveralChunks); ++i) {
    crates_.Emplace(i);
  }

  std::size_t chunks { 0 };
  std::vector<int> numbers;
  crates_.ForEachChunk(ReadingScope(readers_), [&](const auto& items) -> void {
    ++chunks;
    items.ForEach(
      [&](const Crate& crate) -> void { numbers.push_back(crate.number); });
  });

  EXPECT_EQ(chunks, 3U);
  std::ranges::sort(numbers);
  EXPECT_EQ(numbers.size(), kSeveralChunks);
  EXPECT_EQ(std::ranges::adjacent_find(numbers), numbers.end());
}

NOLINT_TEST_F(ResourceTableTest, LoopCanRemoveWhatItVisits)
{
  std::vector<ResourceHandle> handles;
  handles.reserve(100);
  for (int i = 0; i < 100; ++i) {
    handles.push_back(crates_.Emplace(i, &destroyed_));
  }

  int visited { 0 };
  {
    const ReadingScope scope(readers_);
    crates_.ForEach(scope, [&](const Crate& crate) -> void {
      crates_.Erase(handles.at(crate.number));
      EXPECT_EQ(crate.number, visited++); // it is still in memory
    });
    EXPECT_EQ(destroyed_, 0);
  }
  readers_.Collect();

  EXPECT_EQ(visited, 100);
  EXPECT_EQ(destroyed_, 100);
}

//=== Constructors and destructors ===----------------------------------------//

NOLINT_TEST_F(ResourceTableTest, ThrowingConstructorLeavesTheTableAsItWas)
{
  crates_.Emplace(1);

  ResourceHandle told(ResourceHandle::kInvalidIndex);
  EXPECT_THROW(crates_.EmplaceWith([&](const ResourceHandle& handle) -> Crate {
    told = handle;
    return Crate(std::stoi("no number"));
  }),
    std::invalid_argument);

  EXPECT_EQ(crates_.Size(), 1U);
  EXPECT_FALSE(crates_.Contains(told));
  EXPECT_EQ(crates_.Emplace(2), told);
}

NOLINT_TEST_F(ResourceTableTest, ItemKnowsItsHandleBeforeItIsFound)
{
  std::optional<ResourceHandle> told;
  const auto handle
    = crates_.EmplaceWith([&](const ResourceHandle& own) -> Crate {
        told = own;
        EXPECT_FALSE(crates_.Contains(own));
        return Crate(5);
      });

  EXPECT_EQ(told, handle);
  EXPECT_TRUE(crates_.Contains(handle));
}

NOLINT_TEST_F(ResourceTableTest, PreparedItemIsFoundOnlyWhenItIsPublished)
{
  const auto make = [this](const ResourceHandle& /*own*/) -> Crate {
    return Crate(5, &destroyed_);
  };

  const auto prepared = crates_.PrepareWith(make);
  EXPECT_EQ(prepared.item->number, 5);
  EXPECT_FALSE(crates_.Contains(prepared.handle));
  EXPECT_TRUE(NumbersInLoop().empty());
  crates_.Publish(prepared.handle);
  EXPECT_THAT(NumbersInLoop(), testing::ElementsAre(5));

  const auto discarded = crates_.PrepareWith(make);
  crates_.Discard(discarded.handle);
  EXPECT_EQ(destroyed_, 1);
  EXPECT_NE(crates_.Emplace(6), discarded.handle);
}

struct Nested {
  Nested(ResourceTable<Nested>& nested_table, const int how_deep)
    : table(nested_table)
    , depth(how_deep)
    , below(how_deep > 0
          ? std::optional { table.Emplace(nested_table, how_deep - 1) }
          : std::nullopt)
  {
  }
  ~Nested()
  {
    if (below) {
      EXPECT_EQ(table.FindExclusive(*below)->depth, depth - 1);
      table.Erase(*below);
    }
  }
  OXYGEN_MAKE_NON_COPYABLE(Nested)
  OXYGEN_MAKE_NON_MOVABLE(Nested)

  ResourceTable<Nested>& table;
  int depth;
  std::optional<ResourceHandle> below;
};

NOLINT_TEST_F(ResourceTableTest, ConstructorAndDestructorCanUseTheTable)
{
  ResourceTable<Nested> nested(kCrate, 0, readers_);

  const auto top = nested.Emplace(nested, 10);
  EXPECT_EQ(nested.Size(), 11U);
  nested.Erase(top);
  EXPECT_TRUE(nested.IsEmpty());
}

NOLINT_TEST(ResourceTableEndTest, EndDestroysAllItems)
{
  int destroyed { 0 };
  ReadingDomain readers;
  {
    ResourceTable<Crate> crates(kCrate, 0, readers);
    for (std::size_t i = 0; i < kSeveralChunks; ++i) {
      crates.Emplace(0, &destroyed);
    }
    const auto removed = crates.Emplace(0, &destroyed);
    {
      const ReadingScope scope(readers);
      crates.Erase(removed);
    }
    EXPECT_EQ(destroyed, 0);
  }
  EXPECT_EQ(destroyed, kSeveralChunks + 1);
}

//! Two items, and each removes the other one when it goes.
NOLINT_TEST(ResourceTableEndTest, EndDestroysItemsThatRemoveOthersOnce)
{
  struct Twin {
    explicit Twin(ResourceTable<Twin>& the_table, int& count_destroyed)
      : table(the_table)
      , destroyed(count_destroyed)
    {
    }
    ~Twin()
    {
      ++destroyed;
      table.Erase(other);
    }
    OXYGEN_MAKE_NON_COPYABLE(Twin)
    OXYGEN_MAKE_NON_MOVABLE(Twin)

    ResourceTable<Twin>& table;
    int& destroyed;
    ResourceHandle other { ResourceHandle::kInvalidIndex };
  };
  int destroyed { 0 };
  ReadingDomain readers;
  const auto end_with_twins = [&] -> void {
    ResourceTable<Twin> twins(kCrate, 0, readers);
    const auto one = twins.Emplace(twins, destroyed);
    const auto two = twins.Emplace(twins, destroyed);
    twins.FindExclusive(one)->other = two;
    twins.FindExclusive(two)->other = one;
  };

  end_with_twins();
  EXPECT_EQ(destroyed, 2);

  // Somebody looks at another table of the same readers.
  const ReadingScope scope(readers);
  end_with_twins();
  EXPECT_EQ(destroyed, 4);
  EXPECT_EQ(readers.WaitingCount(), 0U);
}

NOLINT_TEST_F(ResourceTableTest, ClearRemovesAllAndOldHandlesFindNothing)
{
  const auto shared = crates_.Emplace(1, &destroyed_);
  crates_.Share(shared);
  crates_.Emplace(2, &destroyed_);

  crates_.Clear();

  EXPECT_EQ(destroyed_, 2);
  EXPECT_TRUE(crates_.IsEmpty());
  EXPECT_FALSE(crates_.Contains(shared));
  EXPECT_NE(crates_.Emplace(3), shared);
}

//=== Owners and holds ===----------------------------------------------------//

NOLINT_TEST_F(ResourceTableTest, ItemGoesWithItsLastOwner)
{
  const auto handle = crates_.Emplace(1, &destroyed_);
  EXPECT_TRUE(crates_.Share(handle));
  EXPECT_EQ(crates_.OwnerCount(handle), 2U);

  EXPECT_TRUE(crates_.Erase(handle));
  EXPECT_TRUE(crates_.Contains(handle));
  EXPECT_EQ(destroyed_, 0);

  EXPECT_TRUE(crates_.Erase(handle));
  EXPECT_EQ(destroyed_, 1);
  EXPECT_FALSE(crates_.Share(handle));
  EXPECT_EQ(crates_.OwnerCount(handle), 0U);
}

NOLINT_TEST_F(ResourceTableTest, HeldItemStaysForWhoeverHoldsItOnAnyThread)
{
  const auto handle = crates_.Emplace(7, &destroyed_);
  auto held = crates_.Hold(handle);

  crates_.Erase(handle);
  EXPECT_FALSE(crates_.Contains(handle));
  EXPECT_FALSE(crates_.Hold(handle));

  std::thread([held = std::move(held)] -> void {
    EXPECT_EQ(held->number, 7);
  }).join();
  EXPECT_EQ(destroyed_, 0); // a thread that only looks destroys nothing

  readers_.Collect();
  EXPECT_EQ(destroyed_, 1);
}

//=== Locked access ===-------------------------------------------------------//

NOLINT_TEST_F(ResourceTableTest, LockedAccessSaysWhetherTheItemIsThere)
{
  const auto handle = crates_.Emplace(1);

  EXPECT_TRUE(
    crates_.Write(handle, [](Crate& crate) -> void { crate.number = 2; }));
  int seen { 0 };
  EXPECT_TRUE(crates_.Read(
    handle, [&](const Crate& crate) -> void { seen = crate.number; }));
  EXPECT_EQ(seen, 2);

  crates_.Erase(handle);
  EXPECT_FALSE(crates_.Write(handle, [](Crate&) -> void { FAIL(); }));
  EXPECT_FALSE(crates_.Read(handle, [](const Crate&) -> void { FAIL(); }));
}

//=== Order ===---------------------------------------------------------------//

struct ByNumber {
  auto operator()(const auto& a, const auto& b) const -> bool
  {
    return a.number < b.number;
  }
};

NOLINT_TEST_F(ResourceTableTest, SortedListHasTheOrderAndMovesNothing)
{
  std::vector<int> numbers(1'000);
  std::ranges::generate(
    numbers, [i = 0] mutable -> int { return (i++ * 7) % 1'000; });
  for (const auto number : numbers) {
    crates_.Emplace(number);
  }
  const auto before = NumbersInLoop();

  const auto handles = crates_.Sorted(ReadingScope(readers_), ByNumber {});

  ASSERT_EQ(handles.size(), 1'000U);
  for (int i = 0; i < 1'000; ++i) {
    ASSERT_EQ(crates_.FindExclusive(handles.at(i))->number, i);
  }
  EXPECT_EQ(NumbersInLoop(), before);
}

NOLINT_TEST(ResourceTableOrderTest, SortedTableHasTheOrderAndSaysWhatMoved)
{
  struct Movable {
    int number;
  };
  ReadingDomain readers;
  ResourceTable<Movable> from(kCrate, 0, readers);
  ResourceTable<Movable> to(kCrate, 1, readers);
  for (int i = 0; i < 1'000; ++i) {
    from.Emplace((i * 7) % 1'000);
  }
  const auto shared = from.Emplace(1'000);
  from.Share(shared);

  const auto pairs = from.RearrangeExclusive(to, ByNumber {});

  EXPECT_TRUE(from.IsEmpty());
  EXPECT_FALSE(from.Contains(shared));
  ASSERT_EQ(pairs.size(), 1'001U);
  int expected { 0 };
  to.ForEach(ReadingScope(readers),
    [&](const Movable& item) -> void { EXPECT_EQ(item.number, expected++); });
  EXPECT_EQ(pairs.back().first, shared);
  EXPECT_EQ(to.FindExclusive(pairs.back().second)->number, 1'000);
  EXPECT_EQ(to.OwnerCount(pairs.back().second), 2U);
}

//=== Mistakes that a debug build finds ===-----------------------------------//

#ifndef NDEBUG
NOLINT_TEST_F(ResourceTableTest, DeathLockInsideOfALockStopsTheProgram)
{
  const auto first = crates_.Emplace(1);
  const auto second = crates_.Emplace(2);

  NOLINT_EXPECT_DEATH(crates_.Write(first,
                        [&](Crate&) -> void {
                          crates_.Read(second, [](const Crate&) -> void { });
                        }),
    "inside of locked access");
}

NOLINT_TEST_F(ResourceTableTest, LockInsideOfALockOfAnotherTableIsAllowed)
{
  ResourceTable<Crate> others(kCrate, 1, readers_);
  const auto here = crates_.Emplace(1);
  const auto there = others.Emplace(2);

  EXPECT_TRUE(crates_.Write(here, [&](Crate&) -> void {
    EXPECT_TRUE(others.Write(there, [](Crate&) -> void { }));
  }));
}

NOLINT_TEST_F(ResourceTableTest, DeathScopeOfOtherReadersStopsTheProgram)
{
  ReadingDomain others;
  const auto handle = crates_.Emplace(1);

  NOLINT_EXPECT_DEATH(
    static_cast<void>(crates_.Find(ReadingScope(others), handle)),
    "not one of the readers");
}

NOLINT_TEST(ResourceTableDeathTest, UseDuringExclusiveAccessStopsTheProgram)
{
  const auto rearrange_and_look = [] -> void {
    ReadingDomain readers;
    ResourceTable<int> from(kCrate, 0, readers);
    ResourceTable<int> to(kCrate, 1, readers);
    const auto handle = from.Emplace(1);
    from.Emplace(2);
    from.RearrangeExclusive(to, [&](const int a, const int b) -> bool {
      std::thread([&] -> void {
        static_cast<void>(from.FindExclusive(handle));
      }).join();
      return a < b;
    });
  };
  NOLINT_EXPECT_DEATH(rearrange_and_look(), "another one has exclusive access");
}

NOLINT_TEST(ResourceTableDeathTest, EndWhileAnItemIsHeldStopsTheProgram)
{
  NOLINT_EXPECT_DEATH(
    {
      ReadingDomain readers;
      auto crates = std::make_unique<ResourceTable<Crate>>(kCrate, 0, readers);
      const auto handle = crates->Emplace(1);
      const auto held = crates->Hold(handle);
      crates->Erase(handle);
      crates.reset();
    },
    "while somebody holds an item");
}
#endif

} // namespace
