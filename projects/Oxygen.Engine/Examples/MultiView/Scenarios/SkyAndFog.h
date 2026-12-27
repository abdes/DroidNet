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

//! All kinds of materials in clear air, in fog, and beside a patch of fog.
class SkyAndFog final : public Scenario {
public:
  static constexpr std::string_view kName = "sky-and-fog";
  static constexpr std::string_view kWhatOneSees
    = "Shapes that are solid, shining, clear and masked, seen from two sides "
      "in clear air, in fog, and beside a patch of fog.";
  static constexpr auto kExperiments = std::array {
    Experiment {
      .what_to_do
      = "Hold step 2. Choose Fly, and go backwards with S for more than 40 m.",
      .what_is_right = "The shapes fade smoothly. No line shows where the "
                       "volumetric fog ends.",
    },
    Experiment {
      .what_to_do = "Hold step 3. Choose Orbit, and go around the shapes.",
      .what_is_right = "The patch of fog stays where it is, and looks like one "
                       "body from all sides.",
    },
  };

  SkyAndFog(ScenarioServices services, scene::Scene& scene);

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
