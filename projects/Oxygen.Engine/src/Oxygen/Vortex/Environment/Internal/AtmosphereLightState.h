//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Vortex/Environment/Types/AtmosphereLightModel.h>

namespace oxygen::vortex::environment::internal {

struct ResolvedAtmosphereLightState {
  environment::AtmosphereLightSlots atmosphere_lights {};
  std::array<scene::NodeHandle, environment::kAtmosphereLightSlotCount>
    source_nodes {};
  std::uint32_t active_light_count { 0U };
  std::uint64_t authored_hash { 0U };
  std::uint64_t revision { 0U };
};

class AtmosphereLightState {
public:
  [[nodiscard]] auto Update(const scene::Scene& scene) -> bool;
  auto Reset() -> void;

  [[nodiscard]] auto GetState() const noexcept
    -> const ResolvedAtmosphereLightState&
  {
    return state_;
  }

private:
  //! What the state was made from.
  struct Source {
    scene::Scene::LifetimeId scene;
    scene::LightRevision lights;
    scene::EnvironmentRevision atmosphere;

    auto operator==(const Source&) const -> bool = default;
  };

  std::optional<Source> source_;
  ResolvedAtmosphereLightState state_ {};
};

} // namespace oxygen::vortex::environment::internal
