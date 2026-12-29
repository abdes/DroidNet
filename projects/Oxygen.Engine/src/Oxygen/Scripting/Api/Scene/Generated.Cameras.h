//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Cameras.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Scene/Cameras.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

template <> struct Words<oxygen::CameraAspectMode> {
  using Choice = oxygen::CameraAspectMode;
  static constexpr const char* kName = "CameraAspectMode";
  static constexpr auto kAll = std::array {
    Word { "auto", Choice::kAuto },
    Word { "fixed", Choice::kFixed },
  };
};

template <> struct Fields<oxygen::scene::CameraExposure> {
  using Settings = oxygen::scene::CameraExposure;
  static constexpr const char* kName = "CameraExposure";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::aperture_f> { "aperture_f",
      "Aperture as f-number (f/stop)." },
    Field<&Settings::shutter_rate> { "shutter_rate",
      "Shutter rate in 1/seconds (e.g. 125 for 1/125 s)." },
    Field<&Settings::iso> { "iso",
      "Sensor ISO sensitivity (e.g. 100, 400)." },
  };
};

template <> struct Fields<oxygen::ViewPort> {
  using Settings = oxygen::ViewPort;
  static constexpr const char* kName = "ViewPort";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::top_left_x> { "top_left_x",
      "How far its left edge is from that of the target, in pixels." },
    Field<&Settings::top_left_y> { "top_left_y",
      "How far its upper edge is from that of the target, in pixels." },
    Field<&Settings::width> { "width",
      "How wide it is, in pixels." },
    Field<&Settings::height> { "height",
      "How high it is, in pixels." },
  };
};

template <> struct Fields<oxygen::scene::PerspectiveCameraSettings> {
  using Settings = oxygen::scene::PerspectiveCameraSettings;
  static constexpr const char* kName = "PerspectiveCameraSettings";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::fov_y> { "fov_y",
      "Vertical field of view, in radians: how wide the camera sees. Typical values are between 45° and 90°." },
    Field<&Settings::aspect_ratio> { "aspect_ratio",
      "Width over height, for a fixed aspect. It is kept when the aspect follows the target, and no target changes it." },
    Field<&Settings::near_plane> { "near_plane",
      "What is closer than this is not drawn, in metres." },
    Field<&Settings::far_plane> { "far_plane",
      "What is farther than this is not drawn, in metres." },
    Field<&Settings::aspect_mode> { "aspect_mode",
      "How the picture follows the shape of what it is drawn to." },
    Field<&Settings::exposure> { "exposure",
      "How bright the picture becomes, as with a real camera." },
    Field<&Settings::viewport> { "viewport",
      "The part of the target that it fills; empty for the whole." },
  };
};

template <> struct Fields<oxygen::scene::OrthographicCameraSettings> {
  using Settings = oxygen::scene::OrthographicCameraSettings;
  static constexpr const char* kName = "OrthographicCameraSettings";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::left> { "left",
      "Where the box begins on the left of the camera, in metres. What is on the left has a negative place." },
    Field<&Settings::right> { "right",
      "Where the box ends on the right of the camera, in metres." },
    Field<&Settings::bottom> { "bottom",
      "Where the box begins below the camera, in metres. What is below has a negative place." },
    Field<&Settings::top> { "top",
      "Where the box ends above the camera, in metres." },
    Field<&Settings::near_plane> { "near_plane",
      "What is closer than this is not drawn, in metres." },
    Field<&Settings::far_plane> { "far_plane",
      "What is farther than this is not drawn, in metres." },
    Field<&Settings::aspect_mode> { "aspect_mode",
      "Fixed keeps left and right. Auto keeps the height and the middle, and derives the width from the shape of the target." },
    Field<&Settings::exposure> { "exposure",
      "How bright the picture becomes, as with a real camera." },
    Field<&Settings::viewport> { "viewport",
      "The part of the target that it fills; empty for the whole." },
  };
};

template <> struct Words<oxygen::scripting::api::scene::CameraKind> {
  using Choice = oxygen::scripting::api::scene::CameraKind;
  static constexpr const char* kName = "CameraKind";
  static constexpr auto kAll = std::array {
    Word { "perspective", Choice::kPerspective },
    Word { "orthographic", Choice::kOrthographic },
  };
};

inline constexpr auto kSceneSceneNodeGetCamera
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetCamera)> {
      .name = "camera",
      .full_name = "SceneNode.camera",
      .parameters = { "self" },
      .comment = "The camera of the node, or nil when it has none.",
    };

inline constexpr auto kSceneSceneNodeAttachPerspectiveCamera
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::AttachPerspectiveCamera)> {
      .name = "attach_perspective_camera",
      .full_name = "SceneNode:attach_perspective_camera",
      .parameters = { "self", "settings" },
      .comment = "Gives the node a camera that sees like an eye: what is far away is small. What `settings` does not name has its usual value. Refused when the node has a camera already.",
    };

inline constexpr auto kSceneSceneNodeAttachOrthographicCamera
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::AttachOrthographicCamera)> {
      .name = "attach_orthographic_camera",
      .full_name = "SceneNode:attach_orthographic_camera",
      .parameters = { "self", "settings" },
      .comment = "Gives the node a camera to which all things keep their size, however far they are. What `settings` does not name has its usual value. Refused when the node has a camera already.",
    };

inline constexpr auto kSceneSceneNodeDetachCamera
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::DetachCamera)> {
      .name = "detach_camera",
      .full_name = "SceneNode:detach_camera",
      .parameters = { "self" },
      .comment = "Takes the camera away from the node. False when it has none.",
    };

inline constexpr auto kSceneCameraGetKind
  = FunctionNames<For<const oxygen::scripting::api::scene::Camera &>(&oxygen::scripting::api::scene::GetKind)> {
      .name = "kind",
      .full_name = "Camera.kind",
      .parameters = { "self" },
      .comment = "What kind of camera it is. It decides which settings the camera has.",
    };

inline constexpr auto kSceneCameraGetSettings
  = FunctionNames<For<const oxygen::scripting::api::scene::Camera &>(&oxygen::scripting::api::scene::GetSettings)> {
      .name = "settings",
      .full_name = "Camera.settings",
      .parameters = { "self" },
      .comment = "The settings of the camera.",
    };

inline constexpr auto kSceneCameraSetSettings
  = FunctionNames<For<oxygen::scripting::api::scene::Camera &>(&oxygen::scripting::api::scene::SetSettings)> {
      .name = "set",
      .full_name = "Camera:set",
      .parameters = { "self", "changes" },
      .comment = "Changes several settings together, and leaves the others as they are. Both planes are changed this way: the far one is always beyond the near one.",
    };

inline constexpr auto kSceneCameraScreenPointToRay
  = FunctionNames<For<const oxygen::scripting::api::scene::Camera &>(&oxygen::scripting::api::scene::ScreenPointToRay)> {
      .name = "screen_point_to_ray",
      .full_name = "Camera:screen_point_to_ray",
      .parameters = { "self", "point" },
      .comment = "The ray from the camera through a point of the picture, such as `oxygen.input.mouse.position`: pixels from the top left, and `z` does not count. The camera is where the last picture was taken from. Nil when there is no picture.",
    };

inline constexpr auto kSceneCameraWorldToScreen
  = FunctionNames<For<const oxygen::scripting::api::scene::Camera &>(&oxygen::scripting::api::scene::WorldToScreen)> {
      .name = "world_to_screen",
      .full_name = "Camera:world_to_screen",
      .parameters = { "self", "position" },
      .comment = "Where a position of the world is in the picture: `x` and `y` in pixels from the top left, and in `z` how far ahead of the camera it is. It can be beside the picture. Nil when it is behind the camera, and when there is no picture.",
    };

//! What `Cameras.h` declares.
struct SceneCameras {
  static constexpr const char* kPath = "scene";
  static constexpr auto kMembers = std::tuple {
    Property<kSceneSceneNodeGetCamera> {},
    Function<kSceneSceneNodeAttachPerspectiveCamera> {},
    Function<kSceneSceneNodeAttachOrthographicCamera> {},
    Function<kSceneSceneNodeDetachCamera> {},
    Property<kSceneCameraGetKind> {},
    SettingProperties<kSceneCameraGetSettings, kSceneCameraSetSettings> {},
    Function<kSceneCameraScreenPointToRay> {},
    Function<kSceneCameraWorldToScreen> {},
  };
};

} // namespace oxygen::scripting::api
