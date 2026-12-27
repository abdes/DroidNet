//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "MultiView/Cameras.h"
#include "MultiView/Exposures.h"
#include "MultiView/Panes.h"
#include "MultiView/Scenario.h"
#include "MultiView/Scenarios/LocalShadows.h"
#include "MultiView/Shapes.h"
#include "MultiView/Story.h"
#include <fmt/format.h>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/gtc/constants.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Transforms/NodeFrame.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/ProceduralMeshes.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Graphics/Common/Types/Color.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/RenderablePolicies.h>
#include <Oxygen/SceneSync/RuntimeMotionProducerModule.h>
#include <Oxygen/Vortex/CompositionView.h>

namespace oxygen::examples::multiview {

namespace {

  struct Pane {
    std::string_view name;
    std::string_view title;
    glm::vec3 from { 0.0F }; //!< Where its camera is.
  };

  constexpr auto kFar = std::size_t { 3U };
  // The first two are equally far away, and so can share shadow maps.
  constexpr auto kPanes = std::array {
    Pane {
      .name = "LocalShadows.Front",
      .title = "Front",
      .from = { 0.0F, -17.0F, 11.0F },
    },
    Pane {
      .name = "LocalShadows.Back",
      .title = "Back, just as near",
      .from = { 0.0F, 24.0F, 11.0F },
    },
    Pane {
      .name = "LocalShadows.Above",
      .title = "Above",
      .from = { 0.0F, 3.5F, 21.0F },
    },
    Pane {
      .name = "LocalShadows.Far",
      .title = "Far: smaller shadow maps, coarser LOD, away for 2 s in "
               "every 12 s",
      .from = { 0.0F, -34.0F, 24.0F },
    },
  };
  constexpr auto kPaneShape = PaneGrid::Shape { .columns = 2U, .rows = 2U };

  constexpr auto kBoothsInRow = std::size_t { 5U };
  constexpr auto kLightOffset = glm::vec3 { -1.2F, 0.0F, 3.0F };
  constexpr auto kHalfCrate = glm::vec3 { 0.0F, 0.0F, 0.5F };

  //! How often something has happened that happens once in each period.
  auto CountBeats(const Seconds time, const Seconds period) -> std::uint64_t
  {
    return static_cast<std::uint64_t>(time / period);
  }

} // namespace

LocalShadows::LocalShadows(ScenarioServices services, scene::Scene& scene)
  : Scenario(std::move(services))
  , scene_(&scene)
{
  constexpr auto kNames = std::array<std::string_view, kBoothCount> {
    "Nothing moves",
    "Leaves the light",
    "Turns",
    "Light moves",
    "Moves in the dark",
    "Jumps away",
    "Jumps here",
    "LOD of the view",
    "Casts now and then",
    "Vertices move",
  };
  constexpr auto kBoothDistance = 6.0F;
  constexpr auto kRowDistance = 7.0F;
  for (auto i = std::size_t { 0U }; i < kBoothCount; ++i) {
    const auto column = i % kBoothsInRow;
    const auto row = i / kBoothsInRow;
    auto& booth = booths_.at(i);
    booth.name = kNames.at(i);
    booth.ground = {
      (static_cast<float>(column) - 2.0F) * kBoothDistance,
      static_cast<float>(row) * kRowDistance,
      0.0F,
    };
  }
  AddLights(scene);
  AddShapes(scene);
  for (auto i = std::size_t { 0U }; i < kPaneCount; ++i) {
    const auto& pane = kPanes.at(i);
    cameras_.at(i) = AddCamera(
      scene, pane.name, { .from = pane.from, .at = { 0.0F, 3.5F, 0.0F } });
  }
}

//! Point lights are yellow and spot lights are blue, in turns. A dim light from
//! above lets one see the rest, and casts no shadow.
auto LocalShadows::At(const BoothIndex booth) -> Booth&
{
  return booths_.at(std::to_underlying(booth));
}

auto LocalShadows::AddLights(scene::Scene& scene) -> void
{
  auto dim = scene.CreateNode("Dim light");
  CHECK_F(dim.GetLight<scene::DirectionalLight>().Attach({
    .intensity_lux = 4.0F,
  }));
  dim.GetTransform().SetLocalRotation(
    transforms::LookRotation({ .forward = { 0.3F, 0.5F, -1.0F } }));

  constexpr auto kRange = 4.5F;
  for (auto i = std::size_t { 0U }; i < kBoothCount; ++i) {
    auto& booth = booths_.at(i);
    booth.light = scene.CreateNode("Light: " + std::string { booth.name });
    const auto is_spot = i % 2U == 1U;
    if (is_spot) {
      CHECK_F(booth.light.GetLight<scene::SpotLight>().Attach({
        .common = {
          .color_rgb = { 0.6F, 0.8F, 1.0F },
          .casts_shadows = true,
        },
        .range = kRange,
        .inner_cone_angle_radians = 0.6F,
        .outer_cone_angle_radians = 0.8F,
        .luminous_flux_lm = 700.0F,
      }));
    } else {
      CHECK_F(booth.light.GetLight<scene::PointLight>().Attach({
        .common = {
          .color_rgb = { 1.0F, 0.85F, 0.6F },
          .casts_shadows = true,
          // Without it, a surface that the light grazes shadows itself.
          .shadow = { .bias = 0.5F },
        },
        .range = kRange,
        .luminous_flux_lm = 4000.0F,
      }));
    }
    booth.light.GetTransform().SetLocalPosition(booth.ground + kLightOffset);
    booth.light.GetTransform().SetLocalRotation(
      transforms::LookRotation({ .forward = -kLightOffset }));
  }
}

auto LocalShadows::AddShapes(scene::Scene& scene) -> void
{
  using enum BoothIndex;
  const auto gray
    = MakeSolidColorMaterial("BoothGround", { 0.5F, 0.5F, 0.5F, 1.0F });
  const auto red
    = MakeSolidColorMaterial("Crate", { 0.8F, 0.35F, 0.25F, 1.0F });

  auto ground = scene.CreateNode("Ground");
  ground.GetRenderable().SetGeometry(
    MakeGeometry("BoothGround", { data::MakeCubeMeshAsset() }, gray));
  ground.GetTransform().SetLocalScale({ 40.0F, 30.0F, 0.1F });
  ground.GetTransform().SetLocalPosition({ 0.0F, 3.0F, -0.05F });

  const auto crate = MakeGeometry("Crate", { data::MakeCubeMeshAsset() }, red);
  for (auto i = std::size_t { 0U }; i < kBoothCount; ++i) {
    auto& booth = booths_.at(i);
    if (static_cast<BoothIndex>(i) == kJumpsHere) {
      continue;
    }
    booth.shape = scene.CreateNode(std::string { booth.name });
    booth.shape.GetRenderable().SetGeometry(crate);
    booth.shape.GetTransform().SetLocalPosition(booth.ground + kHalfCrate);
  }

  // Nobody would make such LODs. Here they tell whose shadow it is.
  auto two_faced = At(kLods).shape.GetRenderable();
  two_faced.SetGeometry(MakeGeometry("SphereOrCube",
    { data::MakeSphereMeshAsset(32U, 32U), data::MakeCubeMeshAsset() }, red));
  // In radii of the shape: 34 m, between the far pane and the others.
  two_faced.SetLodPolicyOverride(
    scene::DistancePolicy { .thresholds = { 39.0F } });
}

auto LocalShadows::Animate(const Seconds step) -> void
{
  using enum BoothIndex;
  constexpr auto kBeat = Seconds { 2.0F };
  const auto last_beat = CountBeats(time_, kBeat);
  time_ += step;
  const auto beat = CountBeats(time_, kBeat);
  const auto time = time_.count();
  const auto shape_at
    = [this](const BoothIndex booth) -> scene::SceneNode::Transform {
    return At(booth).shape.GetTransform();
  };

  // It goes towards the front pane and comes back.
  constexpr auto kWay = 2.5F;
  shape_at(kComesAndGoes)
    .SetLocalPosition(At(kComesAndGoes).ground + kHalfCrate
      + glm::vec3 { 0.0F, kWay * (std::cos(time * 0.8F) - 1.0F), 0.0F });
  shape_at(kTurns).SetLocalRotation(glm::angleAxis(time, space::move::Up));

  // It looks at the crate all the time.
  auto& moving_light = At(kLightMoves);
  const auto light_offset
    = kLightOffset + glm::vec3 { 1.2F + std::sin(time), std::cos(time), 0.0F };
  moving_light.light.GetTransform().SetLocalPosition(
    moving_light.ground + light_offset);
  moving_light.light.GetTransform().SetLocalRotation(
    transforms::LookRotation({ .forward = -light_offset }));

  Bend();

  if (beat == last_beat) {
    return;
  }
  const auto is_odd = beat % 2U == 1U;

  // While its light is out, the crate goes to the next corner.
  auto& dark = At(kLightGoesOut);
  CHECK_F(dark.light.GetLight<scene::PointLight>().SetAffectsWorld(!is_odd));
  if (is_odd) {
    const auto corners = beat / 2U;
    const auto corner = glm::half_pi<float>() * static_cast<float>(corners);
    dark.shape.GetTransform().SetLocalPosition(dark.ground + kHalfCrate
      + glm::vec3 { std::cos(corner), std::sin(corner), 0.0F });
  }

  const auto& jump_target = At(is_odd ? kJumpsHere : kJumpsAway);
  shape_at(kJumpsAway)
    .Teleport(
      jump_target.ground + kHalfCrate, glm::angleAxis(0.0F, space::move::Up));

  auto flags = At(kShadowGoesOut).shape.GetFlags();
  CHECK_F(flags.SetLocalValue(scene::SceneNodeFlags::kCastsShadows, !is_odd));
}

//! The node stays where it is. Only the material moves the vertices.
auto LocalShadows::Bend() -> void
{
  using enum BoothIndex;
  const auto motion
    = Services().engine->GetModule<scenesync::RuntimeMotionProducerModule>();
  CHECK_F(motion.has_value(), "Nothing moves the vertices of materials");
  constexpr auto kReach = 1.0F;
  auto shape = At(kBends).shape;
  motion->get().UpsertMaterialMotionInput(scene_,
    {
      .key = {
        .node_handle = shape.GetHandle(),
        .geometry_asset_key
        = shape.GetRenderable().GetGeometry()->GetAssetKey(),
        .lod_index = data::LodIndex { 0U },
        .submesh_index = data::SubmeshIndex { 0U },
      },
      .contract_hash = 1U,
      .has_runtime_wpo_input = true,
      .capabilities = { .uses_world_position_offset = true },
      .wpo_parameter_block0
      = { kReach * std::sin(time_.count() * 1.5F), 0.0F, 0.0F, 0.0F },
    });
}

auto LocalShadows::IsDrawn(const std::size_t pane) const -> bool
{
  constexpr auto kPeriod = Seconds { 12.0F };
  constexpr auto kAway = Seconds { 2.0F };
  const auto in_period
    = time_ - (static_cast<float>(CountBeats(time_, kPeriod)) * kPeriod);
  return pane != kFar || in_period < kPeriod - kAway;
}

auto LocalShadows::MakeViews(const ViewPort& area) const
  -> std::vector<TitledView>
{
  const auto panes = PaneGrid { area, kPaneShape };
  auto views = std::vector<TitledView> {};
  for (auto i = std::size_t { 0U }; i < kPaneCount; ++i) {
    if (!IsDrawn(i)) {
      continue;
    }
    const auto& pane = kPanes.at(i);
    auto view = vortex::CompositionView::ForScene(
      Services().view_id(pane.name), MakeView(panes.At(i)), cameras_.at(i));
    view.name = pane.name;
    view.clear_color = graphics::Color { 0.02F, 0.02F, 0.03F, 1.0F };
    view.render_settings.exposure = FixedExposure(4.0F);
    views.push_back({
      .view = std::move(view),
      .title = std::string { pane.title },
    });
  }
  return views;
}

auto LocalShadows::DrawLabels(const ViewPort& area) const -> void
{
  constexpr auto kOverTheShape = glm::vec3 { 0.0F, 0.0F, 1.7F };
  const auto panes = PaneGrid { area, kPaneShape };
  for (auto i = std::size_t { 0U }; i < kPaneCount; ++i) {
    if (!IsDrawn(i)) {
      continue;
    }
    // The front pane names them, so that the others stay clear.
    for (auto number = std::size_t { 0U }; const auto& booth : booths_) {
      ++number;
      if (const auto place = FindOnScreen(
            cameras_.at(i), panes.At(i), booth.ground + kOverTheShape)) {
        DrawLabel(panes.At(i), *place,
          i == 0U ? fmt::format("{} {}", number, booth.name)
                  : std::to_string(number));
      }
    }
  }
}

} // namespace oxygen::examples::multiview
