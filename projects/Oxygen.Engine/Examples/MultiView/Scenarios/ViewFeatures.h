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

//! The same camera, and what a view can leave out.
class ViewFeatures final : public Scenario {
public:
  static constexpr std::string_view kName = "view-features";
  static constexpr std::string_view kWhatOneSees
    = "One camera, drawn with everything, and without some of it. Views that "
      "make no picture are black.";
  static constexpr auto kExperiments = std::array {
    Experiment {
      .what_to_do = "Compare each view with the first one, Everything.",
      .what_is_right = "Only what its title says is missing.",
    },
    Experiment {
      .what_to_do
      = "Choose Fly, and go backwards with S, away from the shapes.",
      .what_is_right
      = "They fade in the fog, but not in the view that has no environment.",
    },
  };

  ViewFeatures(ScenarioServices services, scene::Scene& scene);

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
