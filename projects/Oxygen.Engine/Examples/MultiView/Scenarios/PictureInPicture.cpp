//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cmath>
#include <utility>
#include <vector>

#include "MultiView/Cameras.h"
#include "MultiView/Exposures.h"
#include "MultiView/Panes.h"
#include "MultiView/SampleScene.h"
#include "MultiView/Scenario.h"
#include "MultiView/Scenarios/PictureInPicture.h"

#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/CompositionView.h>

namespace oxygen::examples::multiview {

PictureInPicture::PictureInPicture(
  ScenarioServices services, scene::Scene& scene)
  : Scenario(std::move(services))
  , shapes_(scene)
  , camera_(AddCamera(scene, "Large",
      { .from = { 4.0F, -7.0F, 1.7F }, .at = SampleScene::kMiddle }))
  , small_camera_(AddCamera(scene, "Small",
      { .from = { -5.0F, -4.0F, 1.5F }, .at = SampleScene::kMiddle }))
{
}

auto PictureInPicture::MakeViews(const ViewPort& area) const
  -> std::vector<TitledView>
{
  using vortex::CompositionView;
  constexpr auto kPart = 0.45F;
  constexpr auto kMargin = 40.0F;
  const auto width = std::floor(area.width * kPart);
  auto large = CompositionView::ForScene(
    Services().view_id("PictureInPicture.Large"), MakeView(area), camera_);
  large.name = "PictureInPicture.Large";
  auto small
    = CompositionView::ForPip(Services().view_id("PictureInPicture.Small"),
      CompositionView::ZOrder { CompositionView::kZOrderScene.get() + 1 },
      MakeView({
        .top_left_x = area.top_left_x + area.width - width - kMargin,
        .top_left_y = area.top_left_y + kMargin,
        .width = width,
        .height = std::floor(area.height * kPart),
      }),
      small_camera_);
  small.name = "PictureInPicture.Small";
  for (auto* const view : { &large, &small }) {
    view->with_atmosphere = true;
    view->render_settings.exposure = DaylightExposure();
  }
  return {
    { .view = std::move(large), .title = "" },
    { .view = std::move(small), .title = "From the side" },
  };
}

} // namespace oxygen::examples::multiview
