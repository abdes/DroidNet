//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

#include "MultiView/Scenario.h"

#include <Oxygen/Scene/Scene.h>

namespace oxygen::examples::multiview {

struct ScenarioEntry {
  std::string_view name;
  std::string_view what_one_sees;
  std::span<const Experiment> experiments;
  //! \param scene Is empty, and lives as long as the scenario.
  std::unique_ptr<Scenario> (*make)(
    ScenarioServices services, scene::Scene& scene);
};

//! All scenarios. To add one, write its class and put it into this list.
[[nodiscard]] auto AllScenarios() -> std::span<const ScenarioEntry>;

//! Its place in the list.
[[nodiscard]] auto FindScenario(std::string_view name)
  -> std::optional<std::size_t>;

} // namespace oxygen::examples::multiview
