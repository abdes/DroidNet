//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <string_view>
#include <vector>

#include "MultiView/Panes.h"
#include "MultiView/SampleScene.h"
#include "MultiView/Scenario.h"

#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::examples::multiview {

//! The same camera, drawn in four ways.
class ViewModes final : public Scenario {
public:
  static constexpr std::string_view kName = "view-modes";
  static constexpr std::string_view kWhatOneSees
    = "One camera, drawn lit, as wires, as normals, and as the shadow of the "
      "sun.";
  static constexpr auto kExperiments = std::array {
    Experiment {
      .what_to_do = "Move the camera around.",
      .what_is_right = "All four views move together. None is a frame late.",
    },
    Experiment {
      .what_to_do = "Go close to a shape and look at its edges.",
      .what_is_right
      = "Wires, normals and shadow are where the lit view has them.",
    },
  };

  ViewModes(ScenarioServices services, scene::Scene& scene);

  [[nodiscard]] auto MainCamera() const -> scene::SceneNode override
  {
    return camera_;
  }
  [[nodiscard]] auto MakeViews(const ViewPort& area) const
    -> std::vector<TitledView> override;

private:
  SampleScene shapes_;
  scene::SceneNode camera_;
};

} // namespace oxygen::examples::multiview
