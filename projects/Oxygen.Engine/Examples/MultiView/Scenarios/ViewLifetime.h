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

//! A small view that comes, goes and changes its shape beside a large one.
class ViewLifetime final : public Scenario {
public:
  static constexpr std::string_view kName = "view-lifetime";
  static constexpr std::string_view kWhatOneSees
    = "The small view is moved, cut, hidden and made anew. The large one must "
      "not change.";
  static constexpr auto kExperiments = std::array {
    Experiment {
      .what_to_do = "Watch the large view for all steps, 24 seconds.",
      .what_is_right = "It never flickers, and its brightness never changes.",
    },
    Experiment {
      .what_to_do = "Hold step 5 for as long as you like, and go to step 6.",
      .what_is_right = "The small view is back at once, as bright as before.",
    },
    Experiment {
      .what_to_do = "Move the camera in any step.",
      .what_is_right = "Only the large view moves.",
    },
  };

  ViewLifetime(ScenarioServices services, scene::Scene& scene);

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
  [[nodiscard]] auto KeepsHistoryOf(ViewId view) const -> bool override;

private:
  [[nodiscard]] auto SmallName() const -> std::string_view;

  SampleScene shapes_;
  scene::SceneNode camera_;
  scene::SceneNode small_camera_;
  Story story_;
  bool is_other_small_ { false }; //!< It takes the place of the one before.
};

} // namespace oxygen::examples::multiview
