//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "MultiView/Cameras.h"
#include "MultiView/Exposures.h"
#include "MultiView/Panes.h"
#include "MultiView/Scenario.h"
#include "MultiView/Scenarios/FogOnEachPath.h"
#include "MultiView/Shapes.h"
#include "MultiView/Story.h"
#include "MultiView/Weather.h"
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Data/ProceduralMeshes.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/SceneRenderer/ShadingMode.h>

namespace oxygen::examples::multiview {

namespace {

  constexpr auto kEye = glm::vec3 { 0.0F, 0.0F, 1.7F };

  struct Card {
    std::string_view title;
    float distance { 0.0F }; //!< In meters.
    float sideways { 0.0F }; //!< For each meter of the distance.
  };
  constexpr auto kCards = std::array {
    Card { .title = "5 m", .distance = 5.0F, .sideways = -0.22F },
    Card { .title = "35 m", .distance = 35.0F, .sideways = 0.0F },
    Card { .title = "2 km", .distance = 2'000.0F, .sideways = 0.22F },
  };
  constexpr auto kPaneShape = PaneGrid::Shape { .columns = 2U, .rows = 1U };
  constexpr auto kSize = 0.18F; // for each meter of the distance
  constexpr auto kUpwards = 0.06F;

  struct Weathers {
    std::string_view name;
    Air air;
  };
  constexpr auto kWeathers = std::array {
    Weathers { .name = "Clear air", .air = {} },
    Weathers {
      .name = "Thick haze of the atmosphere",
      .air = { .thick_haze = true },
    },
    Weathers { .name = "Height fog", .air = { .height_fog = true } },
    Weathers {
      .name = "Height fog with volumetric fog",
      .air = { .height_fog = true, .volumetric_fog = true },
    },
    Weathers {
      .name = "Local fog, before the card in the middle",
      .air = { .local_fog = true },
    },
    Weathers {
      .name = "All of it",
      .air = {
        .thick_haze = true,
        .height_fog = true,
        .volumetric_fog = true,
        .local_fog = true,
      },
    },
  };

  auto MakeSteps() -> std::vector<Story::Step>
  {
    constexpr auto kLength = Seconds { 6.0F };
    auto steps = std::vector<Story::Step> {};
    for (const auto& weather : kWeathers) {
      steps.push_back({ .name = weather.name, .length = kLength });
    }
    return steps;
  }

} // namespace

FogOnEachPath::FogOnEachPath(ScenarioServices services, scene::Scene& scene)
  : Scenario(std::move(services))
  , weather_(scene, { 0.0F, 10.0F, 2.0F })
  , camera_(AddCamera(scene, "Camera",
      { .from = kEye, .at = kEye + glm::vec3 { 0.0F, 1.0F, 0.0F } }))
  , story_(MakeSteps())
{
  LetLocalFogBeginNearby(*Services().engine);
  AddCards(scene);
}

/*!
 They shine by themselves, so no light and no shadow tells them apart. The two
 halves of a card are at the same height and distance, and touch.
*/
auto FogOnEachPath::AddCards(scene::Scene& scene) -> void
{
  constexpr auto kGlow = 20'000.0F;
  constexpr auto kColor = glm::vec4 { 0.9F, 0.45F, 0.2F, 1.0F };
  const auto make_half
    = [&](const char* const name, const data::MaterialDomain domain) -> auto {
    return MakeGeometry(name, { data::MakeQuadMeshAsset(0.5F, 1.0F) },
      MakeSolidColorMaterial(name, kColor, domain, true, kGlow));
  };
  const auto opaque = make_half("OpaqueCard", data::MaterialDomain::kOpaque);
  const auto translucent
    = make_half("TranslucentCard", data::MaterialDomain::kAlphaBlended);

  for (const auto& card : kCards) {
    const auto middle
      = kEye + (card.distance * glm::vec3 { card.sideways, 1.0F, kUpwards });
    // They grow with the distance, and so are equally large in the picture.
    const auto size = kSize * card.distance;
    const auto add = [&](const std::shared_ptr<const data::GeometryAsset>& half,
                       const float sideways) -> void {
      auto node = scene.CreateNode("Half of a card");
      node.GetRenderable().SetGeometry(half);
      node.GetTransform().SetLocalPosition(
        middle + glm::vec3 { sideways * size, 0.0F, 0.0F });
      node.GetTransform().SetLocalScale(glm::vec3 { size });
      auto flags = node.GetFlags();
      CHECK_F(flags.SetLocalValue(scene::SceneNodeFlags::kCastsShadows, false));
    };
    add(opaque, -0.25F);
    add(translucent, 0.25F);
  }
}

auto FogOnEachPath::BeginStep(const std::size_t step) -> void
{
  weather_.Set(kWeathers.at(step).air);
}

auto FogOnEachPath::MakeViews(const ViewPort& area) const
  -> std::vector<TitledView>
{
  using vortex::CompositionView;
  const auto panes = PaneGrid { area, kPaneShape };
  auto views = std::vector<TitledView> {};
  const auto add = [&](const std::string_view name, std::string title,
                     const vortex::ShadingMode mode) -> void {
    auto view = CompositionView::ForScene(
      Services().view_id(name), MakeView(panes.At(views.size())), camera_);
    view.name = name;
    view.shading_mode = mode;
    view.render_settings.exposure = DaylightExposure();
    weather_.DrawIn(view);
    views.push_back({ .view = std::move(view), .title = std::move(title) });
  };
  add("FogOnEachPath.Deferred", "Deferred: opaque left, translucent right",
    vortex::ShadingMode::kDeferred);
  add("FogOnEachPath.Forward", "Forward: the same cards",
    vortex::ShadingMode::kForward);
  return views;
}

auto FogOnEachPath::DrawLabels(const ViewPort& area) const -> void
{
  const auto panes = PaneGrid { area, kPaneShape };
  for (const auto pane : { panes.At(0U), panes.At(1U) }) {
    for (const auto& card : kCards) {
      const auto below = kEye
        + (card.distance
          * glm::vec3 { card.sideways, 1.0F, kUpwards - (kSize * 0.6F) });
      if (const auto place = FindOnScreen(camera_, pane, below)) {
        DrawLabel(pane, *place, card.title);
      }
    }
  }
}

} // namespace oxygen::examples::multiview
