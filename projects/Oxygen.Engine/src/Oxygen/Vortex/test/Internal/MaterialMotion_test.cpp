//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <tuple>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/SceneSync/RuntimeMotionProducerModule.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Internal/DeformationHistoryCache.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/InitViews/MaterialMotion.h>

namespace oxygen::vortex::testing {
namespace {

  using scenesync::PublishedRuntimeMaterialMotionState;
  using scenesync::PublishedRuntimeMotionSnapshot;

  auto PartOf(const std::uint32_t node) -> PublishedRuntimeMaterialMotionState
  {
    return { .key = { .node_handle = scene::NodeHandle { node, 1U } } };
  }

  auto Collect(const PublishedRuntimeMotionSnapshot& snapshot,
    internal::DeformationHistoryCache& history, const std::uint64_t number)
    -> MaterialMotion
  {
    history.BeginFrame(frame::SequenceNumber { number }, nullptr);
    auto motion = CollectMaterialMotion(observer_ptr { &snapshot }, history);
    history.EndFrame();
    return motion;
  }

  //! Every part of a scene is in the snapshot. Most do nothing.
  NOLINT_TEST(MaterialMotionTest, OnlyPartsThatMoveAreCollected)
  {
    auto offset = PartOf(2U);
    offset.capabilities.uses_world_position_offset = true;
    offset.has_runtime_wpo_input = true;
    auto motion_vector = PartOf(3U);
    motion_vector.capabilities.uses_motion_vector_world_offset = true;
    motion_vector.has_runtime_motion_vector_input = true;
    auto without_input = PartOf(4U);
    without_input.capabilities.uses_world_position_offset = true;
    const auto snapshot = PublishedRuntimeMotionSnapshot {
      .material_motion_states
      = { PartOf(1U), offset, motion_vector, without_input },
    };

    auto history = internal::DeformationHistoryCache {};
    const auto motion = Collect(snapshot, history, 1U);
    ASSERT_EQ(motion.parts.size(), 2U);
    EXPECT_EQ(motion.parts.front().key, offset.key);
    EXPECT_FALSE(motion.parts.front().has_motion_vector_offset);
    EXPECT_EQ(motion.parts.back().key, motion_vector.key);
    EXPECT_TRUE(motion.parts.back().has_motion_vector_offset);
    EXPECT_EQ(motion.current_offsets.size(), 2U);

    EXPECT_TRUE(CollectMaterialMotion(nullptr, history).parts.empty());
  }

  NOLINT_TEST(MaterialMotionTest, PreviousOffsetIsTheOneOfTheLastFrame)
  {
    auto snapshot = PublishedRuntimeMotionSnapshot {
      .material_motion_states = { PartOf(1U) },
    };
    auto& part = snapshot.material_motion_states.front();
    part.capabilities.uses_world_position_offset = true;
    part.has_runtime_wpo_input = true;
    part.wpo_parameter_block0 = { 1.0F, 0.0F, 0.0F, 0.0F };
    auto history = internal::DeformationHistoryCache {};
    std::ignore = Collect(snapshot, history, 1U);

    part.wpo_parameter_block0 = { 2.0F, 0.0F, 0.0F, 0.0F };
    const auto motion = Collect(snapshot, history, 2U);
    ASSERT_EQ(motion.parts.size(), 1U);
    EXPECT_EQ(motion.current_offsets.front().parameter_block0.front(), 2.0F);
    EXPECT_EQ(motion.previous_offsets.front().parameter_block0.front(), 1.0F);
  }

  //! Two parts of one plant, and a part that only says that it moves.
  NOLINT_TEST(MaterialMotionTest, DeformedShapesAreThoseWhoseVerticesMove)
  {
    const auto offset_part
      = [](const std::uint32_t node, const float x) -> auto {
      auto part = PartOf(node);
      part.capabilities.uses_world_position_offset = true;
      part.has_runtime_wpo_input = true;
      part.wpo_parameter_block0 = { x, 0.0F, 0.0F, 0.0F };
      return part;
    };
    auto other_part = offset_part(1U, -2.0F);
    other_part.key.submesh_index = data::SubmeshIndex { 1U };
    auto motion_vector = PartOf(3U);
    motion_vector.capabilities.uses_motion_vector_world_offset = true;
    motion_vector.has_runtime_motion_vector_input = true;
    const auto snapshot = PublishedRuntimeMotionSnapshot {
      .material_motion_states
      = { offset_part(1U, 1.0F), other_part, motion_vector },
    };

    auto history = internal::DeformationHistoryCache {};
    const auto first = FindDeformedShapes(Collect(snapshot, history, 1U));
    ASSERT_EQ(first.size(), 1U);
    EXPECT_EQ(first.front().node, other_part.key.node_handle);
    EXPECT_FLOAT_EQ(first.front().swing, 2.0F);
    EXPECT_TRUE(first.front().moves);

    const auto second = FindDeformedShapes(Collect(snapshot, history, 2U));
    ASSERT_EQ(second.size(), 1U);
    EXPECT_FALSE(second.front().moves);
  }

} // namespace
} // namespace oxygen::vortex::testing
