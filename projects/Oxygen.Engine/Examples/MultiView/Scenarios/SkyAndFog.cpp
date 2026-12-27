//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "MultiView/Cameras.h"
#include "MultiView/Exposures.h"
#include "MultiView/Panes.h"
#include "MultiView/SampleScene.h"
#include "MultiView/Scenario.h"
#include "MultiView/Scenarios/SkyAndFog.h"
#include "MultiView/Story.h"
#include "MultiView/Weather.h"

#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/CompositionView.h>

namespace oxygen::examples::multiview {

namespace {

  enum class Step : std::uint8_t { kClear, kFog, kPatch };
  using enum Step;

} // namespace

SkyAndFog::SkyAndFog(ScenarioServices services, scene::Scene& scene)
  : Scenario(std::move(services))
  , shapes_(scene)
  , camera_(AddCamera(scene, "Front",
      { .from = { 4.0F, -7.0F, 1.7F }, .at = SampleScene::kMiddle }))
  , right_camera_(AddCamera(scene, "Side",
      { .from = { -5.0F, -4.0F, 1.5F }, .at = SampleScene::kMiddle }))
  , story_({
      { .name = "Clear air", .length = Seconds { 5.0F } },
      {
        .name = "Fog: what is far away fades smoothly",
        .length = Seconds { 8.0F },
      },
      {
        .name = "A patch of fog around the sphere",
        .length = Seconds { 8.0F },
      },
    })
{
  shapes_.MixMaterials();
  LetLocalFogBeginNearby(*Services().engine);
}

auto SkyAndFog::BeginStep(const std::size_t index) -> void
{
  const auto step = static_cast<Step>(index);
  shapes_.GetWeather().Set({
    .height_fog = step == kFog,
    .volumetric_fog = step == kFog,
    .local_fog = step == kPatch,
  });
}

auto SkyAndFog::MakeViews(const ViewPort& area) const -> std::vector<TitledView>
{
  using vortex::CompositionView;
  const auto panes = PaneGrid { area, { .columns = 2U, .rows = 1U } };
  auto views = std::vector<TitledView> {};
  const auto add = [&](const std::string_view name, std::string title,
                     const scene::SceneNode& camera) -> void {
    auto view = CompositionView::ForScene(
      Services().view_id(name), MakeView(panes.At(views.size())), camera);
    view.name = name;
    shapes_.GetWeather().DrawIn(view);
    view.render_settings.exposure = DaylightExposure();
    views.push_back({ .view = std::move(view), .title = std::move(title) });
  };
  add("SkyAndFog.Front", "From the front", camera_);
  add("SkyAndFog.Side", "From the side", right_camera_);
  return views;
}

} // namespace oxygen::examples::multiview
