//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "MultiView/Weather.h"
#include <glm/ext/vector_float3.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Console/CVar.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Console/StartupPlan.h>
#include <Oxygen/Core/Transforms/NodeFrame.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Scene/Environment/EnvironmentInterfaces.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/CompositionView.h>

namespace oxygen::examples::multiview {

Weather::Weather(scene::Scene& scene, const glm::vec3& local_fog_at)
  : scene_(&scene)
  , local_fog_(scene.CreateNode("Local fog"))
{
  local_fog_.GetTransform().SetLocalPosition(local_fog_at);
  local_fog_.GetTransform().SetLocalScale({ 0.45F, 0.45F, 0.3F });
  AddSun();
  Set({});
}

auto Weather::AddSun() -> void
{
  auto sun = scene_->CreateNode("Sun");
  CHECK_F(sun.GetLight<scene::DirectionalLight>().Attach({
    .common = {
      .casts_shadows = true,
    },
    .intensity_lux = 110'000.0F,
    .atmosphere_light_slot = scene::AtmosphereLightSlot::kPrimary,
  }));
  sun.GetTransform().SetLocalRotation(
    transforms::LookRotation({ .forward = { 0.0F, 0.5F, -1.0F } }));

  auto sky_light = scene_->GetSkyLight();
  sky_light.Ensure();
  sky_light.SetEnabled(true);
  sky_light.SetDiffuseIntensity(1.0F);
  sky_light.SetSpecularIntensity(0.0F);
  sky_light.SetVolumetricScatteringIntensity(1.0F);
}

auto Weather::AddSuns() -> void
{
  auto second = scene_->CreateNode("Second sun");
  CHECK_F(second.GetLight<scene::DirectionalLight>().Attach({
    .common = {
      .color_rgb = { 0.3F, 0.6F, 1.0F },
      .casts_shadows = true,
      .shadow = { .resolution_hint = scene::ShadowResolutionHint::kLow },
    },
    .intensity_lux = 30'000.0F,
    .atmosphere_light_slot = scene::AtmosphereLightSlot::kSecondary,
    .cascaded_shadows = { .cascade_count = 3U },
  }));
  second.GetTransform().SetLocalRotation(
    transforms::LookRotation({ .forward = { 0.8F, -0.4F, -1.0F } }));

  auto fill = scene_->CreateNode("Fill light");
  CHECK_F(fill.GetLight<scene::DirectionalLight>().Attach({
    .common = {
      .color_rgb = { 1.0F, 0.4F, 0.25F },
    },
    .intensity_lux = 12'000.0F,
    .atmosphere_light_slot = scene::AtmosphereLightSlot::kNone,
  }));
  fill.GetTransform().SetLocalRotation(
    transforms::LookRotation({ .forward = { -0.7F, 0.3F, -1.0F } }));
}

auto Weather::Set(const Air& air) -> void
{
  air_ = air;

  auto atmosphere = scene_->GetSkyAtmosphere();
  atmosphere.Ensure();
  atmosphere.SetEnabled(true);
  atmosphere.SetAerialPerspectiveStartDepthMeters(0.0F);
  atmosphere.SetAerialScatteringStrength(air.thick_haze ? 8.0F : 1.0F);

  auto fog = scene_->GetFog();
  fog.Ensure();
  fog.SetEnabled(air.height_fog || air.volumetric_fog);
  fog.SetEnableHeightFog(air.height_fog);
  fog.SetEnableVolumetricFog(air.volumetric_fog);
  fog.SetExtinctionSigmaTPerMeter(0.06F);
  fog.SetHeightFalloffPerMeter(0.12F);
  fog.SetHeightOffsetMeters(0.0F);
  fog.SetStartDistanceMeters(0.0F);
  fog.SetFogInscatteringLuminance({ 300.0F, 450.0F, 650.0F });
  fog.SetVolumetricFogAlbedo({ 0.4F, 0.5F, 0.6F });
  fog.SetVolumetricFogEmissive({ 0.0F, 0.0F, 0.0F });
  fog.SetVolumetricFogDistance(40.0F);
  fog.SetVolumetricFogStartDistance(0.0F);
  fog.SetVolumetricFogNearFadeInDistance(1.0F);
  fog.SetVolumetricFogScatteringDistribution(0.1F);

  CHECK_F(local_fog_.GetLocalFog().Replace({
    .enabled = air.local_fog,
    .radial_fog_extinction = 0.9F,
    .height_fog_extinction = 0.45F,
    .height_fog_falloff = 0.5F,
    .height_fog_offset = -0.5F,
    .fog_phase_g = 0.1F,
    .fog_albedo = { 0.45F, 0.6F, 0.8F },
  }));
}

auto Weather::DrawIn(vortex::CompositionView& view) const -> void
{
  view.with_atmosphere = true;
  view.with_height_fog = air_.height_fog || air_.volumetric_fog;
  view.with_local_fog = air_.local_fog;
}

auto LetLocalFogBeginNearby(AsyncEngine& engine) -> void
{
  auto plan = console::ConsoleStartupPlan {};
  plan
    .Set("vtx.local_fog.global_start_distance_m", 0.1,
      console::CVarValueOrigin::kAppForced)
    .Set("vtx.local_fog.enable", true, console::CVarValueOrigin::kAppForced)
    .Set("vtx.local_fog.render_during_height_fog_pass", true,
      console::CVarValueOrigin::kAppForced);
  engine.GetConsole().ApplyStartupPlan(plan);
}

} // namespace oxygen::examples::multiview
