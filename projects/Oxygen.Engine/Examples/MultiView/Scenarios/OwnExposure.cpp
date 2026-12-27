//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

#include "MultiView/Cameras.h"
#include "MultiView/Exposures.h"
#include "MultiView/Panes.h"
#include "MultiView/SampleScene.h"
#include "MultiView/Scenario.h"
#include "MultiView/Scenarios/OwnExposure.h"
#include "MultiView/Story.h"

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/Types/ExposureTransition.h>

namespace oxygen::examples::multiview {

namespace {

  enum class Step : std::uint8_t {
    kMeasure,
    kBrighter,
    kFixed,
    kOff,
    kStartOver,
    kCut,
  };
  using enum Step;

  constexpr std::string_view kLeft = "OwnExposure.Left";
  constexpr std::string_view kRight = "OwnExposure.Right";

  // It looks down, where no sky is.
  constexpr auto kRightPose
    = CameraPose { .from = { -3.0F, -2.5F, 3.5F }, .at = SampleScene::kMiddle };

} // namespace

OwnExposure::OwnExposure(ScenarioServices services, scene::Scene& scene)
  : Scenario(std::move(services))
  , shapes_(scene)
  , camera_(AddCamera(scene, "Left",
      { .from = { 4.0F, -7.0F, 1.7F }, .at = SampleScene::kMiddle }))
  , right_camera_(AddCamera(scene, "Right", kRightPose))
  , story_({
      {
        .name = "Each view measures its own picture",
        .length = Seconds { 5.0F },
      },
      {
        .name = "The right one is two stops brighter",
        .length = Seconds { 5.0F },
      },
      { .name = "The right one is fixed at EV 13", .length = Seconds { 3.0F } },
      {
        .name = "The right one has no exposure: white is right",
        .length = Seconds { 3.0F },
      },
      {
        .name = "The right one starts over from EV 10, and adapts",
        .length = Seconds { 5.0F },
      },
      {
        .name = "The right camera jumps, and measures anew",
        .length = Seconds { 5.0F },
      },
    })
{
}

auto OwnExposure::BeginStep(const std::size_t index) -> void
{
  const auto step = static_cast<Step>(index);
  constexpr auto kSeed = 10.0F;
  constexpr auto kOtherPose = CameraPose {
    .from = { 3.0F, 2.5F, 0.5F },
    .at = SampleScene::kMiddle,
  };
  MoveCamera(right_camera_, step == kCut ? kOtherPose : kRightPose);

  const auto history = HistoryOf(Services().view_id(kRight));
  auto& renderer = Services().GetRenderer();
  auto is_accepted = true;
  if (step == kStartOver) {
    is_accepted = renderer
                    .QueueExposureTransition(history,
                      vortex::ExposureTransitionPolicy::kSeedFromEv100, kSeed)
                    .has_value();
  } else if (step == kCut || step == kMeasure) {
    is_accepted = renderer
                    .NotifyViewDiscontinuity(
                      history, vortex::ViewDiscontinuity::kCameraCut)
                    .has_value();
  }
  if (!is_accepted) {
    LOG_F(WARNING, "The renderer takes no step {} of the exposure", index);
  }
}

auto OwnExposure::MakeViews(const ViewPort& area) const
  -> std::vector<TitledView>
{
  using vortex::CompositionView;
  const auto panes = PaneGrid { area, { .columns = 2U, .rows = 1U } };
  auto left = CompositionView::ForScene(
    Services().view_id(kLeft), MakeView(panes.At(0U)), camera_);
  left.name = kLeft;
  left.with_atmosphere = true;
  left.render_settings.exposure = AutoExposure();

  auto exposure = AutoExposure();
  switch (static_cast<Step>(story_.Current())) {
  case kBrighter:
    exposure.compensation_ev = 2.0F;
    break;
  case kFixed:
    exposure = FixedExposure(13.0F);
    break;
  case kOff:
    exposure.enabled = false;
    break;
  case kStartOver:
    exposure = AutoExposure(2.0F); // slow enough to watch
    break;
  default:
    break;
  }
  auto right = CompositionView::ForScene(
    Services().view_id(kRight), MakeView(panes.At(1U)), right_camera_);
  right.name = kRight;
  right.with_atmosphere = true;
  right.render_settings.exposure = std::move(exposure);
  return {
    { .view = std::move(left), .title = "Left: must not change" },
    { .view = std::move(right), .title = "Right: changes" },
  };
}

} // namespace oxygen::examples::multiview
