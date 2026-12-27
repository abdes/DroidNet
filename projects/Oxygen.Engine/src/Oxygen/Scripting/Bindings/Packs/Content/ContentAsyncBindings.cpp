//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <lua.h>
#include <lualib.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Scripting/Bindings/BindingTable.h>
#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>
#include <Oxygen/Scripting/Bindings/Packs/Content/ContentAsyncBindings.h>
#include <Oxygen/Scripting/Bindings/Packs/Content/ContentBindingsCommon.h>
#include <Oxygen/Scripting/Bindings/Packs/Core/EventsBindings.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>

namespace oxygen::scripting::bindings {

namespace {
  constexpr int kKeyIndex = 1;
  constexpr int kFunctionIndex = 2;

  //! A load that a script has asked for.
  class ScriptLoad {
  public:
    ScriptLoad(const observer_ptr<IAsyncEngine> engine,
      const ScriptingSessionId session_id, ScriptLoadCallback callback)
      : engine_(engine)
      , session_id_(session_id)
      , callback_(std::move(callback))
    {
    }

    //! Hands the result to the script. The scripting module is looked up now:
    //! it can be gone by the time that a load ends.
    auto Finish(std::function<void(lua_State*)> push_result) -> void
    {
      const auto module = engine_->GetModule<ScriptingModule>();
      if (!module.has_value()) {
        return;
      }
      callback_.push_result = std::move(push_result);
      module->get().SubmitLoad(std::move(callback_), session_id_);
    }

  private:
    observer_ptr<IAsyncEngine> engine_;
    ScriptingSessionId session_id_;
    ScriptLoadCallback callback_;
  };

  //! Takes the function a script gave; empty when nothing can be loaded.
  auto BeginLoad(lua_State* state, const std::string_view binding_name)
    -> std::optional<ScriptLoad>
  {
    luaL_checktype(state, kFunctionIndex, LUA_TFUNCTION);
    const auto engine = GetActiveEngine(state);
    if (engine == nullptr || GetAssetLoader(state) == nullptr) {
      return std::nullopt;
    }
    const auto module = engine->GetModule<ScriptingModule>();
    if (!module.has_value()) {
      return std::nullopt;
    }
    return ScriptLoad {
      engine,
      module->get().GetSessionId(),
      ScriptLoadCallback {
        .owner = GetActiveEventListenerOwner(state),
        .function_ref = lua_ref(state, kFunctionIndex),
        .binding_name = std::string { binding_name },
        .push_result = {},
      },
    };
  }

  //! The completion of a load: `push` puts what was loaded on the Lua stack.
  template <typename PushFn> auto OnLoaded(ScriptLoad load, PushFn push)
  {
    return [load = std::move(load), push](auto loaded) mutable -> void {
      load.Finish([push, loaded = std::move(loaded)](lua_State* state) -> void {
        if (loaded == nullptr) {
          lua_pushnil(state);
        } else {
          static_cast<void>(push(state, loaded));
        }
      });
    };
  }

  auto PushStarted(lua_State* state, const bool started) -> int
  {
    lua_pushboolean(state, started ? 1 : 0);
    return 1;
  }

  auto AssetsLoadTextureAsync(lua_State* state) -> int
  {
    const auto key = RequireResourceKey(state, kKeyIndex);
    auto load = BeginLoad(state, "load_texture_async");
    if (!load.has_value()) {
      return PushStarted(state, false);
    }
    GetAssetLoader(state)->StartLoadTexture(key,
      OnLoaded(std::move(*load),
        [key](lua_State* target, const auto& resource) -> int {
          return PushTextureResource(target, key, resource);
        }));
    return PushStarted(state, true);
  }

  auto AssetsLoadBufferAsync(lua_State* state) -> int
  {
    const auto key = RequireResourceKey(state, kKeyIndex);
    auto load = BeginLoad(state, "load_buffer_async");
    if (!load.has_value()) {
      return PushStarted(state, false);
    }
    GetAssetLoader(state)->StartLoadBuffer(key,
      OnLoaded(std::move(*load),
        [key](lua_State* target, const auto& resource) -> int {
          return PushBufferResource(target, key, resource);
        }));
    return PushStarted(state, true);
  }

  auto AssetsLoadMaterialAsync(lua_State* state) -> int
  {
    const auto key = RequireAssetGuid(state, kKeyIndex);
    auto load = BeginLoad(state, "load_material_async");
    if (!load.has_value()) {
      return PushStarted(state, false);
    }
    GetAssetLoader(state)->StartLoadMaterialAsset(
      key, OnLoaded(std::move(*load), PushMaterialAsset));
    return PushStarted(state, true);
  }

  auto AssetsLoadGeometryAsync(lua_State* state) -> int
  {
    const auto key = RequireAssetGuid(state, kKeyIndex);
    auto load = BeginLoad(state, "load_geometry_async");
    if (!load.has_value()) {
      return PushStarted(state, false);
    }
    GetAssetLoader(state)->StartLoadGeometryAsset(
      key, OnLoaded(std::move(*load), PushGeometryAsset));
    return PushStarted(state, true);
  }

  auto AssetsLoadCollisionShapeAsync(lua_State* state) -> int
  {
    const auto key = RequireAssetGuid(state, kKeyIndex);
    auto load = BeginLoad(state, "load_collision_shape_async");
    if (!load.has_value()) {
      return PushStarted(state, false);
    }
    GetAssetLoader(state)->StartLoadCollisionShapeAsset(
      key, OnLoaded(std::move(*load), PushCollisionShapeAsset));
    return PushStarted(state, true);
  }

  auto AssetsLoadScriptAsync(lua_State* state) -> int
  {
    const auto key = RequireAssetGuid(state, kKeyIndex);
    auto load = BeginLoad(state, "load_script_async");
    if (!load.has_value()) {
      return PushStarted(state, false);
    }
    GetAssetLoader(state)->StartLoadScriptAsset(
      key, OnLoaded(std::move(*load), PushScriptAsset));
    return PushStarted(state, true);
  }

  auto AssetsLoadInputActionAsync(lua_State* state) -> int
  {
    const auto key = RequireAssetGuid(state, kKeyIndex);
    auto load = BeginLoad(state, "load_input_action_async");
    if (!load.has_value()) {
      return PushStarted(state, false);
    }
    // The loader reads an action only with a context that maps it, so this
    // finds an action that is in memory already.
    OnLoaded(std::move(*load), PushInputActionAsset)(
      GetAssetLoader(state)->GetInputActionAsset(key));
    return PushStarted(state, true);
  }

  auto AssetsLoadInputMappingContextAsync(lua_State* state) -> int
  {
    const auto key = RequireAssetGuid(state, kKeyIndex);
    auto load = BeginLoad(state, "load_input_mapping_context_async");
    if (!load.has_value()) {
      return PushStarted(state, false);
    }
    GetAssetLoader(state)->StartLoadInputMappingContextAsset(
      key, OnLoaded(std::move(*load), PushInputMappingContextAsset));
    return PushStarted(state, true);
  }

  constexpr auto kAsyncFunctions = std::to_array<BindingFunction>({
    {
      .name = "load_texture_async",
      .function = AssetsLoadTextureAsync,
      .signature
      = "(key: number, callback: (asset: TextureResource?) -> ()) -> boolean",
    },
    {
      .name = "load_buffer_async",
      .function = AssetsLoadBufferAsync,
      .signature
      = "(key: number, callback: (asset: BufferResource?) -> ()) -> boolean",
    },
    {
      .name = "load_material_async",
      .function = AssetsLoadMaterialAsync,
      .signature
      = "(guid: string, callback: (asset: MaterialAsset?) -> ()) -> boolean",
    },
    {
      .name = "load_geometry_async",
      .function = AssetsLoadGeometryAsync,
      .signature
      = "(guid: string, callback: (asset: GeometryAsset?) -> ()) -> boolean",
    },
    {
      .name = "load_collision_shape_async",
      .function = AssetsLoadCollisionShapeAsync,
      .signature
      = "(guid: string, callback: (asset: CollisionShapeAsset?) -> ()) -> "
        "boolean",
    },
    {
      .name = "load_script_async",
      .function = AssetsLoadScriptAsync,
      .signature
      = "(guid: string, callback: (asset: ScriptAsset?) -> ()) -> boolean",
    },
    {
      .name = "load_input_action_async",
      .function = AssetsLoadInputActionAsync,
      .signature
      = "(guid: string, callback: (asset: InputActionAsset?) -> ()) -> boolean",
    },
    {
      .name = "load_input_mapping_context_async",
      .function = AssetsLoadInputMappingContextAsync,
      .signature
      = "(guid: string, callback: (asset: InputMappingContextAsset?) -> ()) -> "
        "boolean",
    },
  });
} // namespace

auto RegisterContentModuleAsync(lua_State* state, const int module_index)
  -> void
{
  RegisterFunctions(state, module_index, kAsyncFunctions);
}

auto ContentAsyncFunctions() -> std::span<const BindingFunction>
{
  return kAsyncFunctions;
}

} // namespace oxygen::scripting::bindings
