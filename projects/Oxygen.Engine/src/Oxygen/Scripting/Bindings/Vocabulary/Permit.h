//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <array>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Phase.h>

struct lua_State;

namespace oxygen {
class IAsyncEngine;
} // namespace oxygen

namespace oxygen::engine {
class FrameContext;
} // namespace oxygen::engine

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::scripting::bindings {
class EventListeners;
} // namespace oxygen::scripting::bindings

namespace oxygen::scripting::api {

//! Makes permits. Only the bridge to Luau has a definition of it.
class PermitIssuer;

//! What a function of the script API reaches of the engine that runs it.
class EngineAccess {
public:
  //! The engine that runs the script. There always is one.
  [[nodiscard]] auto Engine() const -> IAsyncEngine&;

  //! The present frame. Null while a script is loaded.
  [[nodiscard]] auto Frame() const -> observer_ptr<engine::FrameContext>;

  //! The scene that runs. Null when there is none.
  [[nodiscard]] auto Scene() const -> observer_ptr<oxygen::scene::Scene>;

  //! The functions of scripts that listen to events.
  [[nodiscard]] auto Listeners() const -> bindings::EventListeners;

protected:
  explicit EngineAccess(lua_State* state)
    : state_(state)
  {
  }

private:
  lua_State* state_;
};

//! Says in which phases a function of the script API may be called.
/*!
 Every function takes one first. Nobody but the bridge can make one, and it
 does so only in one of the phases. So a function that runs is allowed to.
*/
template <core::PhaseId... kPhases> class Permit : public EngineAccess {
public:
  static constexpr auto kAllowed = std::array { kPhases... };

  [[nodiscard]] static constexpr auto Allows(const core::PhaseId phase) -> bool
  {
    return std::ranges::contains(kAllowed, phase);
  }

  OXYGEN_MAKE_NON_COPYABLE(Permit)
  OXYGEN_MAKE_NON_MOVABLE(Permit)

  ~Permit() = default;

private:
  friend class PermitIssuer;

  explicit Permit(lua_State* state)
    : EngineAccess(state)
  {
  }
};

//! To read, to find and to load. All phases in which scripts run allow it.
using Asking
  = Permit<core::PhaseId::kFrameStart, core::PhaseId::kFixedSimulation,
    core::PhaseId::kFixedSceneMutation, core::PhaseId::kGameplay,
    core::PhaseId::kSceneMutation, core::PhaseId::kFrameEnd>;

//! To move a node, and to change what is on it.
using Changing
  = Permit<core::PhaseId::kFixedSimulation, core::PhaseId::kFixedSceneMutation,
    core::PhaseId::kGameplay, core::PhaseId::kSceneMutation>;

//! For the rules of a game.
using Ruling
  = Permit<core::PhaseId::kFixedSimulation, core::PhaseId::kFixedSceneMutation>;

//! For what the rules of a game must not depend on.
using Showing = Permit<core::PhaseId::kFrameStart, core::PhaseId::kGameplay,
  core::PhaseId::kSceneMutation, core::PhaseId::kFrameEnd>;

//! To make nodes, to remove them, and to hang them elsewhere.
using ChangingTree
  = Permit<core::PhaseId::kFixedSceneMutation, core::PhaseId::kSceneMutation>;

} // namespace oxygen::scripting::api
