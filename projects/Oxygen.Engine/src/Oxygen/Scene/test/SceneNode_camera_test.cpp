//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <limits>
#include <optional>

#include "./SceneNode_test.h"
#include "./SceneTest.h"
#include <glm/vec2.hpp>

#include <Oxygen/Composition/TypeQueries.h>
#include <Oxygen/Core/Types/CameraAspectMode.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Camera/CameraExposure.h>
#include <Oxygen/Scene/Camera/Orthographic.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::scene::OrthographicCamera;
using oxygen::scene::PerspectiveCamera;

using oxygen::scene::SceneNode;
using oxygen::scene::testing::ExpectSets;
using oxygen::scene::testing::Present;
using oxygen::scene::testing::SceneNodeTestBase;

namespace {

//------------------------------------------------------------------------------
// Camera Component Tests
//------------------------------------------------------------------------------

class SceneNodeCameraTest : public SceneNodeTestBase { };

//! Test that attaching a PerspectiveCamera works as expected.
NOLINT_TEST_F(SceneNodeCameraTest, AttachCamera_AttachesPerspectiveCamera)
{
  // Arrange
  auto node = scene_->CreateNode("CameraNode");
  EXPECT_FALSE(node.HasCamera());

  // Act: Attach camera
  const bool attached = node.GetCamera<PerspectiveCamera>().Attach();

  // Assert
  EXPECT_TRUE(attached);
  EXPECT_TRUE(node.HasCamera());
  const auto camera_ref = node.GetCameraAs<PerspectiveCamera>();
  ASSERT_HAS_VALUE(camera_ref);
  EXPECT_TRUE(oxygen::Is<oxygen::scene::PerspectiveCamera>(camera_ref->get()));
}

//! Test that attaching an OrthographicCamera works as expected.
NOLINT_TEST_F(SceneNodeCameraTest, AttachCamera_AttachesOrthographicCamera)
{
  // Arrange
  auto node = scene_->CreateNode("CameraNode");
  EXPECT_FALSE(node.HasCamera());

  // Act: Attach camera
  const bool attached = node.GetCamera<OrthographicCamera>().Attach();

  // Assert
  EXPECT_TRUE(attached);
  EXPECT_TRUE(node.HasCamera());
  const auto camera_ref = node.GetCameraAs<OrthographicCamera>();
  ASSERT_HAS_VALUE(camera_ref);
  EXPECT_TRUE(oxygen::Is<oxygen::scene::OrthographicCamera>(camera_ref->get()));
}

/*! Test that attaching a camera fails if one already exists.
    Scenario: Attach a second camera to a node that already has one. */
NOLINT_TEST_F(SceneNodeCameraTest, AttachCamera_FailsIfCameraAlreadyExists)
{
  // Arrange
  auto node = scene_->CreateNode("CameraNode");

  EXPECT_TRUE(node.GetCamera<PerspectiveCamera>().Attach());
  EXPECT_TRUE(node.HasCamera());

  // Act: Try to attach another camera
  const bool attached = node.GetCamera<PerspectiveCamera>().Attach();

  // Assert
  EXPECT_FALSE(attached);
}

//! A node has one camera at most, whatever its type.
NOLINT_TEST_F(SceneNodeCameraTest, AttachCamera_FailsIfOtherCameraTypeExists)
{
  // Arrange
  auto node = scene_->CreateNode("CameraNode");
  ASSERT_TRUE(node.GetCamera<PerspectiveCamera>().Attach());

  // Act
  const bool attached = node.GetCamera<OrthographicCamera>().Attach();

  // Assert
  EXPECT_FALSE(attached);
  EXPECT_TRUE(node.GetCameraAs<PerspectiveCamera>().has_value());
  EXPECT_FALSE(node.GetCameraAs<OrthographicCamera>().has_value());
}

//! Test that DetachCamera removes the camera component from the node.
NOLINT_TEST_F(SceneNodeCameraTest, DetachCamera_RemovesCameraComponent)
{
  // Arrange
  auto node = scene_->CreateNode("CameraNode");
  EXPECT_TRUE(node.GetCamera<PerspectiveCamera>().Attach());
  EXPECT_TRUE(node.HasCamera());

  // Act: Detach camera
  const bool detached = node.DetachCamera();

  // Assert
  EXPECT_TRUE(detached);
  EXPECT_FALSE(node.HasCamera());
  EXPECT_FALSE(node.GetCameraAs<PerspectiveCamera>().has_value());
}

//! Test that DetachCamera returns false if no camera is attached.
NOLINT_TEST_F(SceneNodeCameraTest, DetachCamera_NoCamera_ReturnsFalse)
{
  // Arrange
  auto node = scene_->CreateNode("CameraNode");
  EXPECT_FALSE(node.HasCamera());

  // Act: Detach camera when none is attached
  const bool detached = node.DetachCamera();

  // Assert
  EXPECT_FALSE(detached);
}

/*! Test that ReplaceCamera replaces an existing camera.
    Scenario: Replace a camera and verify the new one is present. */
NOLINT_TEST_F(SceneNodeCameraTest, ReplaceCamera_ReplacesExistingCamera)
{
  // Arrange
  auto node = scene_->CreateNode("CameraNode");

  EXPECT_TRUE(node.GetCamera<PerspectiveCamera>().Attach());
  EXPECT_TRUE(node.HasCamera());

  // Act: Replace with a new camera
  const bool replaced = node.GetCamera<PerspectiveCamera>().Replace({});

  // Assert
  EXPECT_TRUE(replaced);
  EXPECT_TRUE(node.HasCamera());
  const auto camera_ref = node.GetCameraAs<PerspectiveCamera>();
  ASSERT_HAS_VALUE(camera_ref);
  EXPECT_TRUE(oxygen::Is<oxygen::scene::PerspectiveCamera>(camera_ref->get()));
}

//! Test that ReplaceCamera acts like Attach if no camera is present.
NOLINT_TEST_F(SceneNodeCameraTest, ReplaceCamera_NoCamera_ActsLikeAttach)
{
  // Arrange
  auto node = scene_->CreateNode("CameraNode");
  EXPECT_FALSE(node.HasCamera());

  // Act: Replace camera when none is attached
  const bool replaced = node.GetCamera<PerspectiveCamera>().Replace({});

  // Assert
  EXPECT_TRUE(replaced);
  EXPECT_TRUE(node.HasCamera());
}

//! Test that ReplaceCamera exchanges one type of camera for the other.
NOLINT_TEST_F(SceneNodeCameraTest, ReplaceCamera_ChangesCameraType)
{
  // Arrange
  auto node = scene_->CreateNode("CameraNode");
  ASSERT_TRUE(node.GetCamera<PerspectiveCamera>().Attach());

  // Act & Assert: there
  EXPECT_TRUE(node.GetCamera<OrthographicCamera>().Replace({}));
  EXPECT_TRUE(node.GetCameraAs<OrthographicCamera>().has_value());
  EXPECT_FALSE(node.GetCameraAs<PerspectiveCamera>().has_value());

  // Act & Assert: and back
  EXPECT_TRUE(node.GetCamera<PerspectiveCamera>().Replace({}));
  EXPECT_TRUE(node.GetCameraAs<PerspectiveCamera>().has_value());
  EXPECT_FALSE(node.GetCameraAs<OrthographicCamera>().has_value());
}

//! Test that GetCameraAs returns nullopt if no camera is attached.
NOLINT_TEST_F(SceneNodeCameraTest, GetCamera_ReturnsNulloptIfNoCamera)
{
  // Arrange
  auto node = scene_->CreateNode("CameraNode");
  EXPECT_FALSE(node.HasCamera());

  // Act & Assert
  EXPECT_FALSE(node.GetCameraAs<PerspectiveCamera>().has_value());
}

//! Test that HasCamera returns true if a camera is attached.
NOLINT_TEST_F(SceneNodeCameraTest, HasCamera_ReturnsTrueIfCameraAttached)
{
  // Arrange
  auto node = scene_->CreateNode("CameraNode");
  EXPECT_FALSE(node.HasCamera());

  // Act
  node.GetCamera<PerspectiveCamera>().Attach();

  // Assert
  EXPECT_TRUE(node.HasCamera());
}

//! Test that GetCameraAs returns correct type for PerspectiveCamera.
NOLINT_TEST_F(SceneNodeCameraTest, GetCameraAs_ReturnsCorrectType_Perspective)
{
  // Arrange
  auto node = scene_->CreateNode("CameraNode");
  ASSERT_TRUE(node.GetCamera<PerspectiveCamera>().Attach());

  // Act: Get camera as PerspectiveCamera
  const auto cam_ref = node.GetCameraAs<PerspectiveCamera>();

  // Assert
  ASSERT_HAS_VALUE(cam_ref);
  EXPECT_TRUE(oxygen::Is<PerspectiveCamera>(cam_ref->get()));
}

//! Test that GetCameraAs returns correct type for OrthographicCamera.
NOLINT_TEST_F(SceneNodeCameraTest, GetCameraAs_ReturnsCorrectType_Orthographic)
{
  // Arrange
  auto node = scene_->CreateNode("CameraNode");
  ASSERT_TRUE(node.GetCamera<OrthographicCamera>().Attach());

  // Act: Get camera as OrthographicCamera
  const auto cam_ref = node.GetCameraAs<OrthographicCamera>();

  // Assert
  ASSERT_HAS_VALUE(cam_ref);
  EXPECT_TRUE(oxygen::Is<OrthographicCamera>(cam_ref->get()));
}

//! Test that GetCameraAs returns nullopt if no camera is attached.
NOLINT_TEST_F(SceneNodeCameraTest, GetCameraAs_ReturnsNulloptIfNoCamera)
{
  // Arrange
  auto node = scene_->CreateNode("CameraNode");
  // Act
  const auto cam_ref = node.GetCameraAs<PerspectiveCamera>();
  // Assert
  EXPECT_FALSE(cam_ref.has_value());
}

//! Test that GetCameraAs returns nullopt on type mismatch.
NOLINT_TEST_F(SceneNodeCameraTest, GetCameraAs_ReturnsNullOptOnTypeMismatch)
{
  // Arrange
  auto node = scene_->CreateNode("CameraNode");
  ASSERT_TRUE(node.GetCamera<PerspectiveCamera>().Attach());

  // Act
  const auto cam_ref = node.GetCameraAs<OrthographicCamera>();
  // Assert
  EXPECT_FALSE(cam_ref.has_value());
}

constexpr auto kNoNumber = std::numeric_limits<float>::quiet_NaN();

template <typename T> auto SettingsOf(const SceneNode& node)
{
  return [&node] { return Present(node.GetCameraAs<T>()).get().GetSettings(); };
}

//! What both kinds of camera have.
template <typename T> auto ExpectSetsWhatAllHave(SceneNode& node) -> void
{
  using oxygen::CameraAspectMode;
  using oxygen::ViewPort;
  using oxygen::scene::CameraExposure;
  auto camera = node.GetCamera<T>();
  ExpectSets(
    SettingsOf<T>(node),
    [&](const glm::vec2& planes) -> bool {
      return camera.SetClipPlanes(planes.x, planes.y);
    },
    glm::vec2 { 0.5F, 50.0F }, std::optional { glm::vec2 { 5.0F, 1.0F } });
  ExpectSets(
    SettingsOf<T>(node),
    [&](const CameraAspectMode mode) -> bool {
      return camera.SetAspectMode(mode);
    },
    CameraAspectMode::kFixed);
  ExpectSets(
    SettingsOf<T>(node),
    [&](const CameraExposure& exposure) -> bool {
      return camera.SetExposure(exposure);
    },
    CameraExposure { .iso = 400.0F },
    std::optional { CameraExposure { .iso = 0.0F } });
  ExpectSets(
    SettingsOf<T>(node),
    [&](const ViewPort& viewport) -> bool {
      return camera.SetViewport(viewport);
    },
    ViewPort { .width = 64.0F, .height = 32.0F });
}

NOLINT_TEST_F(SceneNodeCameraTest, PerspectiveCameraIsSetThroughItsNode)
{
  auto node = scene_->CreateNode("CameraNode");
  auto camera = node.GetCamera<PerspectiveCamera>();
  EXPECT_FALSE(camera.SetFieldOfView(0.5F)); // There is none yet.
  ASSERT_TRUE(camera.Attach());

  ExpectSetsWhatAllHave<PerspectiveCamera>(node);
  ExpectSets(
    SettingsOf<PerspectiveCamera>(node),
    [&](const float value) -> bool { return camera.SetFieldOfView(value); },
    0.5F, std::optional { 0.0F });
  ExpectSets(
    SettingsOf<PerspectiveCamera>(node),
    [&](const float value) -> bool { return camera.SetAspectRatio(value); },
    2.0F, std::optional { kNoNumber });
}

NOLINT_TEST_F(SceneNodeCameraTest, OrthographicCameraIsSetThroughItsNode)
{
  auto node = scene_->CreateNode("CameraNode");
  auto camera = node.GetCamera<OrthographicCamera>();
  ASSERT_TRUE(camera.Attach());

  ExpectSetsWhatAllHave<OrthographicCamera>(node);
  ExpectSets(
    SettingsOf<OrthographicCamera>(node),
    [&](const float half) -> bool {
      return camera.SetExtents(-half, half, -half, half, 0.1F, 10.0F);
    },
    2.0F, std::optional { -1.0F });
}

} // namespace
