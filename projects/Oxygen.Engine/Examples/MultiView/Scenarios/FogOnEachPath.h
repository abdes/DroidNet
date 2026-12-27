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
#include "MultiView/Scenario.h"
#include "MultiView/Story.h"
#include "MultiView/Weather.h"

#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::examples::multiview {

//! Whether each kind of fog is drawn once on everything, however it is drawn.
class FogOnEachPath final : public Scenario {
public:
  static constexpr std::string_view kName = "fog-on-each-path";
  static constexpr std::string_view kWhatOneSees
    = "Cards near and far. The left half of each is opaque, the right half "
      "translucent. The left view is deferred, the right one forward. A seam "
      "in a card, or a difference between the views, is a fog that is missing "
      "or drawn twice. Today steps 3 to 6 have a seam: translucent surfaces "
      "get only the haze (VX-TRANS-01).";
  static constexpr auto kExperiments = std::array {
    Experiment {
      .what_to_do = "Hold step 1, and go through the steps one by one.",
      .what_is_right
      = "No card has a seam in the middle, and both views look the same.",
    },
    Experiment {
      .what_to_do
      = "Hold step 3. Choose Fly, and go towards the card at 35 m with W.",
      .what_is_right = "The fog on it gets thinner, equally in both views.",
    },
    Experiment {
      .what_to_do = "Hold step 5. Choose Fly, and go around the patch of fog.",
      .what_is_right
      = "It hides what is behind it, and nothing in front of it.",
    },
  };

  FogOnEachPath(ScenarioServices services, scene::Scene& scene);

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
  auto BeginStep(std::size_t step) -> void override;
  auto DrawLabels(const ViewPort& area) const -> void override;

private:
  auto AddCards(scene::Scene& scene) -> void;

  Weather weather_;
  scene::SceneNode camera_;
  Story story_;
};

} // namespace oxygen::examples::multiview
