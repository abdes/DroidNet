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

//! A view that shows the picture of another one, like a screen in a room.
class ViewFromView final : public Scenario {
public:
  static constexpr std::string_view kName = "view-from-view";
  static constexpr std::string_view kWhatOneSees
    = "The large view has the picture of the small one in its corner. The two "
      "pictures are the same, and of the same frame.";
  static constexpr auto kExperiments = std::array {
    Experiment {
      .what_to_do = "Close this panel, and compare the corner of the large "
                    "view with the small view.",
      .what_is_right = "They show the same shapes from the same side.",
    },
    Experiment {
      .what_to_do = "Move the camera around.",
      .what_is_right
      = "The large view moves, and the picture in its corner does not.",
    },
    Experiment {
      .what_to_do = "Click the large view under Views.",
      .what_is_right
      = "The small one stays too, because the large one reads its picture.",
    },
  };

  ViewFromView(ScenarioServices services, scene::Scene& scene);

  [[nodiscard]] auto MainCamera() const -> scene::SceneNode override
  {
    return camera_;
  }
  [[nodiscard]] auto MakeViews(const ViewPort& area) const
    -> std::vector<TitledView> override;

private:
  SampleScene shapes_;
  scene::SceneNode camera_;
  scene::SceneNode other_camera_;
};

} // namespace oxygen::examples::multiview
