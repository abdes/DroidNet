//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <bit>
#include <string>

#include <fmt/format.h>
#include <lua.h>

#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Core/Handles.h> // IWYU pragma: keep
#include <Oxygen/Scripting/Api/Scene/Cameras.h>
#include <Oxygen/Scripting/Api/Scene/Lights.h>
#include <Oxygen/Scripting/Api/Scene/Queries.h>
#include <Oxygen/Scripting/Api/Scene/SameNode.h>
#include <Oxygen/Scripting/Api/Scene/Scene.h>
#include <Oxygen/Scripting/Api/Scene/SceneEnvironmentBindings.h>
#include <Oxygen/Scripting/Api/Scene/SceneNodeBindings.h>
#include <Oxygen/Scripting/Bindings/Bridge/Handle.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>

namespace oxygen::scripting::bindings::bridge {

//! What only this node has: its place in the scene, and the scene.
inline auto PushIdentityOf(lua_State* state, const scene::SceneNode& node)
  -> void
{
  // Luau keeps the number in the place of an address, and never follows it.
  lua_pushlightuserdata(state, std::bit_cast<void*>(node.GetHandle().Handle()));
}

template <>
struct Handle<scene::SceneNode> : OwnedHandle<scene::SceneNode, kTagSceneNode> {
  static constexpr const char* kName = "SceneNode";
  static constexpr const char* kMetatable = kSceneNodeMetatable;

  //! A node that is gone has no handle, so nothing is equal to it.
  static auto AreSame(
    const scene::SceneNode& left, const scene::SceneNode& right) -> bool
  {
    return api::scene::AreSameNode(left, right);
  }

  static auto PushIdentity(lua_State* state, const scene::SceneNode& node)
    -> void
  {
    PushIdentityOf(state, node);
  }
  //! A new scene can give the number of a scene that is gone, and so the
  //! handles of its nodes.
  static auto IsThere(const scene::SceneNode& node) -> bool
  {
    return node.IsAlive();
  }

  static auto ToText(const scene::SceneNode& node) -> std::string
  {
    return node.IsAlive() ? fmt::format("SceneNode({})", node.GetName())
                          : "SceneNode, gone";
  }
};

template <> struct Handle<api::Scene> : OwnedHandle<api::Scene, kTagScene> {
  static constexpr const char* kName = "Scene";
  static constexpr const char* kMetatable = "oxygen.scene";

  // NOLINTNEXTLINE(modernize-use-string-view): the others have to make it.
  static auto ToText(const api::Scene& /*scene*/) -> std::string
  {
    return "Scene";
  }
};

template <>
struct Handle<api::scene::SceneQuery>
  : OwnedHandle<api::scene::SceneQuery, kTagSceneQuery> {
  static constexpr const char* kName = "SceneQuery";
  static constexpr const char* kMetatable = "oxygen.scene.query";

  static auto ToText(const api::scene::SceneQuery& query) -> std::string
  {
    return "SceneQuery(" + query.Pattern() + ")";
  }
};

//! Its functions are still written by hand, in `SceneEnvironmentBindings.cpp`.
template <> struct Conversion<api::SceneEnvironment> {
  static auto Write(lua_State* state, const api::SceneEnvironment& environment)
    -> void
  {
    PushSceneEnvironment(state, environment.Owner());
  }

  // NOLINTNEXTLINE(modernize-use-string-view): the others have to make it.
  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "SceneEnvironment";
  }
};

template <>
struct Handle<api::scene::Camera>
  : OwnedHandle<api::scene::Camera, kTagSceneCamera> {
  static constexpr const char* kName = "Camera";
  static constexpr const char* kMetatable = "oxygen.scene.camera";

  static auto PushIdentity(lua_State* state, const api::scene::Camera& camera)
    -> void
  {
    PushIdentityOf(state, camera.Node());
  }
  //! A new scene can give the number of a scene that is gone, and so the
  //! handles of its nodes.
  static auto IsThere(const api::scene::Camera& camera) -> bool
  {
    return camera.Node().IsAlive();
  }

  static auto ToText(const api::scene::Camera& camera) -> std::string
  {
    return camera.Node().HasCamera()
      ? fmt::format("Camera({})", camera.Node().GetName())
      : "Camera, gone";
  }
};

template <>
struct Handle<api::scene::Light>
  : OwnedHandle<api::scene::Light, kTagSceneLight> {
  static constexpr const char* kName = "Light";
  static constexpr const char* kMetatable = "oxygen.scene.light";

  static auto PushIdentity(lua_State* state, const api::scene::Light& light)
    -> void
  {
    PushIdentityOf(state, light.Node());
  }
  //! A new scene can give the number of a scene that is gone, and so the
  //! handles of its nodes.
  static auto IsThere(const api::scene::Light& light) -> bool
  {
    return light.Node().IsAlive();
  }

  static auto ToText(const api::scene::Light& light) -> std::string
  {
    return light.Node().HasLight()
      ? fmt::format("Light({})", light.Node().GetName())
      : "Light, gone";
  }
};

} // namespace oxygen::scripting::bindings::bridge
