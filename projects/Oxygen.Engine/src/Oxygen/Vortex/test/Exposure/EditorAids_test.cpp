//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Graphics/Common/Framebuffer.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/Types/ViewOutline.h>
#include <Oxygen/Vortex/Types/ViewPick.h>
#include <Oxygen/Vortex/test/Exposure/Fixtures/ExposureLightingFixture.h>

namespace oxygen::vortex::testing::exposure {

namespace {

  using ::testing::UnorderedElementsAre;

  constexpr auto kExtent = 64U;

  //! Two surfaces side by side, and a camera that sees both.
  class EditorAidsGpuTest : public ExposureLightingGpuTest {
  protected:
    auto SetUp() -> void override
    {
      ExposureLightingGpuTest::SetUp();
      view.viewport = {
        .width = static_cast<float>(kExtent),
        .height = static_cast<float>(kExtent),
      };
      ASSERT_TRUE(camera.GetCamera<scene::PerspectiveCamera>().SetViewport(
        view.viewport));
      ASSERT_TRUE(camera.GetTransform().SetLocalPosition({ 0, 0, 15 }));
      const auto output = CreateRegisteredTexture({
        .width = kExtent,
        .height = kExtent,
        .format = Format::kRGBA32Float,
        .is_render_target = true,
        .initial_state = graphics::ResourceStates::kCommon,
      });
      framebuffer = Backend().CreateFramebuffer(
        graphics::FramebufferDesc {}.AddColorAttachment(output));

      SetSurface(data::MaterialDomain::kOpaque);
      other_node = scene->CreateNode("Other");
      other_node.GetRenderable().SetGeometry(
        mesh_node.GetRenderable().GetGeometry());
      ASSERT_TRUE(mesh_node.GetTransform().SetLocalPosition({ -3, 0, 0 }));
      ASSERT_TRUE(other_node.GetTransform().SetLocalPosition({ 3, 0, 0 }));
      expected_draws = 2U;
      // Until the mesh is there, nothing is drawn.
      ASSERT_NO_FATAL_FAILURE(RenderSurface(false, 0.0F));
    }

    //! The nodes that can be picked anywhere in the picture.
    auto PickAll() -> std::vector<scene::NodeHandle>
    {
      // A pick that never completes outlives this.
      const auto result = std::make_shared<ViewPickResult>();
      renderer_->RequestPublishedRuntimeViewPick(ViewId { surface_view_id },
        std::make_shared<ViewPickRequest>(
          ViewPickRect { .width = kExtent, .height = kExtent },
          [result](
            ViewPickResult picked) -> void { *result = std::move(picked); }));
      // The picture is read back when a later frame starts.
      constexpr auto kFrames = 4U;
      for (auto i = 0U;
        i < kFrames && result->status != ViewPickResult::Status::kCompleted;
        ++i) {
        RenderPublishedSurface(false);
      }
      auto nodes = std::vector<scene::NodeHandle> {};
      EXPECT_EQ(result->status, ViewPickResult::Status::kCompleted);
      for (const auto& hit : result->hits) {
        nodes.push_back(hit.node);
      }
      return nodes;
    }

    //! How many pixels of the outline of a node are in each half of the
    //! picture.
    auto OutlineOf(const scene::SceneNode& node)
      -> std::pair<std::size_t, std::size_t>
    {
      auto wanted = ViewOutline {};
      wanted.nodes = { node.GetHandle() };
      wanted.color = { 0.0F, 1.0F, 0.0F, 1.0F };
      outline = std::make_shared<const ViewOutline>(std::move(wanted));
      RenderPublishedSurface(false);
      outline.reset();
      const auto pixels = ReadFloatTexture(
        *framebuffer->GetDescriptor().color_attachments.front().texture);
      auto found = std::pair<std::size_t, std::size_t> {};
      for (auto i = std::size_t { 0U }; i < pixels.size(); ++i) {
        const auto& pixel = pixels.at(i);
        if (pixel.at(1) > 0.9F && pixel.at(0) < 0.1F) {
          ++(i % kExtent < kExtent / 2U ? found.first : found.second);
        }
      }
      return found;
    }

    scene::SceneNode other_node;
  };

} // namespace

//! A pick names the nodes of the draws that it finds, also when draws came and
//! went since the last one.
NOLINT_TEST_F(EditorAidsGpuTest, PickFindsTheNodesThatAreShown)
{
  ASSERT_NO_FATAL_FAILURE(RenderPublishedSurface(false));
  EXPECT_THAT(PickAll(),
    UnorderedElementsAre(mesh_node.GetHandle(), other_node.GetHandle()));

  mesh_node.GetFlags().SetLocalValue(scene::SceneNodeFlags::kVisible, false);
  expected_draws = 1U;
  EXPECT_THAT(PickAll(), UnorderedElementsAre(other_node.GetHandle()));

  mesh_node.GetFlags().SetLocalValue(scene::SceneNodeFlags::kVisible, true);
  expected_draws = 2U;
  EXPECT_THAT(PickAll(),
    UnorderedElementsAre(mesh_node.GetHandle(), other_node.GetHandle()));
}

//! Only what is selected gets a band, where it is.
NOLINT_TEST_F(EditorAidsGpuTest, OutlineIsAroundTheSelectedNodeOnly)
{
  const auto of_mesh = OutlineOf(mesh_node);
  const auto of_other = OutlineOf(other_node);
  ASSERT_FALSE(HasFatalFailure());
  EXPECT_GT((std::max)(of_mesh.first, of_mesh.second), 0U);
  EXPECT_EQ((std::min)(of_mesh.first, of_mesh.second), 0U);
  EXPECT_GT((std::max)(of_other.first, of_other.second), 0U);
  EXPECT_EQ((std::min)(of_other.first, of_other.second), 0U);
  EXPECT_NE(of_mesh.first > 0U, of_other.first > 0U)
    << "they are on different sides";
}

} // namespace oxygen::vortex::testing::exposure
