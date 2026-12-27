//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <concepts>
#include <cstdint>
#include <memory>
#include <random>
#include <span>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>

namespace oxygen::vortex::sceneprep::testing {
namespace {

  // Mistakes that must not compile.

  template <typename Index>
  concept FindsShape
    = requires(const ShapeRows& rows, Index index) { rows.At(index); };
  static_assert(FindsShape<ShapeIndex>);
  static_assert(!FindsShape<LightSelectionIndex>);
  static_assert(!FindsShape<std::uint32_t>);

  template <typename Id>
  concept EndsRow = requires(ShapeRows& rows, Id id) { rows.Release(id); };
  static_assert(EndsRow<ShapeHandle>);
  static_assert(!EndsRow<ShapeIndex>);

  template <typename Id>
  concept TellsLife
    = requires(const ShapeRows& rows, Id id) { rows.IsHandleCurrent(id); };
  static_assert(TellsLife<ShapeHandle>);
  static_assert(!TellsLife<ShapeIndex>);

  static_assert(
    !std::equality_comparable_with<scene::LookRevision, scene::PlaceRevision>);
  static_assert(
    !std::equality_comparable_with<scene::StartRevision, scene::PlaceRevision>);

  // Whoever only reads the rows can neither change them nor send them.
  template <typename Rows>
  concept IsWritten = requires(
    Rows& rows, RowWritePass& pass, std::span<const PlaceWrite> places) {
    { rows.At(ShapeIndex {}) } -> std::same_as<ShapeOnCpu&>;
    rows.Add({});
    pass.MakeBatch(rows.OnGpu(), places);
  };
  static_assert(IsWritten<ShapeRows>);
  static_assert(!IsWritten<const ShapeRows>);

  //! An index never stands for two shapes, and the handle of a shape that is
  //! gone is refused.
  NOLINT_TEST(ShapeRowsTest, NoIndexStandsForTwoShapes)
  {
    constexpr auto kSeeds = 16U;
    constexpr auto kFrames = 200U;
    constexpr auto kMostChanges = 6U;

    const auto gfx = std::make_shared<vortex::testing::FakeGraphics>();
    gfx->CreateCommandQueues(graphics::SingleQueueStrategy());
    for (auto seed = 0U; seed < kSeeds; ++seed) {
      SCOPED_TRACE(seed);
      // The same in each run.
      // NOLINTNEXTLINE(bugprone-random-generator-seed)
      auto random = std::mt19937 { seed };
      auto rows = ShapeRows { observer_ptr { gfx.get() } };
      auto live = std::vector<ShapeHandle> {};
      auto gone = std::vector<ShapeHandle> {};
      auto next_node = 1U;

      for (auto number = 0U; number < kFrames; ++number) {
        rows.OnFrameStart(
          frame::Slot { number % frame::kFramesInFlight.get() });
        for (auto i = random() % kMostChanges; i > 0U; --i) {
          const auto node = scene::NodeHandle { next_node++, 1U };
          const auto handle = rows.Add({ .node = node });
          EXPECT_EQ(rows.At(handle.index).node, node);
          EXPECT_FALSE(std::ranges::contains(live, handle.index,
            [](const auto& other) -> ShapeIndex { return other.index; }));
          live.push_back(handle);
        }
        for (auto i = random() % kMostChanges; i > 0U && !live.empty(); --i) {
          std::swap(live.at(random() % live.size()), live.back());
          rows.Release(live.back());
          gone.push_back(live.back());
          live.pop_back();
        }
      }

      EXPECT_TRUE(std::ranges::all_of(live, [&](const auto handle) -> bool {
        return rows.IsHandleCurrent(handle);
      }));
      EXPECT_TRUE(std::ranges::none_of(gone, [&](const auto handle) -> bool {
        return rows.IsHandleCurrent(handle);
      }));
      EXPECT_EQ(rows.AddedCount() - rows.ReleasedCount(), live.size());
      EXPECT_LT(rows.RowCount(), rows.AddedCount());
    }
  }

} // namespace
} // namespace oxygen::vortex::sceneprep::testing
