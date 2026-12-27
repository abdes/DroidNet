//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "MultiView/Panes.h"
#include "MultiView/Scenario.h"
#include "MultiView/Story.h"
#include <glm/ext/vector_float3.hpp>

#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::examples::multiview {

//! Whether the shadows of local lights are right, whatever happens to them.
/*!
 It is made of booths. Each has a local light of its own, and one thing that
 changes. A shadow that is not drawn again when it has to be stands still, or
 is where nothing is any more. No other light casts one, so nothing hides it.
*/
class LocalShadows final : public Scenario {
public:
  static constexpr std::string_view kName = "local-shadows";
  static constexpr std::string_view kWhatOneSees
    = "Ten booths, each with a light and one thing that changes. In all views, "
      "the shadow follows at once.";
  static constexpr auto kExperiments = std::array {
    Experiment {
      .what_to_do = "Wait for 12 seconds, and watch the far view.",
      .what_is_right = "It is away for 2 seconds. Its shadows are right at "
                       "once when it is back.",
    },
    Experiment {
      .what_to_do = "Watch booth 2 when its crate leaves the light.",
      .what_is_right = "No shadow stays behind.",
    },
    Experiment {
      .what_to_do = "Watch booth 5 when its light goes out.",
      .what_is_right = "The crate moves in the dark. When the light is back, "
                       "no shadow is left at the old place.",
    },
    Experiment {
      .what_to_do = "Choose Fly, and go backwards with S until the sphere in "
                    "booth 8 becomes a cube.",
      .what_is_right = "Its shadow becomes that of a cube in the same frame. "
                       "The other views keep theirs.",
    },
    Experiment {
      .what_to_do = "Click the front view under Views, and then All.",
      .what_is_right = "Its shadows are the same alone and beside the others.",
    },
  };

  LocalShadows(ScenarioServices services, scene::Scene& scene);

  [[nodiscard]] auto MainCamera() const -> scene::SceneNode override
  {
    return cameras_.front();
  }
  [[nodiscard]] auto MakeViews(const ViewPort& area) const
    -> std::vector<TitledView> override;
  auto Animate(Seconds step) -> void override;
  auto DrawLabels(const ViewPort& area) const -> void override;

private:
  struct Booth {
    std::string_view name;
    glm::vec3 ground { 0.0F }; //!< Its middle.
    scene::SceneNode light;
    scene::SceneNode shape; //!< Dead in the booth that a crate jumps to.
  };

  //! The front row from left to right, then the back row.
  enum class BoothIndex : std::uint8_t {
    kStill,
    kComesAndGoes,
    kTurns,
    kLightMoves,
    kLightGoesOut,
    kJumpsAway,
    kJumpsHere,
    kLods,
    kShadowGoesOut,
    kBends,
  };
  static constexpr auto kBoothCount = std::size_t { 10U };
  static constexpr auto kPaneCount = std::size_t { 4U };

  auto AddLights(scene::Scene& scene) -> void;
  auto AddShapes(scene::Scene& scene) -> void;

  auto Bend() -> void;
  [[nodiscard]] auto At(BoothIndex booth) -> Booth&;

  //! The far pane is away for a moment now and then, and comes back.
  [[nodiscard]] auto IsDrawn(std::size_t pane) const -> bool;

  observer_ptr<const scene::Scene> scene_;
  std::array<Booth, kBoothCount> booths_;
  std::array<scene::SceneNode, kPaneCount> cameras_;
  Seconds time_ { 0.0F };
};

} // namespace oxygen::examples::multiview
