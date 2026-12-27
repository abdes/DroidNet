//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <utility>
#include <vector>

#include "MultiView/Cameras.h"
#include "MultiView/Exposures.h"
#include "MultiView/Panes.h"
#include "MultiView/SampleScene.h"
#include "MultiView/Scenario.h"
#include "MultiView/Scenarios/ViewFromView.h"

#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/CompositionView.h>

namespace oxygen::examples::multiview {

ViewFromView::ViewFromView(ScenarioServices services, scene::Scene& scene)
  : Scenario(std::move(services))
  , shapes_(scene)
  , camera_(AddCamera(scene, "Reader",
      { .from = { 4.0F, -7.0F, 1.7F }, .at = SampleScene::kMiddle }))
  , other_camera_(AddCamera(scene, "Source",
      { .from = { -4.5F, -4.0F, 3.5F }, .at = SampleScene::kMiddle }))
{
}

auto ViewFromView::MakeViews(const ViewPort& area) const
  -> std::vector<TitledView>
{
  using vortex::CompositionView;
  constexpr auto kPicture = CompositionView::AuxOutputId { 7'001U };
  // The renderer copies no more than this, and does not scale it. So the reader
  // gets the whole picture.
  constexpr auto kPictureSize = 256.0F;
  constexpr auto kGap = 12.0F;

  auto place = PaneGrid { area, { .columns = 1U, .rows = 1U } }.At(0U);
  place.width = std::max(1.0F, place.width - kPictureSize - kGap);
  auto source_place = place;
  source_place.top_left_x += place.width + kGap;
  source_place.width = kPictureSize;
  source_place.height = kPictureSize;

  auto reader = CompositionView::ForScene(
    Services().view_id("ViewFromView.Reader"), MakeView(place), camera_);
  reader.name = "ViewFromView.Reader";
  reader.consumed_aux_outputs.push_back({
    .id = kPicture,
    .kind = CompositionView::AuxOutputKind::kColorTexture,
    .required = true,
  });

  auto source
    = CompositionView::ForScene(Services().view_id("ViewFromView.Source"),
      MakeView(source_place), other_camera_);
  source.name = "ViewFromView.Source";
  source.view_kind = CompositionView::ViewKind::kAuxiliary;
  source.produced_aux_outputs.push_back({
    .id = kPicture,
    .kind = CompositionView::AuxOutputKind::kColorTexture,
    .debug_name = "ViewFromView.Picture",
  });

  for (auto* const view : { &reader, &source }) {
    view->with_atmosphere = true;
    view->render_settings.exposure = DaylightExposure();
  }
  return {
    {
      .view = std::move(reader),
      .title = "Large view, with the picture of the small one in its corner",
    },
    { .view = std::move(source), .title = "Small view" },
  };
}

} // namespace oxygen::examples::multiview
