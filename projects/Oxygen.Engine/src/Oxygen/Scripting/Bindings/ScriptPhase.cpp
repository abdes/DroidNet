//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

#include <Oxygen/Core/Phase.h>
#include <Oxygen/Scripting/Bindings/ScriptPhase.h>

namespace oxygen::scripting::bindings {

namespace {

  struct NamedPhase {
    core::PhaseId phase;
    std::string_view name;
  };

  constexpr auto kPhases = std::to_array<NamedPhase>({
    { .phase = core::PhaseId::kFrameStart, .name = "frame_start" },
    { .phase = core::PhaseId::kFixedSimulation, .name = "fixed_simulation" },
    { .phase = core::PhaseId::kFixedSceneMutation,
      .name = "fixed_scene_mutation" },
    { .phase = core::PhaseId::kGameplay, .name = "gameplay" },
    { .phase = core::PhaseId::kSceneMutation, .name = "scene_mutation" },
    { .phase = core::PhaseId::kFrameEnd, .name = "frame_end" },
  });

} // namespace

auto NameOfPhase(const core::PhaseId phase) -> std::string_view
{
  const auto found = std::ranges::find(kPhases, phase, &NamedPhase::phase);
  return found != kPhases.end() ? found->name : std::string_view {};
}

auto FindPhase(const std::string_view name) -> std::optional<core::PhaseId>
{
  const auto found = std::ranges::find(kPhases, name, &NamedPhase::name);
  return found != kPhases.end() ? std::optional { found->phase } : std::nullopt;
}

} // namespace oxygen::scripting::bindings
