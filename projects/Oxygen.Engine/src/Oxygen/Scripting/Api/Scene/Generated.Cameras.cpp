//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Cameras.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Api/Scene/Generated.Cameras.h>
#include <Oxygen/Scripting/Api/Scene/Handles.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsSetting<decltype(oxygen::scene::CameraExposure::aperture_f)>,
  "CameraExposure::aperture_f is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::CameraExposure::shutter_rate)>,
  "CameraExposure::shutter_rate is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::CameraExposure::iso)>,
  "CameraExposure::iso is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::ViewPort::top_left_x)>,
  "ViewPort::top_left_x is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::ViewPort::top_left_y)>,
  "ViewPort::top_left_y is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::ViewPort::width)>,
  "ViewPort::width is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::ViewPort::height)>,
  "ViewPort::height is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::PerspectiveCameraSettings::fov_y)>,
  "PerspectiveCameraSettings::fov_y is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::PerspectiveCameraSettings::aspect_ratio)>,
  "PerspectiveCameraSettings::aspect_ratio is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::PerspectiveCameraSettings::near_plane)>,
  "PerspectiveCameraSettings::near_plane is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::PerspectiveCameraSettings::far_plane)>,
  "PerspectiveCameraSettings::far_plane is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::PerspectiveCameraSettings::aspect_mode)>,
  "PerspectiveCameraSettings::aspect_mode is a CameraAspectMode, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::PerspectiveCameraSettings::exposure)>,
  "PerspectiveCameraSettings::exposure is a CameraExposure, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::PerspectiveCameraSettings::viewport)>,
  "PerspectiveCameraSettings::viewport is a std::optional<ViewPort>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::OrthographicCameraSettings::left)>,
  "OrthographicCameraSettings::left is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::OrthographicCameraSettings::right)>,
  "OrthographicCameraSettings::right is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::OrthographicCameraSettings::bottom)>,
  "OrthographicCameraSettings::bottom is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::OrthographicCameraSettings::top)>,
  "OrthographicCameraSettings::top is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::OrthographicCameraSettings::near_plane)>,
  "OrthographicCameraSettings::near_plane is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::OrthographicCameraSettings::far_plane)>,
  "OrthographicCameraSettings::far_plane is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::OrthographicCameraSettings::aspect_mode)>,
  "OrthographicCameraSettings::aspect_mode is a CameraAspectMode, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::OrthographicCameraSettings::exposure)>,
  "OrthographicCameraSettings::exposure is a CameraExposure, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::OrthographicCameraSettings::viewport)>,
  "OrthographicCameraSettings::viewport is a std::optional<ViewPort>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetCamera, 0>,
  "'self' of GetCamera is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetCamera>,
  "GetCamera returns a std::optional<Camera>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeAttachPerspectiveCamera, 0>,
  "'self' of AttachPerspectiveCamera is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeAttachPerspectiveCamera, 1>,
  "'settings' of AttachPerspectiveCamera is a std::optional<PerspectiveCameraSettings>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeAttachPerspectiveCamera>,
  "AttachPerspectiveCamera returns a Result<Camera, Failure>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeAttachOrthographicCamera, 0>,
  "'self' of AttachOrthographicCamera is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeAttachOrthographicCamera, 1>,
  "'settings' of AttachOrthographicCamera is a std::optional<OrthographicCameraSettings>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeAttachOrthographicCamera>,
  "AttachOrthographicCamera returns a Result<Camera, Failure>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeDetachCamera, 0>,
  "'self' of DetachCamera is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeDetachCamera>,
  "DetachCamera returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneCameraGetKind, 0>,
  "'self' of GetKind is a Camera, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneCameraGetKind>,
  "GetKind returns a WhileThere<CameraKind>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneCameraGetSettings, 0>,
  "'self' of GetSettings is a Camera, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneCameraGetSettings>,
  "GetSettings returns a std::optional<CameraSettings>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneCameraSetSettings, 0>,
  "'self' of SetSettings is a Camera, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneCameraSetSettings, 1>,
  "'changes' of SetSettings is a Changes<CameraSettings>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneCameraSetSettings>,
  "SetSettings returns a Result<void, Failure>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneCameraScreenPointToRay, 0>,
  "'self' of ScreenPointToRay is a Camera, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneCameraScreenPointToRay, 1>,
  "'point' of ScreenPointToRay is a Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneCameraScreenPointToRay>,
  "ScreenPointToRay returns a std::optional<Ray>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneCameraWorldToScreen, 0>,
  "'self' of WorldToScreen is a Camera, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneCameraWorldToScreen, 1>,
  "'position' of WorldToScreen is a Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneCameraWorldToScreen>,
  "WorldToScreen returns a std::optional<Vec3>, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeSceneCameras()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::SceneCameras>();
}

} // namespace oxygen::scripting::bindings
