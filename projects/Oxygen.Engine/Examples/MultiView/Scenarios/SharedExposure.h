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

//! A view that borrows the exposure of another one.
class SharedExposure final : public Scenario {
public:
  static constexpr std::string_view kName = "shared-exposure";
  static constexpr std::string_view kWhatOneSees
    = "The right view is as bright as the left one says, one frame later. When "
      "the left one goes away, the right one goes on by itself.";
  static constexpr auto kExperiments = std::array {
    Experiment {
      .what_to_do
      = "Hold step 1. Choose Fly, and look at the sky and then at the ground.",
      .what_is_right = "Both views get brighter or darker together.",
    },
    Experiment {
      .what_to_do = "Go from step 2 to step 3, and wait for 5 seconds.",
      .what_is_right = "The right view is as bright as before at first. Then "
                       "it slowly adapts.",
    },
  };

  SharedExposure(ScenarioServices services, scene::Scene& scene);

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

private:
  SampleScene shapes_;
  scene::SceneNode camera_;
  scene::SceneNode right_camera_;
  Story story_;
};

} // namespace oxygen::examples::multiview
