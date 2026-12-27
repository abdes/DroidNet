//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "MultiView/Scenario.h"
#include "MultiView/ScenarioCatalog.h"
#include "MultiView/Scenarios/FogOnEachPath.h"
#include "MultiView/Scenarios/LocalShadows.h"
#include "MultiView/Scenarios/Offscreen.h"
#include "MultiView/Scenarios/OwnExposure.h"
#include "MultiView/Scenarios/PictureInPicture.h"
#include "MultiView/Scenarios/SharedExposure.h"
#include "MultiView/Scenarios/SkyAndFog.h"
#include "MultiView/Scenarios/ViewFeatures.h"
#include "MultiView/Scenarios/ViewFromView.h"
#include "MultiView/Scenarios/ViewLifetime.h"
#include "MultiView/Scenarios/ViewModes.h"

#include <Oxygen/Scene/Scene.h>

namespace oxygen::examples::multiview {

namespace {

  template <typename T> constexpr auto Entry() -> ScenarioEntry
  {
    return {
      .name = T::kName,
      .what_one_sees = T::kWhatOneSees,
      .experiments = T::kExperiments,
      .make = [](ScenarioServices services,
                scene::Scene& scene) -> std::unique_ptr<Scenario> {
        return std::make_unique<T>(std::move(services), scene);
      },
    };
  }

  constexpr auto kScenarios = std::array {
    Entry<PictureInPicture>(),
    Entry<ViewModes>(),
    Entry<ViewFromView>(),
    Entry<Offscreen>(),
    Entry<ViewFeatures>(),
    Entry<OwnExposure>(),
    Entry<SharedExposure>(),
    Entry<ViewLifetime>(),
    Entry<SkyAndFog>(),
    Entry<FogOnEachPath>(),
    Entry<LocalShadows>(),
  };

} // namespace

auto AllScenarios() -> std::span<const ScenarioEntry> { return kScenarios; }

auto FindScenario(const std::string_view name) -> std::optional<std::size_t>
{
  const auto found = std::ranges::find(kScenarios, name, &ScenarioEntry::name);
  return found != kScenarios.end()
    ? std::optional { static_cast<std::size_t>(
        std::distance(kScenarios.begin(), found)) }
    : std::nullopt;
}

} // namespace oxygen::examples::multiview
