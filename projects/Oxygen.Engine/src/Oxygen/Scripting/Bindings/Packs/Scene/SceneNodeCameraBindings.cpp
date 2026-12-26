//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include <lua.h>

#include <Oxygen/Core/Types/CameraAspectMode.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Camera/CameraExposure.h>
#include <Oxygen/Scene/Camera/Orthographic.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scripting/Bindings/BindingTable.h>
#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>
#include <Oxygen/Scripting/Bindings/Packs/Scene/SceneNodeBindings.h>
#include <Oxygen/Scripting/Bindings/Packs/Scene/SceneNodeComponentBindings.h>

namespace oxygen::scripting::bindings {

namespace {
  auto ReadAspectMode(lua_State* state, const int table_index,
    const CameraAspectMode current) -> std::optional<CameraAspectMode>
  {
    lua_getfield(state, table_index, "aspect_mode");
    const auto type = lua_type(state, -1);
    auto result = std::optional<CameraAspectMode> {};
    if (type == LUA_TNIL) {
      result = current;
    } else if (type == LUA_TSTRING) {
      const auto name = std::string_view(lua_tostring(state, -1));
      if (name == "auto") {
        result = CameraAspectMode::kAuto;
      } else if (name == "fixed") {
        result = CameraAspectMode::kFixed;
      }
    }
    lua_pop(state, 1);
    return result;
  }

  auto TryGetNumberField(lua_State* state, const int table_index,
    const char* key, float& out) -> bool
  {
    lua_getfield(state, table_index, key);
    const bool ok = lua_isnumber(state, -1) != 0;
    if (ok) {
      out = static_cast<float>(lua_tonumber(state, -1));
    }
    lua_pop(state, 1);
    return ok;
  }

  auto PushViewport(lua_State* state, const ViewPort& vp) -> int
  {
    lua_createtable(state, 0, 6);
    lua_pushnumber(state, vp.top_left_x);
    lua_setfield(state, -2, "x");
    lua_pushnumber(state, vp.top_left_y);
    lua_setfield(state, -2, "y");
    lua_pushnumber(state, vp.width);
    lua_setfield(state, -2, "width");
    lua_pushnumber(state, vp.height);
    lua_setfield(state, -2, "height");
    lua_pushnumber(state, vp.min_depth);
    lua_setfield(state, -2, "min_depth");
    lua_pushnumber(state, vp.max_depth);
    lua_setfield(state, -2, "max_depth");
    return 1;
  }

  auto TryReadViewport(lua_State* state, const int table_index, ViewPort& out)
    -> bool
  {
    float v = 0.0F;
    if (!TryGetNumberField(state, table_index, "x", v)) {
      return false;
    }
    out.top_left_x = v;
    if (!TryGetNumberField(state, table_index, "y", v)) {
      return false;
    }
    out.top_left_y = v;
    if (!TryGetNumberField(state, table_index, "width", v)) {
      return false;
    }
    out.width = v;
    if (!TryGetNumberField(state, table_index, "height", v)) {
      return false;
    }
    out.height = v;
    out.min_depth = 0.0F;
    out.max_depth = 1.0F;
    (void)TryGetNumberField(state, table_index, "min_depth", out.min_depth);
    (void)TryGetNumberField(state, table_index, "max_depth", out.max_depth);
    return out.IsValid();
  }

  auto PushExposure(lua_State* state, const scene::CameraExposure& e) -> int
  {
    lua_createtable(state, 0, 4);
    lua_pushnumber(state, e.aperture_f);
    lua_setfield(state, -2, "aperture_f");
    lua_pushnumber(state, e.shutter_rate);
    lua_setfield(state, -2, "shutter_rate");
    lua_pushnumber(state, e.iso);
    lua_setfield(state, -2, "iso");
    lua_pushnumber(state, e.GetEv());
    lua_setfield(state, -2, "ev");
    return 1;
  }

  auto TryReadExposure(
    lua_State* state, const int table_index, scene::CameraExposure& out) -> bool
  {
    if (lua_type(state, table_index) != LUA_TTABLE) {
      return false;
    }
    bool any = false;
    for (const auto& [name, member] : std::array {
           std::pair { "aperture_f", &scene::CameraExposure::aperture_f },
           std::pair { "shutter_rate", &scene::CameraExposure::shutter_rate },
           std::pair { "iso", &scene::CameraExposure::iso },
         }) {
      lua_getfield(state, table_index, name);
      const auto type = lua_type(state, -1);
      if (type == LUA_TNIL) {
        lua_pop(state, 1);
        continue;
      }
      const auto number = type == LUA_TNUMBER ? lua_tonumber(state, -1) : 0.0;
      lua_pop(state, 1);
      if (!std::isfinite(number) || number <= 0.0
        || number > std::numeric_limits<float>::max()) {
        return false;
      }
      out.*member = static_cast<float>(number);
      any = true;
    }
    return any && std::isfinite(out.GetEv());
  }

  //! Reads what the table has into \p camera. False when it is no good.
  auto TryReadPerspective(lua_State* state, const int table_index,
    scene::PerspectiveCameraSettings& camera) -> bool
  {
    const auto mode = ReadAspectMode(state, table_index, camera.aspect_mode);
    if (!mode) {
      return false;
    }
    camera.aspect_mode = *mode;
    (void)TryGetNumberField(state, table_index, "fov_y", camera.fov_y);
    (void)TryGetNumberField(state, table_index, "aspect", camera.aspect_ratio);
    (void)TryGetNumberField(
      state, table_index, "near_plane", camera.near_plane);
    (void)TryGetNumberField(state, table_index, "far_plane", camera.far_plane);
    return true;
  }

  //! Reads the box into \p camera. A plane that the table does not have gets
  //! its default. False, and nothing is read, when a side is missing.
  auto TryReadExtents(lua_State* state, const int table_index,
    scene::OrthographicCameraSettings& camera) -> bool
  {
    constexpr auto kDefaults = scene::OrthographicCameraSettings {};
    auto box = camera;
    box.near_plane = kDefaults.near_plane;
    box.far_plane = kDefaults.far_plane;
    const bool has_sides
      = TryGetNumberField(state, table_index, "left", box.left)
      && TryGetNumberField(state, table_index, "right", box.right)
      && TryGetNumberField(state, table_index, "bottom", box.bottom)
      && TryGetNumberField(state, table_index, "top", box.top);
    if (!has_sides) {
      return false;
    }
    (void)TryGetNumberField(state, table_index, "near_plane", box.near_plane);
    (void)TryGetNumberField(state, table_index, "far_plane", box.far_plane);
    camera = box;
    return true;
  }

  auto SceneNodeCamera(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushnil(state);
      return 1;
    }
    if (!node->HasCamera()) {
      lua_pushnil(state);
      return 1;
    }
    lua_pushvalue(state, 1);
    return 1;
  }

  auto SceneNodeAttachPerspectiveCamera(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    auto camera = scene::PerspectiveCameraSettings {};
    const bool valid = node != nullptr
      && (lua_istable(state, 2) == 0 || TryReadPerspective(state, 2, camera));
    const bool attached
      = valid && node->GetCamera<scene::PerspectiveCamera>().Attach(camera);
    lua_pushboolean(state, attached ? 1 : 0);
    return 1;
  }

  auto SceneNodeAttachOrthographicCamera(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    auto camera = scene::OrthographicCameraSettings {};
    if (lua_istable(state, 2) != 0) {
      (void)TryReadExtents(state, 2, camera);
    }
    const bool attached = node != nullptr
      && node->GetCamera<scene::OrthographicCamera>().Attach(camera);
    lua_pushboolean(state, attached ? 1 : 0);
    return 1;
  }

  auto SceneNodeDetachCamera(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushboolean(state, 0);
      return 1;
    }
    lua_pushboolean(state, node->DetachCamera() ? 1 : 0);
    return 1;
  }

  auto SceneNodeHasCamera(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushboolean(state, 0);
      return 1;
    }
    lua_pushboolean(state, node->HasCamera() ? 1 : 0);
    return 1;
  }

  auto SceneNodeCameraType(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushnil(state);
      return 1;
    }
    if (node->GetCameraAs<scene::PerspectiveCamera>().has_value()) {
      lua_pushliteral(state, "perspective");
      return 1;
    }
    if (node->GetCameraAs<scene::OrthographicCamera>().has_value()) {
      lua_pushliteral(state, "orthographic");
      return 1;
    }
    lua_pushnil(state);
    return 1;
  }

  auto SceneNodeCameraGetPerspective(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushnil(state);
      return 1;
    }
    const auto cam = node->GetCameraAs<scene::PerspectiveCamera>();
    if (!cam.has_value()) {
      lua_pushnil(state);
      return 1;
    }
    constexpr auto kPerspectiveFieldCount = 5;
    lua_createtable(state, 0, kPerspectiveFieldCount);
    lua_pushnumber(state, cam->get().GetFieldOfView());
    lua_setfield(state, -2, "fov_y");
    lua_pushnumber(state, cam->get().GetAspectRatio());
    lua_setfield(state, -2, "aspect");
    lua_pushstring(state,
      cam->get().GetAspectMode() == CameraAspectMode::kAuto ? "auto" : "fixed");
    lua_setfield(state, -2, "aspect_mode");
    lua_pushnumber(state, cam->get().GetNearPlane());
    lua_setfield(state, -2, "near_plane");
    lua_pushnumber(state, cam->get().GetFarPlane());
    lua_setfield(state, -2, "far_plane");
    return 1;
  }

  auto SceneNodeCameraSetPerspective(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    bool accepted = false;
    if (node != nullptr && lua_istable(state, 2) != 0) {
      if (const auto camera = node->GetCameraAs<scene::PerspectiveCamera>()) {
        auto settings = camera->get().GetSettings();
        accepted = TryReadPerspective(state, 2, settings)
          && node->GetCamera<scene::PerspectiveCamera>().Set(settings);
      }
    }
    lua_pushboolean(state, accepted ? 1 : 0);
    return 1;
  }

  auto SceneNodeCameraGetOrthographic(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushnil(state);
      return 1;
    }
    const auto cam = node->GetCameraAs<scene::OrthographicCamera>();
    if (!cam.has_value()) {
      lua_pushnil(state);
      return 1;
    }
    const auto e = cam->get().GetExtents();
    lua_createtable(state, 0, 6);
    lua_pushnumber(state, e.at(0));
    lua_setfield(state, -2, "left");
    lua_pushnumber(state, e.at(1));
    lua_setfield(state, -2, "right");
    lua_pushnumber(state, e.at(2));
    lua_setfield(state, -2, "bottom");
    lua_pushnumber(state, e.at(3));
    lua_setfield(state, -2, "top");
    lua_pushnumber(state, e.at(4));
    lua_setfield(state, -2, "near_plane");
    lua_pushnumber(state, e.at(5));
    lua_setfield(state, -2, "far_plane");
    return 1;
  }

  auto SceneNodeCameraSetOrthographic(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    bool accepted = false;
    if (node != nullptr && lua_istable(state, 2) != 0) {
      if (const auto camera = node->GetCameraAs<scene::OrthographicCamera>()) {
        auto settings = camera->get().GetSettings();
        accepted = TryReadExtents(state, 2, settings)
          && node->GetCamera<scene::OrthographicCamera>().Set(settings);
      }
    }
    lua_pushboolean(state, accepted ? 1 : 0);
    return 1;
  }

  auto SceneNodeCameraGetViewport(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    const bool pushed = node != nullptr
      && node->VisitCamera([state](auto /*camera*/, const auto& now) -> bool {
           const auto& viewport = now.GetViewport();
           return viewport && PushViewport(state, *viewport) == 1;
         });
    if (!pushed) {
      lua_pushnil(state);
    }
    return 1;
  }

  auto SceneNodeCameraSetViewport(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    auto viewport = std::optional<ViewPort> {};
    bool valid = node != nullptr;
    if (lua_isnil(state, 2) == 0) {
      valid = valid && lua_type(state, 2) == LUA_TTABLE
        && TryReadViewport(state, 2, viewport.emplace());
    }
    const bool accepted = valid
      && node->VisitCamera([&](auto camera, const auto& /*now*/) -> bool {
           return camera.SetViewport(viewport);
         });
    lua_pushboolean(state, accepted ? 1 : 0);
    return 1;
  }

  auto SceneNodeCameraGetExposure(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    const bool pushed = node != nullptr
      && node->VisitCamera([state](auto /*camera*/, const auto& now) -> bool {
           return PushExposure(state, now.Exposure()) == 1;
         });
    if (!pushed) {
      lua_pushnil(state);
    }
    return 1;
  }

  auto SceneNodeCameraSetExposure(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    const bool accepted = node != nullptr && lua_type(state, 2) == LUA_TTABLE
      && node->VisitCamera([state](auto camera, const auto& now) -> bool {
           auto exposure = now.Exposure();
           return TryReadExposure(state, 2, exposure)
             && camera.SetExposure(exposure);
         });
    lua_pushboolean(state, accepted ? 1 : 0);
    return 1;
  }

  template <auto Getter> auto CameraGetPerspectiveFloat(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushnil(state);
      return 1;
    }
    const auto cam = node->GetCameraAs<scene::PerspectiveCamera>();
    if (!cam.has_value()) {
      lua_pushnil(state);
      return 1;
    }
    lua_pushnumber(state, (cam->get().*Getter)());
    return 1;
  }

  template <auto Field> auto CameraSetPerspectiveFloat(lua_State* state) -> int
  {
    const auto node = TryCheckSceneNode(state, 1);
    if (node == nullptr) {
      lua_pushboolean(state, 0);
      return 1;
    }
    const auto cam = node->GetCameraAs<scene::PerspectiveCamera>();
    if (!cam.has_value()) {
      lua_pushboolean(state, 0);
      return 1;
    }
    if (lua_isnumber(state, 2) == 0) {
      lua_pushboolean(state, 0);
      return 1;
    }
    const auto v = static_cast<float>(lua_tonumber(state, 2));
    auto settings = cam->get().GetSettings();
    settings.*Field = v;
    const bool accepted
      = node->GetCamera<scene::PerspectiveCamera>().Set(settings);
    lua_pushboolean(state, accepted ? 1 : 0);
    return 1;
  }

  auto SceneNodeCameraGetExtents(lua_State* state) -> int
  {
    return SceneNodeCameraGetOrthographic(state);
  }

  auto SceneNodeCameraSetExtents(lua_State* state) -> int
  {
    return SceneNodeCameraSetOrthographic(state);
  }

  using spc = scene::PerspectiveCamera;

  constexpr auto kCameraMethods = std::to_array<BindingFunction>({
    {
      .name = "camera",
      .function = SceneNodeCamera,
      .signature = "() -> SceneNode?",
    },
    {
      .name = "attach_perspective_camera",
      .function = SceneNodeAttachPerspectiveCamera,
      .signature = "(options: PerspectiveCameraOptions?) -> boolean",
    },
    {
      .name = "attach_orthographic_camera",
      .function = SceneNodeAttachOrthographicCamera,
      .signature = "(options: OrthographicCameraOptions?) -> boolean",
    },
    {
      .name = "detach_camera",
      .function = SceneNodeDetachCamera,
      .signature = "() -> boolean",
    },
    {
      .name = "has_camera",
      .function = SceneNodeHasCamera,
      .signature = "() -> boolean",
    },
    {
      .name = "camera_type",
      .function = SceneNodeCameraType,
      .signature = "() -> CameraType?",
    },
    {
      .name = "camera_get_perspective",
      .function = SceneNodeCameraGetPerspective,
      .signature = "() -> PerspectiveCameraSettings?",
    },
    {
      .name = "camera_set_perspective",
      .function = SceneNodeCameraSetPerspective,
      .signature = "(settings: PerspectiveCameraOptions) -> boolean",
    },
    {
      .name = "camera_get_orthographic",
      .function = SceneNodeCameraGetOrthographic,
      .signature = "() -> OrthographicCameraSettings?",
    },
    {
      .name = "camera_set_orthographic",
      .function = SceneNodeCameraSetOrthographic,
      .signature = "(extents: OrthographicCameraOptions) -> boolean",
    },
    {
      .name = "camera_get_viewport",
      .function = SceneNodeCameraGetViewport,
      .signature = "() -> CameraViewport?",
    },
    {
      .name = "camera_set_viewport",
      .function = SceneNodeCameraSetViewport,
      .signature = "(viewport: CameraViewportInput?) -> boolean",
    },
    {
      .name = "camera_get_exposure",
      .function = SceneNodeCameraGetExposure,
      .signature = "() -> CameraExposure?",
    },
    {
      .name = "camera_set_exposure",
      .function = SceneNodeCameraSetExposure,
      .signature = "(exposure: CameraExposureInput) -> boolean",
    },
    {
      .name = "camera_get_fov_y_radians",
      .function = CameraGetPerspectiveFloat<&spc::GetFieldOfView>,
      .signature = "() -> number?",
    },
    {
      .name = "camera_set_fov_y_radians",
      .function
      = CameraSetPerspectiveFloat<&scene::PerspectiveCameraSettings::fov_y>,
      .signature = "(radians: number) -> boolean",
    },
    {
      .name = "camera_get_aspect_ratio",
      .function = CameraGetPerspectiveFloat<&spc::GetAspectRatio>,
      .signature = "() -> number?",
    },
    {
      .name = "camera_set_aspect_ratio",
      .function = CameraSetPerspectiveFloat<
        &scene::PerspectiveCameraSettings::aspect_ratio>,
      .signature = "(ratio: number) -> boolean",
    },
    {
      .name = "camera_get_near_plane",
      .function = CameraGetPerspectiveFloat<&spc::GetNearPlane>,
      .signature = "() -> number?",
    },
    {
      .name = "camera_set_near_plane",
      .function = CameraSetPerspectiveFloat<
        &scene::PerspectiveCameraSettings::near_plane>,
      .signature = "(distance: number) -> boolean",
    },
    {
      .name = "camera_get_far_plane",
      .function = CameraGetPerspectiveFloat<&spc::GetFarPlane>,
      .signature = "() -> number?",
    },
    {
      .name = "camera_set_far_plane",
      .function
      = CameraSetPerspectiveFloat<&scene::PerspectiveCameraSettings::far_plane>,
      .signature = "(distance: number) -> boolean",
    },
    {
      .name = "camera_get_extents",
      .function = SceneNodeCameraGetExtents,
      .signature = "() -> OrthographicCameraSettings?",
    },
    {
      .name = "camera_set_extents",
      .function = SceneNodeCameraSetExtents,
      .signature = "(extents: OrthographicCameraOptions) -> boolean",
    },
  });

  constexpr auto kCameraClasses = std::to_array<BindingClass>({
    {
      .name = "SceneNode",
      .metatable = kSceneNodeMetatable,
      .methods = kCameraMethods,
    },
  });

  constexpr auto kCameraTypes = std::to_array<BindingTypeAlias>({
    { .name = "CameraType", .definition = R"("perspective" | "orthographic")" },
    { .name = "CameraAspectMode", .definition = R"("auto" | "fixed")" },
    {
      .name = "PerspectiveCameraSettings",
      .definition = "{ fov_y: number, aspect: number, "
                    "aspect_mode: CameraAspectMode, near_plane: number, "
                    "far_plane: number }",
    },
    {
      .name = "PerspectiveCameraOptions",
      .definition = "{ fov_y: number?, aspect: number?, "
                    "aspect_mode: CameraAspectMode?, near_plane: number?, "
                    "far_plane: number? }",
    },
    {
      .name = "OrthographicCameraSettings",
      .definition = "{ left: number, right: number, bottom: number, "
                    "top: number, near_plane: number, far_plane: number }",
    },
    {
      .name = "OrthographicCameraOptions",
      .definition = "{ left: number?, right: number?, bottom: number?, "
                    "top: number?, near_plane: number?, far_plane: number? }",
    },
    {
      .name = "CameraViewport",
      .definition = "{ x: number, y: number, width: number, height: number, "
                    "min_depth: number, max_depth: number }",
    },
    {
      .name = "CameraViewportInput",
      .definition = "{ x: number, y: number, width: number, height: number, "
                    "min_depth: number?, max_depth: number? }",
    },
    {
      .name = "CameraExposure",
      .definition = "{ aperture_f: number, shutter_rate: number, iso: number, "
                    "ev: number }",
    },
    {
      .name = "CameraExposureInput",
      .definition = "{ aperture_f: number?, shutter_rate: number?, "
                    "iso: number? }",
    },
  });

  constexpr auto kCameraDescription
    = std::to_array<BindingNamespaceDescription>({
      { .path = "scene", .classes = kCameraClasses, .types = kCameraTypes },
    });
} // namespace

auto RegisterSceneNodeCameraMethods(lua_State* state, const int metatable_index)
  -> void
{
  RegisterFunctions(state, metatable_index, kCameraMethods);
}

auto DescribeSceneNodeCameraBindings()
  -> std::span<const BindingNamespaceDescription>
{
  return kCameraDescription;
}

} // namespace oxygen::scripting::bindings
