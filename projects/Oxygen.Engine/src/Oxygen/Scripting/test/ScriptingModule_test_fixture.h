//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <lua.h>
#include <lualib.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/EngineTag.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Scripting/Bindings/Contracts/IScriptBindingPack.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/LuauDefinitions.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Scripting/test/Fakes/FakeAsyncEngine.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::engine::internal {
struct EngineTagFactory {
  static auto Get() noexcept -> EngineTag { return EngineTag {}; }
};
} // namespace oxygen::engine::internal

namespace oxygen::scripting::test {

using oxygen::core::MakePhaseMask;
using oxygen::core::PhaseId;
using oxygen::engine::ModuleTimingData;
using namespace std::chrono_literals;

//! Adds `oxygen.events.test_emit`, and `test_listeners`, which counts those who
//! listen to a name of any thing.
class EmitForTestsPack final : public bindings::contracts::IScriptBindingPack {
public:
  [[nodiscard]] auto Name() const noexcept -> std::string_view override
  {
    return "oxygen.test_emit";
  }

  [[nodiscard]] auto Register(
    const bindings::contracts::ScriptBindingPackContext& context) const
    -> bool override
  {
    auto* const state = context.lua_state;
    lua_getref(state, context.runtime_env_ref);
    lua_getfield(state, -1, "oxygen");
    lua_getfield(state, -1, "events");
    lua_pushcfunction(state, Emit, "test_emit");
    lua_setfield(state, -2, "test_emit");
    lua_pushcfunction(state, CountListeners, "test_listeners");
    lua_setfield(state, -2, "test_listeners");
    lua_pop(state, 3);
    return true;
  }

private:
  static auto CountListeners(lua_State* state) -> int
  {
    auto count = std::size_t { 0 };
    for (const auto& event : bindings::ListEvents(state)) {
      if (event.name == luaL_checkstring(state, 1)) {
        count += event.listeners.size();
      }
    }
    lua_pushnumber(state, static_cast<double>(count));
    return 1;
  }

  static auto Emit(lua_State* state) -> int
  {
    auto phase = std::string(bindings::GetActiveEventPhase(state));
    if (lua_istable(state, 3)) {
      lua_getfield(state, 3, "phase");
      phase = luaL_checkstring(state, -1);
    }
    bindings::QueueEngineEventWithPayload(state, luaL_checkstring(state, 1),
      phase, lua_isnoneornil(state, 2) ? 0 : 2);
    return 0;
  }
};

class ScriptingModuleTest : public ::testing::Test {
public:
protected:
  static constexpr auto kDefaultTestPriority = engine::ModulePriority { 100U };

  using Tag = oxygen::engine::internal::EngineTagFactory;

  static auto MakeModule() -> ScriptingModule
  {
    return ScriptingModule { kDefaultTestPriority };
  }

  auto AttachModule(ScriptingModule& module) -> bool
  {
    return module.OnAttached(observer_ptr { &fake_engine_ });
  }

  //! Attaches a module whose scripts can also send events as the engine does:
  //! `oxygen.events.test_emit(event, value, { phase = "gameplay" })`.
  auto AttachModuleThatEmits(ScriptingModule& module) -> bool
  {
    return AttachModuleWith(module, std::make_shared<EmitForTestsPack>());
  }

  //! Attaches a module whose scripts also have what the packs offer.
  template <typename... Packs>
  auto AttachModuleWith(ScriptingModule& module, Packs... more) -> bool
  {
    auto packs = bindings::CreateDefaultBindingPacks();
    (packs.push_back(std::move(more)), ...);
    const bool are_registered
      = std::ranges::all_of(packs, [&module](auto& each) -> bool {
          return module.RegisterBindingPack(std::move(each));
        });
    return are_registered && AttachModule(module);
  }

  [[nodiscard]] auto FakeEngine() noexcept -> FakeAsyncEngine&
  {
    return fake_engine_;
  }

  [[nodiscard]] auto FakeEngine() const noexcept -> const FakeAsyncEngine&
  {
    return fake_engine_;
  }

private:
  FakeAsyncEngine fake_engine_;
};

} // namespace oxygen::scripting::test
