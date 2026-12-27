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
#include "MultiView/Story.h"

#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::examples::multiview {

//! Two views of the same scene that must never change each other's brightness.
class OwnExposure final : public Scenario {
public:
  static constexpr std::string_view kName = "own-exposure";
  static constexpr std::string_view kWhatOneSees
    = "Something happens to the exposure of the right view. The left one must "
      "not change.";
  static constexpr auto kExperiments = std::array {
    Experiment {
      .what_to_do = "Watch the left view for all steps, 26 seconds.",
      .what_is_right = "Its brightness never changes.",
    },
    Experiment {
      .what_to_do
      = "Hold step 1. Choose Fly, and look at the sky and then at the ground.",
      .what_is_right
      = "Only the left view, which you move, gets brighter or darker.",
    },
    Experiment {
      .what_to_do = "Click the right view under Views, and then All.",
      .what_is_right = "It is as bright alone as beside the other one.",
    },
  };

  OwnExposure(ScenarioServices services, scene::Scene& scene);

  [[nodiscard]] auto MainCamera() const -> scene::SceneNode override
  {
    return camera_;
  }
  [[nodiscard]] auto MakeViews(const ViewPort& area) const
    -> std::vector<TitledView> override;

  [[nodiscard]] auto GetStory() -> observer_ptr<Story> override
  {
    return observer_ptr { &story_ };
  }
  auto BeginStep(std::size_t index) -> void override;

private:
  SampleScene shapes_;
  scene::SceneNode camera_;
  scene::SceneNode right_camera_;
  Story story_;
};

} // namespace oxygen::examples::multiview
