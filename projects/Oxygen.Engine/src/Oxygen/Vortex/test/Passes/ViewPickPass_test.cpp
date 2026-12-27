//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Passes/ViewPickPass.h>
#include <Oxygen/Vortex/Types/ViewPick.h>

namespace {

using oxygen::scene::NodeHandle;
using oxygen::vortex::ViewPickPass;
using oxygen::vortex::ViewPickRect;
using oxygen::vortex::ViewPickRequest;
using oxygen::vortex::ViewPickResult;
using DrawSource = ViewPickPass::DrawSource;

//! A pick image with `padding` extra words per row, all empty.
class PickImage {
public:
  struct Size {
    std::uint32_t width { 0U };
    std::uint32_t height { 0U };
  };
  struct Texel {
    std::uint32_t x { 0U };
    std::uint32_t y { 0U };
  };
  struct Hit {
    std::uint32_t draw_index { 0U };
    float depth { 0.0F };
  };

  explicit PickImage(const Size size, const std::size_t padding = 0U)
    : size_(size)
    , stride_((static_cast<std::size_t>(size.width) * 2U) + padding)
    , texels_(stride_ * size.height, 0U)
  {
  }

  auto Set(const Texel at, const Hit hit) -> void
  {
    const auto offset = (static_cast<std::size_t>(at.y) * stride_)
      + (static_cast<std::size_t>(at.x) * 2U);
    texels_[offset] = hit.draw_index + 1U;
    texels_[offset + 1U] = std::bit_cast<std::uint32_t>(hit.depth);
  }

  [[nodiscard]] auto View() const -> ViewPickPass::PickImage
  {
    return {
      .texels = texels_,
      .width = size_.width,
      .height = size_.height,
      .row_stride = stride_,
    };
  }

private:
  Size size_;
  std::size_t stride_;
  std::vector<std::uint32_t> texels_;
};

auto Geometry(const ViewPickRect rect) -> ViewPickPass::PickGeometry
{
  return {
    .rect = rect,
    .viewport = { .top_left_x = 0.0F,
      .top_left_y = 0.0F,
      .width = 100.0F,
      .height = 100.0F,
      .min_depth = 0.0F,
      .max_depth = 1.0F, },
    .inv_view_proj = glm::mat4 { 1.0F },
    .reverse_z = true,
  };
}

NOLINT_TEST(ViewPickPassTest, EmptyImageCompletesWithoutHits)
{
  const auto image = PickImage({ .width = 3U, .height = 3U });
  const auto sources = std::vector<DrawSource> {
    { .node = NodeHandle(1U), .submesh_index = oxygen::data::SubmeshIndex {} },
  };

  const auto result = ViewPickPass::ResolveHits(image.View(), sources,
    Geometry({ .x = 0U, .y = 0U, .width = 3U, .height = 3U }));

  EXPECT_EQ(result.status, ViewPickResult::Status::kCompleted);
  EXPECT_TRUE(result.hits.empty());
  EXPECT_FALSE(result.world_position.has_value());
}

NOLINT_TEST(ViewPickPassTest, HitsOrderByCentreDistanceThenDepth)
{
  // Node B is nearer to the camera, node A is under the cursor.
  auto image = PickImage({ .width = 5U, .height = 5U });
  image.Set({ .x = 2U, .y = 2U }, { .draw_index = 0U, .depth = 0.2F });
  image.Set({ .x = 0U, .y = 0U }, { .draw_index = 1U, .depth = 0.9F });
  const auto sources = std::vector<DrawSource> {
    { .node = NodeHandle(1U), .submesh_index = oxygen::data::SubmeshIndex {} },
    { .node = NodeHandle(2U), .submesh_index = oxygen::data::SubmeshIndex {} },
  };

  const auto result = ViewPickPass::ResolveHits(image.View(), sources,
    Geometry({ .x = 0U, .y = 0U, .width = 5U, .height = 5U }));

  ASSERT_EQ(result.hits.size(), 2U);
  EXPECT_EQ(result.hits[0].node, NodeHandle(1U));
  EXPECT_FLOAT_EQ(result.hits[0].center_distance, 0.0F);
  EXPECT_EQ(result.hits[1].node, NodeHandle(2U));
}

NOLINT_TEST(ViewPickPassTest, EqualDistanceHitsPreferTheNearerSurface)
{
  // Reverse-Z: a larger depth is nearer.
  auto image = PickImage({ .width = 3U, .height = 1U });
  image.Set({ .x = 0U, .y = 0U }, { .draw_index = 0U, .depth = 0.3F });
  image.Set({ .x = 2U, .y = 0U }, { .draw_index = 1U, .depth = 0.6F });
  const auto sources = std::vector<DrawSource> {
    { .node = NodeHandle(1U), .submesh_index = oxygen::data::SubmeshIndex {} },
    { .node = NodeHandle(2U), .submesh_index = oxygen::data::SubmeshIndex {} },
  };

  const auto result = ViewPickPass::ResolveHits(image.View(), sources,
    Geometry({ .x = 0U, .y = 0U, .width = 3U, .height = 1U }));

  ASSERT_EQ(result.hits.size(), 2U);
  EXPECT_EQ(result.hits[0].node, NodeHandle(2U));
}

NOLINT_TEST(ViewPickPassTest, NodeDrawsMergeIntoOneHitWithClosestSlot)
{
  // Two submeshes of one node: the slot comes from the pixel closest to the
  // centre, the depth from the node's nearest pixel.
  auto image = PickImage({ .width = 3U, .height = 3U });
  image.Set({ .x = 1U, .y = 1U }, { .draw_index = 0U, .depth = 0.4F });
  image.Set({ .x = 0U, .y = 0U }, { .draw_index = 1U, .depth = 0.8F });
  const auto sources = std::vector<DrawSource> {
    {
      .node = NodeHandle(7U),
      .submesh_index = oxygen::data::SubmeshIndex { 3U },
    },
    {
      .node = NodeHandle(7U),
      .submesh_index = oxygen::data::SubmeshIndex { 5U },
    },
  };

  const auto result = ViewPickPass::ResolveHits(image.View(), sources,
    Geometry({ .x = 0U, .y = 0U, .width = 3U, .height = 3U }));

  ASSERT_EQ(result.hits.size(), 1U);
  EXPECT_EQ(result.hits[0].submesh_index, oxygen::data::SubmeshIndex { 3U });
  EXPECT_FLOAT_EQ(result.hits[0].depth, 0.8F);
}

NOLINT_TEST(ViewPickPassTest, UnknownDrawIndicesAndRowPaddingAreIgnored)
{
  auto image = PickImage({ .width = 2U, .height = 2U }, 6U);
  image.Set({ .x = 1U, .y = 1U }, { .draw_index = 0U, .depth = 0.5F });
  image.Set({ .x = 0U, .y = 1U }, { .draw_index = 42U, .depth = 0.9F });
  const auto sources = std::vector<DrawSource> {
    { .node = NodeHandle(3U), .submesh_index = oxygen::data::SubmeshIndex {} },
  };

  const auto result = ViewPickPass::ResolveHits(image.View(), sources,
    Geometry({ .x = 0U, .y = 0U, .width = 2U, .height = 2U }));

  ASSERT_EQ(result.hits.size(), 1U);
  EXPECT_EQ(result.hits[0].node, NodeHandle(3U));
}

NOLINT_TEST(ViewPickPassTest, WorldPositionUnprojectsTheFirstHitPixel)
{
  // With an identity inverse view-projection the world position is the NDC
  // position of the pixel centre in the full viewport.
  auto image = PickImage({ .width = 1U, .height = 1U });
  image.Set({ .x = 0U, .y = 0U }, { .draw_index = 0U, .depth = 0.25F });
  const auto sources = std::vector<DrawSource> {
    { .node = NodeHandle(1U), .submesh_index = oxygen::data::SubmeshIndex {} },
  };

  const auto result = ViewPickPass::ResolveHits(image.View(), sources,
    Geometry({ .x = 74U, .y = 24U, .width = 1U, .height = 1U }));

  ASSERT_TRUE(result.world_position.has_value());
  const auto position = result.world_position.value_or(glm::vec3 { 0.0F });
  EXPECT_NEAR(position.x, 0.49F, 1.0e-5F);
  EXPECT_NEAR(position.y, 0.51F, 1.0e-5F);
  EXPECT_NEAR(position.z, 0.25F, 1.0e-6F);
}

NOLINT_TEST(ViewPickPassTest, RequestCompletesExactlyOnce)
{
  auto calls = 0;
  auto status = ViewPickResult::Status::kCompleted;
  {
    auto request = std::make_shared<ViewPickRequest>(
      ViewPickRect {}, [&](const ViewPickResult& result) -> void {
        ++calls;
        status = result.status;
      });
    request->Complete(ViewPickResult {
      .status = ViewPickResult::Status::kFailed,
      .hits = {},
      .world_position = std::nullopt,
    });
    request->Complete(ViewPickResult {});
  }

  EXPECT_EQ(calls, 1);
  EXPECT_EQ(status, ViewPickResult::Status::kFailed);
}

NOLINT_TEST(ViewPickPassTest, DroppedRequestCompletesCancelled)
{
  auto status = ViewPickResult::Status::kCompleted;
  {
    const auto request = std::make_shared<ViewPickRequest>(ViewPickRect {},
      [&](const ViewPickResult& result) -> void { status = result.status; });
  }

  EXPECT_EQ(status, ViewPickResult::Status::kCancelled);
}

} // namespace
