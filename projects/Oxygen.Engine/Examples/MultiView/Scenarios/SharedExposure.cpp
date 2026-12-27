//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

#include "MultiView/Cameras.h"
#include "MultiView/Exposures.h"
#include "MultiView/Panes.h"
#include "MultiView/SampleScene.h"
#include "MultiView/Scenario.h"
#include "MultiView/Scenarios/SharedExposure.h"
#include "MultiView/Story.h"

#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/CompositionView.h>

namespace oxygen::examples::multiview {

namespace {

  enum class Step : std::uint8_t { kBorrow, kOwnerIsBrighter, kOwnerIsGone };
  using enum Step;

  constexpr std::string_view kOwner = "SharedExposure.Owner";
  constexpr std::string_view kBorrower = "SharedExposure.Borrower";

} // namespace

SharedExposure::SharedExposure(ScenarioServices services, scene::Scene& scene)
  : Scenario(std::move(services))
  , shapes_(scene)
  , camera_(AddCamera(scene, "Owner",
      { .from = { 4.0F, -7.0F, 1.7F }, .at = SampleScene::kMiddle }))
  , right_camera_(AddCamera(scene, "Borrower",
      { .from = { -3.0F, -2.5F, 3.5F }, .at = SampleScene::kMiddle }))
  , story_({
      {
        .name = "The right view borrows the exposure of the left one",
        .length = Seconds { 5.0F },
      },
      {
        .name = "The left one gets a stop brighter, and so does the right one",
        .length = Seconds { 5.0F },
      },
      {
        .name = "The left one is gone: the right one stays as bright, and then "
                "adapts by itself",
        .length = Seconds { 6.0F },
      },
    })
{
}

auto SharedExposure::MakeViews(const ViewPort& area) const
  -> std::vector<TitledView>
{
  using vortex::CompositionView;
  const auto panes = PaneGrid { area, { .columns = 2U, .rows = 1U } };
  const auto owner_id = Services().view_id(kOwner);
  const auto step = static_cast<Step>(story_.Current());
  const auto has_owner = step != kOwnerIsGone;

  auto borrower = CompositionView::ForScene(
    Services().view_id(kBorrower), MakeView(panes.At(1U)), right_camera_);
  borrower.name = kBorrower;
  borrower.with_atmosphere = true;
  // It only adapts by itself when nobody lends it an exposure: slow enough to
  // watch.
  borrower.render_settings.exposure = AutoExposure(1.0F);

  auto views = std::vector<TitledView> {};
  if (has_owner) {
    borrower.exposure_source_view_id = owner_id;
    auto exposure = AutoExposure();
    exposure.compensation_ev = step == kOwnerIsBrighter ? 1.0F : 0.0F;
    auto owner
      = CompositionView::ForScene(owner_id, MakeView(panes.At(0U)), camera_);
    owner.name = kOwner;
    owner.with_atmosphere = true;
    owner.render_settings.exposure = std::move(exposure);
    views.push_back({ .view = std::move(owner), .title = "It measures" });
  }
  views.push_back({
    .view = std::move(borrower),
    .title = has_owner ? "It borrows" : "It measures by itself",
  });
  return views;
}

} // namespace oxygen::examples::multiview
