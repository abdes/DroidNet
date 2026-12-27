//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cmath>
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
#include "MultiView/Scenarios/ViewLifetime.h"
#include "MultiView/Story.h"
#include <glm/ext/vector_float2.hpp>

#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/CompositionView.h>

namespace oxygen::examples::multiview {

namespace {

  enum class Step : std::uint8_t {
    kRest,
    kOtherOrder,
    kNarrow,
    kCut,
    kHidden,
    kShownAgain,
    kGone,
    kMadeAnew,
  };
  using enum Step;

  constexpr std::string_view kLarge = "ViewLifetime.Large";

} // namespace

ViewLifetime::ViewLifetime(ScenarioServices services, scene::Scene& scene)
  : Scenario(std::move(services))
  , shapes_(scene)
  , camera_(AddCamera(scene, "Large",
      { .from = { 4.0F, -7.0F, 1.7F }, .at = SampleScene::kMiddle }))
  , small_camera_(AddCamera(scene, "Small",
      { .from = { -3.0F, -2.5F, 3.5F }, .at = SampleScene::kMiddle }))
  , story_({
      { .name = "Both rest", .length = Seconds { 4.0F } },
      {
        .name = "They are drawn in the other order: nothing changes",
        .length = Seconds { 3.0F },
      },
      { .name = "The small one gets narrow", .length = Seconds { 3.0F } },
      {
        .name = "Only the middle of the small one is drawn",
        .length = Seconds { 3.0F },
      },
      { .name = "The small one is hidden", .length = Seconds { 2.0F } },
      {
        .name = "It is back, at once as bright as before",
        .length = Seconds { 3.0F },
      },
      { .name = "It is gone for good", .length = Seconds { 2.0F } },
      {
        .name = "Another one takes its place, and measures anew",
        .length = Seconds { 4.0F },
      },
    })
{
}

auto ViewLifetime::SmallName() const -> std::string_view
{
  return is_other_small_ ? "ViewLifetime.OtherSmall" : "ViewLifetime.Small";
}

auto ViewLifetime::BeginStep(const std::size_t index) -> void
{
  const auto step = static_cast<Step>(index);
  if (step == kMadeAnew) {
    is_other_small_ = !is_other_small_;
  }
}

auto ViewLifetime::KeepsHistoryOf(const ViewId view) const -> bool
{
  return static_cast<Step>(story_.Current()) == kHidden
    && view == Services().view_id(SmallName());
}

auto ViewLifetime::MakeViews(const ViewPort& area) const
  -> std::vector<TitledView>
{
  using vortex::CompositionView;
  constexpr auto kMargin = 40.0F;
  constexpr auto kCutOff = 96;
  const auto step = static_cast<Step>(story_.Current());

  auto large = CompositionView::ForScene(
    Services().view_id(kLarge), MakeView(area), camera_);
  large.name = kLarge;
  large.with_atmosphere = true;
  large.render_settings.exposure = AutoExposure();
  auto views = std::vector<TitledView> {};
  views.push_back({ .view = std::move(large), .title = "" });
  if (step == kHidden || step == kGone) {
    return views;
  }

  // The cut view has a size of its own: around the cut, a view keeps what was
  // drawn there before.
  auto part = glm::vec2 { 0.45F, 0.45F };
  if (step == kNarrow) {
    part = { 0.3F, 0.6F };
  } else if (step == kCut) {
    part = { 0.3F, 0.5F };
  }
  const auto width = std::floor(area.width * part.x);
  auto place = MakeView({
    .top_left_x = area.top_left_x + area.width - width - kMargin,
    .top_left_y = area.top_left_y + kMargin,
    .width = width,
    .height = std::floor(area.height * part.y),
  });
  if (step == kCut) {
    place.scissor.left += kCutOff;
    place.scissor.top += kCutOff;
    place.scissor.right -= kCutOff;
    place.scissor.bottom -= kCutOff;
  }
  auto small = CompositionView::ForPip(Services().view_id(SmallName()),
    CompositionView::ZOrder { CompositionView::kZOrderScene.get() + 1 }, place,
    small_camera_);
  small.name = SmallName();
  small.with_atmosphere = true;
  small.render_settings.exposure = AutoExposure();
  views.push_back({ .view = std::move(small), .title = "The small one" });
  if (step == kOtherOrder) {
    std::ranges::reverse(views);
  }
  return views;
}

} // namespace oxygen::examples::multiview
