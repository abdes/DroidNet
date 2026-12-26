//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <memory>
#include <optional>

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float4.hpp>

#include <Oxygen/Core/Types/CameraAspectMode.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Camera/Orthographic.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/test/SceneTest.h>
#include <Oxygen/Testing/GTest.h>

// ProjectionConvention removed; tests assume engine canonical projection
using oxygen::scene::OrthographicCamera;
using oxygen::scene::OrthographicCameraSettings;
using oxygen::scene::Scene;
using oxygen::scene::SceneNode;
using oxygen::scene::testing::Present;
using testing::Test;

namespace {

//! A node with a camera of its own.
class OrthographicCameraTest : public Test {
protected:
  auto SetUp() -> void override { ASSERT_TRUE(camera_.Attach()); }

  [[nodiscard]] auto Camera() const -> const OrthographicCamera&
  {
    return Present(node_.GetCameraAs<OrthographicCamera>()).get();
  }

  std::shared_ptr<Scene> scene_ { std::make_shared<Scene>("camera") };
  SceneNode node_ { scene_->CreateNode("camera") };
  SceneNode::Camera<OrthographicCamera> camera_ {
    node_.GetCamera<OrthographicCamera>(),
  };
};

class D3d12OrthographicCameraTest : public OrthographicCameraTest { };
class VulkanOrthographicCameraTest : public OrthographicCameraTest { };

// -----------------------------------------------------------------------------
// OrthographicCamera: Basic Functionality
// -----------------------------------------------------------------------------

//! Default construction and parameter accessors
/*!
 Scenario: Construct a D3D12 orthographic camera and verify default extents and
 viewport.
*/
NOLINT_TEST_F(D3d12OrthographicCameraTest, DefaultParameters)
{
  // Arrange/Act: Camera is default constructed in SetUp

  // Assert
  EXPECT_EQ(Camera().GetExtents(),
    (std::array<float, 6> { -1, 1, -1, 1, 0.1F, 1000.0F }));
  EXPECT_FALSE(Camera().GetViewport().has_value());
  EXPECT_EQ(Camera().GetAspectMode(), oxygen::CameraAspectMode::kAuto);
}

//! Setters and getters for extents and viewport
/*!
 Scenario: Set and get orthographic extents and viewport, then reset viewport.

 This test simulates a real-world camera setup in a 2D editor or top-down game.
 The camera is configured to view a specific region of world space by setting
 its extents, and a custom viewport is assigned to render to a portion of the
 window (such as a minimap or UI panel). The test verifies that the camera's
 state updates as expected when these parameters are changed and reset, just as
 would occur in an actual application or engine.

 @see OrthographicCamera
*/
NOLINT_TEST_F(D3d12OrthographicCameraTest, SettersAndGetters)
{
  // Arrange

  // Act
  camera_.SetExtents(-2, 2, -3, 3, 0.5F, 500.0F);
  oxygen::ViewPort vp {
    .top_left_x = 10.F,
    .top_left_y = 20.F,
    .width = 640.F,
    .height = 480.F,
    .min_depth = 0.F,
    .max_depth = 1.F,
  };
  camera_.SetViewport(vp);

  // Assert
  EXPECT_EQ(Camera().GetExtents(),
    (std::array<float, 6> { -2, 2, -3, 3, 0.5F, 500.0F }));
  const auto viewport = Camera().GetViewport();
  ASSERT_HAS_VALUE(viewport);
  EXPECT_EQ(*viewport, vp);

  // Act
  camera_.SetViewport(std::nullopt);

  // Assert
  EXPECT_FALSE(Camera().GetViewport().has_value());
}

//! Projection matrix calculation
/*! Scenario: Set extents and verify the projection matrix scale for D3D12. */
NOLINT_TEST_F(D3d12OrthographicCameraTest, ProjectionMatrix_Valid)
{
  // Arrange
  camera_.SetExtents(-2, 2, -2, 2, 1.0F, 100.0F);

  // Act
  glm::mat4 proj = Camera().ProjectionMatrix();

  // Assert
  EXPECT_FLOAT_EQ(proj[1][1], 0.5F)
    << "Orthographic Y scale should be 2/(top-bottom)";
}

//! Fixed keeps the authored extents whatever the target aspect.
NOLINT_TEST_F(D3d12OrthographicCameraTest, FixedFramingIgnoresTargetAspect)
{
  // Arrange
  camera_.SetExtents(-2, 2, -1, 1, 1.0F, 100.0F);
  camera_.SetAspectMode(oxygen::CameraAspectMode::kFixed);
  const oxygen::ViewPort wide {
    .top_left_x = 0.F,
    .top_left_y = 0.F,
    .width = 1920.F,
    .height = 1080.F,
    .min_depth = 0.F,
    .max_depth = 1.F,
  };

  // Act
  const glm::mat4 proj = Camera().ProjectionMatrix(wide);

  // Assert
  EXPECT_FLOAT_EQ(proj[0][0], 0.5F);
  EXPECT_FLOAT_EQ(proj[1][1], 1.0F);
}

//! Auto keeps the vertical extents and centre, deriving width per target.
NOLINT_TEST_F(D3d12OrthographicCameraTest, AutoFramingDerivesWidthFromTarget)
{
  // Arrange
  camera_.SetExtents(0, 4, -1, 1, 1.0F, 100.0F);
  camera_.SetAspectMode(oxygen::CameraAspectMode::kAuto);
  const auto showing = [](const float left, const float right) -> glm::mat4 {
    return OrthographicCamera {
      OrthographicCameraSettings {
        .left = left,
        .right = right,
        .near_plane = 1.0F,
        .far_plane = 100.0F,
      }
    }.ProjectionMatrix();
  };
  const oxygen::ViewPort square {
    .top_left_x = 0.F,
    .top_left_y = 0.F,
    .width = 100.F,
    .height = 100.F,
    .min_depth = 0.F,
    .max_depth = 1.F,
  };
  const oxygen::ViewPort wide {
    .top_left_x = 0.F,
    .top_left_y = 0.F,
    .width = 200.F,
    .height = 100.F,
    .min_depth = 0.F,
    .max_depth = 1.F,
  };

  // Act
  const glm::mat4 square_proj = Camera().ProjectionMatrix(square);
  const glm::mat4 wide_proj = Camera().ProjectionMatrix(wide);

  // Assert
  EXPECT_EQ(square_proj, showing(1.0F, 3.0F));
  EXPECT_EQ(wide_proj, showing(0.0F, 4.0F));
  EXPECT_EQ(
    Camera().GetExtents(), (std::array<float, 6> { 0, 4, -1, 1, 1.0F, 100.0F }))
    << "Resolving a target must not rewrite the authored extents";
}

//! Auto without a usable target keeps the authored extents.
NOLINT_TEST_F(D3d12OrthographicCameraTest, AutoFramingWithoutTargetKeepsExtents)
{
  // Arrange
  camera_.SetExtents(-2, 2, -1, 1, 1.0F, 100.0F);
  camera_.SetAspectMode(oxygen::CameraAspectMode::kAuto);

  // Act
  const glm::mat4 proj = Camera().ProjectionMatrix(oxygen::ViewPort {});

  // Assert
  EXPECT_FLOAT_EQ(proj[0][0], 0.5F);
}

//! ActiveViewport returns correct value
/*! Scenario: Check default and set viewport values. */
NOLINT_TEST_F(D3d12OrthographicCameraTest, ActiveViewport_ReturnsSetOrDefault)
{
  // Arrange/Act/Assert
  {
    const auto avp = Camera().ActiveViewport();
    EXPECT_FLOAT_EQ(avp.top_left_x, 0.F);
    EXPECT_FLOAT_EQ(avp.top_left_y, 0.F);
    EXPECT_FLOAT_EQ(avp.width, 0.F);
    EXPECT_FLOAT_EQ(avp.height, 0.F);
    EXPECT_FLOAT_EQ(avp.min_depth, 0.F);
    EXPECT_FLOAT_EQ(avp.max_depth, 1.F);
  }

  // Act
  camera_.SetViewport(oxygen::ViewPort {
    .top_left_x = 1.F,
    .top_left_y = 2.F,
    .width = 3.F,
    .height = 4.F,
    .min_depth = 0.F,
    .max_depth = 1.F,
  });
  // Assert
  const auto avp_set = Camera().ActiveViewport();
  EXPECT_FLOAT_EQ(avp_set.top_left_x, 1.F);
  EXPECT_FLOAT_EQ(avp_set.top_left_y, 2.F);
  EXPECT_FLOAT_EQ(avp_set.width, 3.F);
  EXPECT_FLOAT_EQ(avp_set.height, 4.F);
  EXPECT_FLOAT_EQ(avp_set.min_depth, 0.F);
  EXPECT_FLOAT_EQ(avp_set.max_depth, 1.F);
}

//! ClippingRectangle returns correct near-plane extents
/*!
 Scenario: Set extents and verify the clipping rectangle at the near plane.
*/
NOLINT_TEST_F(D3d12OrthographicCameraTest, ClippingRectangle_NearPlaneExtents)
{
  // Arrange
  camera_.SetExtents(-1, 1, -1, 1, 1.0F, 100.0F);

  // Act
  glm::vec4 rect = Camera().ClippingRectangle();

  // Assert
  EXPECT_FLOAT_EQ(rect.x, -1.0F);
  EXPECT_FLOAT_EQ(rect.y, -1.0F);
  EXPECT_FLOAT_EQ(rect.z, 1.0F);
  EXPECT_FLOAT_EQ(rect.w, 1.0F);
}

//! Projection matrix calculation for Vulkan convention
/*!
 Scenario: Set extents and verify the Y-flip in the projection matrix for
 Vulkan.
*/
NOLINT_TEST_F(VulkanOrthographicCameraTest, ProjectionMatrix_Convention_Vulkan)
{
  // Arrange
  camera_.SetExtents(-2, 2, -2, 2, 1.0F, 100.0F);

  // Act
  glm::mat4 proj_vk = Camera().ProjectionMatrix();

  // Assert: engine canonical projection => no Y-flip
  EXPECT_FLOAT_EQ(proj_vk[1][1], 0.5F)
    << "Engine canonical Y scale should be positive";
}

//! Projection matrix calculation for D3D12 convention
/*! Scenario: Set extents and verify the projection matrix for D3D12. */
NOLINT_TEST_F(D3d12OrthographicCameraTest, ProjectionMatrix_Convention_D3D12)
{
  // Arrange
  camera_.SetExtents(-2, 2, -2, 2, 1.0F, 100.0F);

  // Act
  glm::mat4 proj_d3d12 = Camera().ProjectionMatrix();

  // Assert
  EXPECT_FLOAT_EQ(proj_d3d12[1][1], 0.5F)
    << "Engine canonical Y scale should be positive";
}

} // namespace
