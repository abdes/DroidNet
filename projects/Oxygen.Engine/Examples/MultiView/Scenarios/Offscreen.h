//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <string_view>
#include <vector>

#include "MultiView/Panes.h"
#include "MultiView/SampleScene.h"
#include "MultiView/Scenario.h"

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Graphics/Common/Framebuffer.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/Renderer.h>

namespace oxygen::examples::multiview {

//! Images that are drawn beside the views, as for a preview or a thumbnail.
class Offscreen final : public Scenario {
public:
  static constexpr std::string_view kName = "offscreen";
  static constexpr std::string_view kWhatOneSees
    = "Two images that no view of the window draws: a deferred one, and a "
      "forward one. They lie over the view.";
  static constexpr auto kExperiments = std::array {
    Experiment {
      .what_to_do = "Move the camera around.",
      .what_is_right = "The two images stay as they are. They have cameras of "
                       "their own.",
    },
    Experiment {
      .what_to_do = "Change to the next scenario and come back.",
      .what_is_right = "Both images are there again at once.",
    },
  };

  Offscreen(ScenarioServices services, scene::Scene& scene);
  ~Offscreen() override;

  OXYGEN_MAKE_NON_COPYABLE(Offscreen)
  OXYGEN_MAKE_NON_MOVABLE(Offscreen)

  [[nodiscard]] auto MainCamera() const -> scene::SceneNode override
  {
    return camera_;
  }
  [[nodiscard]] auto MakeViews(const ViewPort& area) const
    -> std::vector<TitledView> override;
  auto DrawImages(engine::FrameContext& context) -> void override;
  [[nodiscard]] auto PlaceImages(const ViewPort& area) const
    -> std::vector<vortex::Renderer::RuntimeTextureCompositionLayer> override;
  auto DrawLabels(const ViewPort& area) const -> void override;

private:
  struct Image {
    std::string_view name;
    std::string_view title;
    //! Not of the views in the window, which end when they are not shown.
    ViewId view_id { kInvalidViewId };
    platform::window::ExtentT size;
    vortex::Renderer::OffscreenPipelineInput pipeline;
    scene::SceneNode camera;
    std::shared_ptr<graphics::Framebuffer> target;
  };

  auto MakeTarget(Image& image) const -> void;
  auto Draw(const Image& image, engine::FrameContext& context) const -> void;
  [[nodiscard]] auto PlaceOf(std::size_t image, const ViewPort& area) const
    -> ViewPort;

  SampleScene shapes_;
  scene::SceneNode camera_;
  std::array<Image, 2> images_;
};

} // namespace oxygen::examples::multiview
