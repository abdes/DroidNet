//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <optional>
#include <string_view>

#include <Oxygen/Core/Phase.h>

namespace oxygen::scripting::bindings {

//! All phases in which scripts run.
inline constexpr auto kScriptPhases = std::array {
  core::PhaseId::kFrameStart,
  core::PhaseId::kFixedSimulation,
  core::PhaseId::kFixedSceneMutation,
  core::PhaseId::kGameplay,
  core::PhaseId::kSceneMutation,
  core::PhaseId::kFrameEnd,
};

//! What scripts call a phase, such as `scene_mutation`. Empty for a phase in
//! which no script runs.
[[nodiscard]] auto NameOfPhase(core::PhaseId phase) -> std::string_view;

//! The phase that scripts call \p name, or nothing.
[[nodiscard]] auto FindPhase(std::string_view name)
  -> std::optional<core::PhaseId>;

} // namespace oxygen::scripting::bindings
