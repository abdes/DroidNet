//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <atomic>
#include <chrono>
#include <cstddef>
#include <latch>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ReadingDomain.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedLogCapture.h>

using oxygen::Held;
using oxygen::ItemKeeper;
using oxygen::ReadingDomain;
using oxygen::ReadingScope;
using oxygen::testing::ScopedLogCapture;

namespace {

//! Remembers what was destroyed, and on which thread.
class RememberingKeeper final : public ItemKeeper {
public:
  auto Destroy(const Item item) -> void override
  {
    destroyed.push_back(item);
    thread = std::this_thread::get_id();
  }
  auto LetGo(const Item item) -> void override { let_go.push_back(item); }

  std::vector<Item> destroyed;
  std::vector<Item> let_go;
  std::thread::id thread;
};

class ReadingDomainTest : public testing::Test {
protected:
  // NOLINTBEGIN(*-non-private-member-variables-in-classes)
  RememberingKeeper keeper_;
  ReadingDomain readers_;
  // NOLINTEND(*-non-private-member-variables-in-classes)
};

NOLINT_TEST_F(ReadingDomainTest, WithoutReadersAnItemIsDestroyedAtOnce)
{
  readers_.Retire(keeper_, 1);

  EXPECT_THAT(keeper_.destroyed, testing::ElementsAre(1));
  EXPECT_EQ(readers_.WaitingCount(), 0U);
}

NOLINT_TEST_F(ReadingDomainTest, ItemWaitsForAScopeThatIsOlder)
{
  {
    const ReadingScope scope(readers_);
    readers_.Retire(keeper_, 1);
    readers_.Collect();
    EXPECT_TRUE(keeper_.destroyed.empty());
    EXPECT_EQ(readers_.WaitingCount(), 1U);
  }
  EXPECT_TRUE(keeper_.destroyed.empty()); // to close a scope destroys nothing

  readers_.Collect();
  EXPECT_THAT(keeper_.destroyed, testing::ElementsAre(1));
}

NOLINT_TEST_F(ReadingDomainTest, ItemDoesNotWaitForAScopeThatIsYounger)
{
  std::optional<ReadingScope> older(std::in_place, readers_);
  readers_.Retire(keeper_, 1);
  const ReadingScope younger(readers_);
  readers_.Retire(keeper_, 2);

  older.reset();
  readers_.Collect();

  EXPECT_THAT(keeper_.destroyed, testing::ElementsAre(1));
}

NOLINT_TEST_F(ReadingDomainTest, OtherReadersDoNotHoldItUp)
{
  ReadingDomain others;
  const ReadingScope scope(others);

  readers_.Retire(keeper_, 1);

  EXPECT_FALSE(scope.IsOf(readers_));
  EXPECT_THAT(keeper_.destroyed, testing::ElementsAre(1));
}

//! Work can begin on one thread and end on another, and its scope with it.
NOLINT_TEST_F(ReadingDomainTest, ScopeCanBeClosedOnAnotherThread)
{
  ReadingScope scope(readers_);
  readers_.Retire(keeper_, 1);

  std::thread([moved = std::move(scope)] mutable -> void {
    const auto closed_here = std::move(moved);
  }).join();
  EXPECT_TRUE(keeper_.destroyed.empty());

  readers_.Collect();
  EXPECT_THAT(keeper_.destroyed, testing::ElementsAre(1));
  EXPECT_EQ(keeper_.thread, std::this_thread::get_id());
}

NOLINT_TEST_F(ReadingDomainTest, ItemThatIsRetiredLaterWaitsForACollect)
{
  readers_.RetireLater(keeper_, 1);
  EXPECT_TRUE(keeper_.destroyed.empty());

  readers_.Retire(keeper_, 2);
  EXPECT_THAT(keeper_.destroyed, testing::ElementsAre(1, 2));
}

NOLINT_TEST_F(ReadingDomainTest, KeeperThatEndsGetsItsOwnItemsOnly)
{
  RememberingKeeper other;
  std::optional<ReadingScope> scope(std::in_place, readers_);
  readers_.Retire(keeper_, 1);
  readers_.Retire(other, 2);
  readers_.Retire(keeper_, 3);
  scope.reset();

  readers_.CollectAllOf(keeper_);
  EXPECT_THAT(keeper_.destroyed, testing::ElementsAre(1, 3));
  EXPECT_TRUE(other.destroyed.empty());

  readers_.Collect();
  EXPECT_THAT(other.destroyed, testing::ElementsAre(2));
}

//! The keeper has to stay until the last of its items has gone.
NOLINT_TEST(ReadingDomainThreadsTest, KeeperThatEndsWaitsForAnotherThread)
{
  class SlowKeeper final : public ItemKeeper {
  public:
    auto Destroy(Item /*item*/) -> void override
    {
      begun.count_down();
      std::this_thread::sleep_for(std::chrono::milliseconds { 50 });
      finished = true;
    }

    std::latch begun { 1 };
    std::atomic<bool> finished { false };
  };
  ReadingDomain readers;
  SlowKeeper keeper;
  std::jthread other([&] -> void { readers.Retire(keeper, 1); });
  keeper.begun.wait();

  readers.CollectAllOf(keeper);

  EXPECT_TRUE(keeper.finished);
}

//! The destructor of an item can remove others.
NOLINT_TEST(ReadingDomainReentryTest, DestroyCanRetireMore)
{
  class Chain final : public ItemKeeper {
  public:
    explicit Chain(ReadingDomain& readers)
      : readers_(readers)
    {
    }
    auto Destroy(const Item item) -> void override
    {
      ++count;
      if (item > 1) {
        readers_.Retire(*this, item - 1);
      }
    }
    int count { 0 };

  private:
    ReadingDomain& readers_;
  };
  ReadingDomain readers;
  Chain chain(readers);

  readers.Retire(chain, 5);

  EXPECT_EQ(chain.count, 5);
}

NOLINT_TEST_F(ReadingDomainTest, LogNamesTheScopeThatHoldsUpTooMuchOnce)
{
  const ScopedLogCapture log("ReadingDomainTest", loguru::Verbosity_WARNING);
  {
    const ReadingScope scope(readers_, "a tool that forgot");
    for (std::size_t i = 0; i < ReadingDomain::kManyWaiting + 10; ++i) {
      readers_.Retire(keeper_, i);
    }
    EXPECT_EQ(log.Count("a tool that forgot"), 1);
  }

  readers_.Retire(keeper_, 0);
  EXPECT_EQ(readers_.WaitingCount(), 0U);
  EXPECT_EQ(keeper_.destroyed.size(), ReadingDomain::kManyWaiting + 11);
}

NOLINT_TEST_F(ReadingDomainTest, HeldLetsGoOnceHoweverOftenItMoves)
{
  int value { 7 };
  {
    Held<int> first(keeper_, 1, &value);
    Held<int> second(std::move(first));
    Held<int> third;
    third = std::move(second);
    EXPECT_FALSE(first); // NOLINT(bugprone-use-after-move): it is tested here.
    ASSERT_TRUE(third);
    EXPECT_EQ(*third, 7);
    EXPECT_TRUE(keeper_.let_go.empty());
  }
  EXPECT_THAT(keeper_.let_go, testing::ElementsAre(1));
}

} // namespace
