//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <bit>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <fmt/format.h>
#include <lua.h>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Content/ContentBindingsCommon.h>
#include <Oxygen/Scripting/Api/Core/Handles.h> // IWYU pragma: keep
#include <Oxygen/Scripting/Api/Input/Handles.h> // IWYU pragma: keep
#include <Oxygen/Scripting/Api/Scene/AssetChoices.h>
#include <Oxygen/Scripting/Api/Scene/Cameras.h>
#include <Oxygen/Scripting/Api/Scene/Lights.h>
#include <Oxygen/Scripting/Api/Scene/MessageBindings.h>
#include <Oxygen/Scripting/Api/Scene/Messages.h>
#include <Oxygen/Scripting/Api/Scene/Queries.h>
#include <Oxygen/Scripting/Api/Scene/Rays.h>
#include <Oxygen/Scripting/Api/Scene/SameNode.h>
#include <Oxygen/Scripting/Api/Scene/Scene.h>
#include <Oxygen/Scripting/Api/Scene/SceneEnvironmentBindings.h>
#include <Oxygen/Scripting/Api/Scene/SceneNodeBindings.h>
#include <Oxygen/Scripting/Api/Scene/ScriptParamsBindings.h>
#include <Oxygen/Scripting/Api/Scene/ScriptValues.h>
#include <Oxygen/Scripting/Api/Scene/Scripts.h>
#include <Oxygen/Scripting/Api/Scene/Surfaces.h>
#include <Oxygen/Scripting/Attachment/ScriptName.h>
#include <Oxygen/Scripting/Bindings/Bridge/Conversion.h>
#include <Oxygen/Scripting/Bindings/Bridge/Handle.h>
#include <Oxygen/Scripting/Bindings/Bridge/Listening.h> // IWYU pragma: keep
#include <Oxygen/Scripting/Bindings/Bridge/Mistakes.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>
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

//! An asset that a script holds. Its functions are still written by hand, in
//! `ContentUserdataBindings.cpp`.
template <typename Asset, AssetUserdataKind kKind, auto kMember, auto kPush>
struct AssetConversion {
  using Pointer = std::shared_ptr<const Asset>;

  static auto Matches(const StackValue& value) -> bool
  {
    const auto held = Find(value);
    return held != nullptr;
  }

  static auto Read(const StackValue& value) -> ReadResult<Pointer>
  {
    auto held = Find(value);
    if (held == nullptr) {
      return Err(WrongType(value, "an asset of the right kind"));
    }
    return Ok(std::move(held));
  }

  static auto Write(lua_State* state, const Pointer& asset) -> void
  {
    kPush(state, asset);
  }

private:
  static auto Find(const StackValue& value) -> Pointer
  {
    const auto* const held = static_cast<const AssetUserdata*>(
      lua_touserdatatagged(value.State(), value.Index(), kTagAsset));
    const bool is_of_kind = held != nullptr && held->kind == kKind;
    return is_of_kind ? held->*kMember : nullptr;
  }
};

template <>
struct Conversion<api::scene::MaterialPtr>
  : AssetConversion<data::MaterialAsset, AssetUserdataKind::kMaterial,
      &AssetUserdata::material, PushMaterialAsset> {
  // NOLINTNEXTLINE(modernize-use-string-view): the others have to make it.
  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "MaterialAsset";
  }
};

template <>
struct Conversion<api::scene::GeometryPtr>
  : AssetConversion<data::GeometryAsset, AssetUserdataKind::kGeometry,
      &AssetUserdata::geometry, PushGeometryAsset> {
  // NOLINTNEXTLINE(modernize-use-string-view): the others have to make it.
  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "GeometryAsset";
  }
};

template <>
struct Conversion<api::scene::ScriptPtr>
  : AssetConversion<data::ScriptAsset, AssetUserdataKind::kScript,
      &AssetUserdata::script, PushScriptAsset> {
  // NOLINTNEXTLINE(modernize-use-string-view): the others have to make it.
  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "ScriptAsset";
  }
};

template <>
struct Handle<api::scene::NodeScript>
  : OwnedHandle<api::scene::NodeScript, kTagNodeScript> {
  static constexpr const char* kName = "NodeScript";
  static constexpr const char* kMetatable = "oxygen.scene.node_script";

  //! The node, and its slot.
  static auto PushIdentity(
    lua_State* state, const api::scene::NodeScript& script) -> void
  {
    const auto text = fmt::format(
      "{}/{}", script.Node().GetHandle().Handle(), script.SlotId().get());
    lua_pushlstring(state, text.data(), text.size());
  }
  static auto IsThere(const api::scene::NodeScript& script) -> bool
  {
    return script.Find() != nullptr;
  }

  static auto ToText(const api::scene::NodeScript& script) -> std::string
  {
    const auto slot = script.Find();
    return slot != nullptr && slot->Asset() != nullptr
      ? fmt::format("NodeScript({} on {})", ScriptName(*slot->Asset()),
          script.Node().GetName())
      : "NodeScript, gone";
  }
};

//! Which kinds of values there are, only the script says that has declared
//! them.
template <> struct Conversion<api::scene::NodeScriptParams> {
  static auto Write(
    lua_State* state, const api::scene::NodeScriptParams& params) -> void
  {
    PushParamsOf(state, params.Script());
  }

  // NOLINTNEXTLINE(modernize-use-string-view): the others have to make it.
  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "{ [string]: any }";
  }
};

//! As `NodeScriptParams`: only a script knows which state it declares.
template <> struct Conversion<api::scene::NodeState> {
  static auto Write(lua_State* state, const api::scene::NodeState& node) -> void
  {
    PushStateOf(state, node);
  }

  // NOLINTNEXTLINE(modernize-use-string-view): the others have to make it.
  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "{ read [string]: any }";
  }
};

template <> struct Conversion<api::scene::GivenParams> {
  using Params = api::scene::GivenParams;

  static auto Read(const StackValue& value) -> ReadResult<Params>
  {
    if (!value.Is(LUA_TTABLE)) {
      return Err(WrongType(value, "a table"));
    }
    auto* const state = value.State();
    auto params = Params {};
    lua_pushnil(state);
    while (lua_next(state, value.Index()) != 0) {
      auto mistake
        = ReadEntry(StackValue { state, -2 }, StackValue { state, -1 }, params);
      lua_pop(state, 1); // value
      if (mistake) {
        lua_pop(state, 1); // key
        return Err(*std::move(mistake));
      }
    }
    return Ok(std::move(params));
  }

  static auto Write(lua_State* state, const Params& params) -> void
  {
    lua_createtable(state, 0, static_cast<int>(params.Entries().size()));
    for (const auto& [name, value] : params.Entries()) {
      Conversion<api::scene::GivenValue>::Write(state, value);
      lua_setfield(state, -2, name.c_str());
    }
  }

  // NOLINTNEXTLINE(modernize-use-string-view): the others have to make it.
  static auto Describe(TypeDefinitions& /*types*/, Origin /*origin*/)
    -> std::string
  {
    return "{ [string]: any }";
  }

private:
  // NOLINTNEXTLINE(bugprone-easily-swappable-parameters): as in Luau.
  static auto ReadEntry(const StackValue& key, const StackValue& value,
    Params& params) -> std::optional<api::Mistake>
  {
    if (!key.Is(LUA_TSTRING)) {
      return api::Mistake {
        .subject = {},
        .message = "must have a name for each value",
      };
    }
    auto name = std::string(key.Text());
    auto given = Conversion<api::scene::GivenValue>::Read(value);
    if (!given) {
      return Within(name, std::move(given).error());
    }
    params.Add(std::move(name), *std::move(given));
    return std::nullopt;
  }
};

template <>
struct Handle<api::scene::SurfaceSelection>
  : OwnedHandle<api::scene::SurfaceSelection, kTagSceneSurfaceSelection> {
  static constexpr const char* kName = "SurfaceSelection";
  static constexpr const char* kMetatable = "oxygen.scene.surface_selection";

  static auto ToText(const api::scene::SurfaceSelection& selection)
    -> std::string
  {
    return fmt::format("Surfaces({})", selection.Thing().GetName());
  }
};

template <>
struct Handle<api::scene::Surface>
  : OwnedHandle<api::scene::Surface, kTagSceneSurface> {
  static constexpr const char* kName = "Surface";
  static constexpr const char* kMetatable = "oxygen.scene.surface";

  //! The node, and its surface.
  static auto PushIdentity(lua_State* state, const api::scene::Surface& surface)
    -> void
  {
    const auto text = fmt::format("{}/{}", surface.Node().GetHandle().Handle(),
      data::to_string(surface.Id()));
    lua_pushlstring(state, text.data(), text.size());
  }
  //! A new scene can give the number of a scene that is gone, and so the
  //! handles of its nodes.
  static auto IsThere(const api::scene::Surface& surface) -> bool
  {
    return surface.Node().IsAlive();
  }

  static auto ToText(const api::scene::Surface& surface) -> std::string
  {
    return surface.IsThere()
      ? fmt::format("Surface({} of {})", data::to_string(surface.Id()),
          surface.Node().GetName())
      : "Surface, gone";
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
struct Handle<api::scene::Ray> : OwnedHandle<api::scene::Ray, kTagRay> {
  static constexpr const char* kName = "Ray";
  static constexpr const char* kMetatable = "oxygen.ray";

  static auto ToText(const api::scene::Ray& ray) -> std::string
  {
    return fmt::format("Ray(from {:f}, {:f}, {:f} to {:f}, {:f}, {:f})",
      ray.Line().origin.x, ray.Line().origin.y, ray.Line().origin.z,
      ray.Line().direction.x, ray.Line().direction.y, ray.Line().direction.z);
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
