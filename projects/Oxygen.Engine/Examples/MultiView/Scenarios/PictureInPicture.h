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

//! One view over another, as a game shows a map or a mirror.
class PictureInPicture final : public Scenario {
public:
  static constexpr std::string_view kName = "picture-in-picture";
  static constexpr std::string_view kWhatOneSees
    = "The same shapes from two sides. The small view lies over the large one.";
  static constexpr auto kExperiments = std::array {
    Experiment {
      .what_to_do = "Move the camera around.",
      .what_is_right = "Only the large view moves.",
    },
    Experiment {
      .what_to_do = "Choose Fly, and go on until the shapes are behind you.",
      .what_is_right = "The small view still shows all of them.",
    },
  };

  PictureInPicture(ScenarioServices services, scene::Scene& scene);

  [[nodiscard]] auto MainCamera() const -> scene::SceneNode override
  {
    return camera_;
  }
  [[nodiscard]] auto MakeViews(const ViewPort& area) const
    -> std::vector<TitledView> override;

private:
  SampleScene shapes_;
  scene::SceneNode camera_;
  scene::SceneNode small_camera_;
};

} // namespace oxygen::examples::multiview
