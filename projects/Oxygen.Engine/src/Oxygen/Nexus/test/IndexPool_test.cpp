//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <latch>
#include <limits>
#include <map>
#include <random>
#include <set>
#include <span>
#include <thread>
#include <vector>

#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Nexus/IndexPool.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::nexus {
struct IndexPoolTestAccess {
  static auto SetGeneration(IndexPool<std::uint32_t>& pool,
    const std::uint32_t index, const std::uint32_t generation) -> void
  {
    pool.slots_.at(index).generation = generation;
  }
};
} // namespace oxygen::nexus

namespace {
using oxygen::bindless::Generation;
using oxygen::bindless::HeapIndex;
using oxygen::nexus::IndexPool;
using oxygen::nexus::IndexPoolTestAccess;
namespace frame = oxygen::frame;

using Pool = IndexPool<std::uint32_t>;
using Handle = Pool::Handle;

constexpr auto kSlotCount = frame::kFramesInFlight.get();

//! Begins the frames that follow, as the engine loop does.
class Frames {
public:
  auto Next(Pool& pool) -> void
  {
    slot_ = (slot_ + 1U) % kSlotCount;
    pool.OnBeginFrame(frame::Slot { slot_ });
  }

private:
  std::uint32_t slot_ { 0U };
};

NOLINT_TEST(IndexPoolTest, NewIndicesComeWithoutAGap)
{
  IndexPool<HeapIndex> pool;
  for (auto expected = 0U; expected < 100U; ++expected) {
    const auto handle = pool.Allocate();
    EXPECT_EQ(handle.index, HeapIndex { expected });
    EXPECT_EQ(handle.generation, Generation { 1U });
    EXPECT_TRUE(pool.IsHandleCurrent(handle));
  }
  EXPECT_EQ(pool.IndexCount(), 100U);
}

NOLINT_TEST(IndexPoolTest, ReleasedIndexWaitsForItsFrameSlot)
{
  Pool pool;
  Frames frames;
  const auto first = pool.Allocate();
  EXPECT_TRUE(pool.Release(first));
  EXPECT_FALSE(pool.IsHandleCurrent(first));

  for (auto frame = 1U; frame < kSlotCount; ++frame) {
    frames.Next(pool);
    EXPECT_NE(pool.Allocate().index, first.index);
  }
  EXPECT_EQ(pool.GetTelemetrySnapshot().pending_count, 1U);

  frames.Next(pool);
  const auto second = pool.Allocate();
  EXPECT_EQ(second.index, first.index);
  EXPECT_EQ(second.generation, Generation { first.generation.get() + 1U });
  EXPECT_TRUE(pool.IsHandleCurrent(second));
  EXPECT_FALSE(pool.IsHandleCurrent(first));
  EXPECT_EQ(pool.GetTelemetrySnapshot().pending_count, 0U);
  EXPECT_EQ(pool.GetTelemetrySnapshot().reclaimed_count, 1U);
}

NOLINT_TEST(IndexPoolTest, IndexReleasedNowIsNextToBeUsed)
{
  Pool pool;
  const auto first = pool.Allocate();
  EXPECT_TRUE(pool.ReleaseNow(first));
  EXPECT_FALSE(pool.IsHandleCurrent(first));

  const auto second = pool.Allocate();
  EXPECT_EQ(second.index, first.index);
  EXPECT_EQ(second.generation, Generation { first.generation.get() + 1U });
  EXPECT_EQ(pool.IndexCount(), 1U);
}

NOLINT_TEST(IndexPoolTest, SpanDoesWhatSingleCallsDo)
{
  Pool together;
  Pool one_by_one;
  Frames together_frames;
  Frames one_by_one_frames;
  for (const auto count : { 5U, 70U, 3U, 200U, 64U }) {
    auto handles = std::vector<Handle>(count);
    together.Allocate(handles);
    for (const auto& handle : handles) {
      EXPECT_EQ(one_by_one.Allocate(), handle);
    }
    EXPECT_EQ(together.Release(handles), handles.size());
    for (const auto& handle : handles) {
      EXPECT_TRUE(one_by_one.Release(handle));
    }
    together_frames.Next(together);
    one_by_one_frames.Next(one_by_one);
  }
  EXPECT_EQ(together.IndexCount(), one_by_one.IndexCount());
}

NOLINT_TEST(IndexPoolTest, SecondReleaseIsRefusedAndCounted)
{
  Pool pool;
  Frames frames;
  const auto first = pool.Allocate();
  EXPECT_TRUE(pool.Release(first));
  EXPECT_FALSE(pool.Release(first));
  EXPECT_FALSE(pool.ReleaseNow(first));
  EXPECT_EQ(pool.GetTelemetrySnapshot().duplicate_reject_count, 2U);
  EXPECT_EQ(pool.GetTelemetrySnapshot().stale_reject_count, 0U);

  for (auto frame = 0U; frame < kSlotCount; ++frame) {
    frames.Next(pool);
  }
  const auto second = pool.Allocate();
  ASSERT_EQ(second.index, first.index);
  EXPECT_FALSE(pool.Release(first));
  EXPECT_TRUE(pool.IsHandleCurrent(second));
  EXPECT_EQ(pool.GetTelemetrySnapshot().stale_reject_count, 1U);
}

NOLINT_TEST(IndexPoolTest, ReleaseOfManySaysHowManyWereCurrent)
{
  Pool pool;
  auto handles = std::array<Handle, 4> {};
  pool.Allocate(handles);
  EXPECT_TRUE(pool.Release(handles.at(2)));
  EXPECT_EQ(pool.Release(handles), 3U);
}

NOLINT_TEST(IndexPoolTest, UnknownHandlesAreNotCurrent)
{
  Pool pool;
  EXPECT_FALSE(pool.IsHandleCurrent({}));
  EXPECT_FALSE(pool.Release(Handle {}));

  const auto known = pool.Allocate();
  EXPECT_FALSE(pool.IsHandleCurrent({
    .index = known.index,
    .generation = Generation { 0U },
  }));
  EXPECT_FALSE(pool.IsHandleCurrent({
    .index = known.index + 1U,
    .generation = known.generation,
  }));
  EXPECT_TRUE(pool.IsHandleCurrent(known));
}

NOLINT_TEST(IndexPoolTest, IndexIsNotUsedAfterItsLastGeneration)
{
  constexpr auto kLastGeneration = std::numeric_limits<std::uint32_t>::max();
  Pool pool;
  Frames frames;
  auto last = pool.Allocate();
  IndexPoolTestAccess::SetGeneration(pool, last.index, kLastGeneration);
  last.generation = Generation { kLastGeneration };

  EXPECT_TRUE(pool.Release(last));
  EXPECT_FALSE(pool.IsHandleCurrent(last));
  EXPECT_FALSE(pool.Release(last));
  EXPECT_EQ(pool.GetTelemetrySnapshot().exhausted_slots, 1U);
  EXPECT_EQ(pool.GetTelemetrySnapshot().duplicate_reject_count, 1U);
  EXPECT_EQ(pool.GetTelemetrySnapshot().pending_count, 0U);

  for (auto frame = 0U; frame < kSlotCount; ++frame) {
    frames.Next(pool);
    EXPECT_NE(pool.Allocate().index, last.index);
  }
}

NOLINT_TEST(IndexPoolTest, ReleasesFromOtherThreadsLoseNoIndex)
{
  constexpr auto kWorkers = std::size_t { 4U };
  constexpr auto kHandlesOfWorker = std::size_t { 2000U };
  Pool pool;
  Frames frames;
  auto handles = std::vector<Handle>(kWorkers * kHandlesOfWorker);
  pool.Allocate(handles);

  auto current = std::set<std::uint32_t> {};
  {
    std::latch start(static_cast<std::ptrdiff_t>(kWorkers) + 1);
    auto workers = std::vector<std::jthread> {};
    for (auto worker = std::size_t { 0U }; worker < kWorkers; ++worker) {
      workers.emplace_back(
        [&pool, &start,
          mine = std::span { handles }.subspan(
            worker * kHandlesOfWorker, kHandlesOfWorker)]() -> void {
          start.arrive_and_wait();
          for (const auto& handle : mine) {
            EXPECT_TRUE(pool.IsHandleCurrent(handle));
            EXPECT_TRUE(pool.Release(handle));
          }
        });
    }
    start.arrive_and_wait();
    for (auto frame = 0U; frame < 1000U; ++frame) {
      frames.Next(pool);
      EXPECT_TRUE(current.insert(pool.Allocate().index).second);
    }
  }
  for (auto frame = 0U; frame < kSlotCount; ++frame) {
    frames.Next(pool);
  }

  // Whatever is not in use is free now, so no new index has to be made.
  const auto count = pool.IndexCount();
  auto rest = std::vector<Handle>(count - current.size());
  pool.Allocate(rest);
  EXPECT_EQ(pool.IndexCount(), count);
  for (const auto& handle : rest) {
    EXPECT_TRUE(current.insert(handle.index).second);
  }
}

//! What a pool promises, written with sets, to compare with it.
class PoolModel {
public:
  auto OnAllocated(const Handle& handle) -> void
  {
    EXPECT_FALSE(live_.contains(handle.index));
    EXPECT_FALSE(waiting_.contains(handle.index));
    EXPECT_EQ(handle.generation, Generation { ++lives_[handle.index] });
    live_.emplace(handle.index, handle);
  }
  auto OnReleased(const Handle& handle, const bool now) -> void
  {
    live_.erase(handle.index);
    if (!now) {
      waiting_.emplace(handle.index, frame_ + kSlotCount);
    }
    ended_.push_back(handle);
  }
  auto OnNextFrame() -> void
  {
    ++frame_;
    std::erase_if(waiting_,
      [this](const auto& entry) -> bool { return entry.second == frame_; });
  }
  auto Check(const Pool& pool) const -> void
  {
    EXPECT_EQ(pool.IndexCount(), lives_.size());
    EXPECT_EQ(pool.GetTelemetrySnapshot().pending_count, waiting_.size());
    for (const auto& [index, handle] : live_) {
      EXPECT_TRUE(pool.IsHandleCurrent(handle));
    }
  }
  [[nodiscard]] auto Live() const -> const auto& { return live_; }
  [[nodiscard]] auto Ended() const -> const auto& { return ended_; }

private:
  std::map<std::uint32_t, Handle> live_;
  std::map<std::uint32_t, std::uint32_t> waiting_; //!< Until which frame.
  std::map<std::uint32_t, std::uint32_t> lives_; //!< How many it had.
  std::vector<Handle> ended_;
  std::uint32_t frame_ { 0U };
};

class IndexPoolRandomTest : public testing::TestWithParam<std::uint32_t> { };

NOLINT_TEST_P(IndexPoolRandomTest, DoesWhatTheModelDoes)
{
  constexpr auto kFrames = 300U;
  constexpr auto kMostInFrame = 40U;
  auto random = std::mt19937 { GetParam() };
  const auto below = [&random](const std::size_t end) -> std::size_t {
    return std::uniform_int_distribution<std::size_t> { 0U, end - 1U }(random);
  };
  Pool pool;
  Frames frames;
  PoolModel model;

  for (auto frame = 0U; frame < kFrames; ++frame) {
    auto made = std::vector<Handle>(below(kMostInFrame));
    pool.Allocate(made);
    for (const auto& handle : made) {
      model.OnAllocated(handle);
    }
    for (auto left = below(kMostInFrame); left > 0U && !model.Live().empty();
      --left) {
      const auto handle = std::next(model.Live().begin(),
        static_cast<std::ptrdiff_t>(below(model.Live().size())))
                            ->second;
      const auto now = below(4U) == 0U;
      EXPECT_TRUE(now ? pool.ReleaseNow(handle) : pool.Release(handle));
      model.OnReleased(handle, now);
    }
    if (!model.Ended().empty()) {
      EXPECT_FALSE(pool.Release(model.Ended().at(below(model.Ended().size()))));
    }
    frames.Next(pool);
    model.OnNextFrame();
    model.Check(pool);
  }
}

INSTANTIATE_TEST_SUITE_P(Seeds, IndexPoolRandomTest, testing::Range(0U, 16U));

} // namespace
