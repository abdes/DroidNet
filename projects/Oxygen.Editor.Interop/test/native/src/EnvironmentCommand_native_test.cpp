//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "pch.h"

#pragma unmanaged

#include <Commands/AttachCameraCommand.h>
#include <Commands/AttachLightCommand.h>
#include <Commands/DirectionalLightPropertyApplier.h>
#include <Commands/PerspectiveCameraPropertyApplier.h>
#include <Commands/PropertyApplierRegistry.h>
#include <Commands/SetPropertiesCommand.h>
#include <Commands/LocalFogVolumeCommands.h>
#include <Commands/LocalFogVolumePropertyApplier.h>
#include <Commands/NodePropertyApplier.h>
#include <Commands/OrthographicCameraPropertyApplier.h>
#include <Commands/ObserveEnvironmentCommand.h>
#include <Commands/SetEnvironmentCommand.h>
#include <EditorModule/EditorCommand.h>
#include <Oxygen/Scene/Environment/EnvironmentInterfaces.h>
#include <Oxygen/Vortex/Environment/SceneBackground.h>

using namespace oxygen::interop::module;

namespace {

struct NativeStatus {
  bool succeeded = true;
  const char* error_message = "";
};

struct EnvironmentSnapshot {
  NativeStatus status {};

  bool environment_exists = false;

  bool sky_exists = false;
  bool sky_enabled = false;
  bool sky_sun_disk_enabled = false;
  bool sky_render_in_main_pass = false;
  int sky_transform_mode = -1;
  float sky_planet_radius_m = 0.0F;
  float sky_atmosphere_height_m = 0.0F;
  float sky_ground_albedo_y = 0.0F;
  float sky_rayleigh_scale_height_m = 0.0F;
  float sky_mie_scale_height_m = 0.0F;
  float sky_mie_anisotropy = 0.0F;
  float sky_luminance_factor_x = 0.0F;
  float sky_aerial_luminance_factor_x = 0.0F;
  float sky_aerial_distance_scale = 0.0F;
  float sky_aerial_scattering_strength = 0.0F;
  float sky_aerial_start_depth_m = 0.0F;
  float sky_height_fog_contribution = 0.0F;
  float sky_trace_sample_count_scale = 0.0F;
  float sky_min_light_elevation_deg = 0.0F;

  bool sky_light_exists = false;
  bool sky_light_enabled = false;
  bool sky_light_affects_reflections = false;

  bool post_exists = false;
  int tone_mapper = -1;
  int exposure_mode = -1;
  bool exposure_enabled = false;
  float exposure_compensation_ev = 0.0F;
  float exposure_key = 0.0F;
  float manual_exposure_ev = 0.0F;
  float auto_exposure_min_ev = 0.0F;
  float auto_exposure_max_ev = 0.0F;
  float auto_exposure_speed_up = 0.0F;
  float auto_exposure_speed_down = 0.0F;
  int auto_exposure_metering_mode = -1;
  float auto_exposure_low_percentile = 0.0F;
  float auto_exposure_high_percentile = 0.0F;
  float auto_exposure_min_log_luminance = 0.0F;
  float auto_exposure_log_luminance_range = 0.0F;
  float auto_exposure_target_luminance = 0.0F;
  float auto_exposure_spot_meter_radius = 0.0F;
  float auto_exposure_black_influence = 0.0F;
  float auto_exposure_transition_distance_ev = 0.0F;
  bool exposure_curve_preserved = false;
  float bloom_intensity = 0.0F;
  float bloom_threshold = 0.0F;
  float saturation = 0.0F;
  float contrast = 0.0F;
  float vignette_intensity = 0.0F;
  float display_gamma = 0.0F;

  bool fog_exists = false;
  bool fog_enabled = true;
};

struct ExistingAtmosphereSnapshot {
  NativeStatus status {};

  bool disabled_enabled_value = true;
  float disabled_planet_radius_m = 0.0F;
  bool reenabled_value = false;
  float reenabled_atmosphere_height_m = 0.0F;
  float reenabled_aerial_start_depth_m = 0.0F;
  int reenabled_transform_mode = -1;
  bool reenabled_render_in_main_pass = false;
};

struct DirectionalLightSnapshot {
  NativeStatus status {};

  bool has_light = false;
  int atmosphere_slot = -1;
  bool per_pixel_transmittance = false;
  float disk_luminance_scale_y = 0.0F;
};

struct DirectionalLightPropertySnapshot {
  NativeStatus status {};

  bool primary_sun_resolved_before = false;
  bool primary_sun_resolved_after = false;
  bool per_pixel_transmittance = false;
  int atmosphere_slot = 0;
  bool invalid_edit_preserved = false;
  float intensity_lux = 0.0F;
};

struct NodeFlagSourcesSnapshot {
  NativeStatus status {};

  bool inherit_root_visible = false;
  bool inherit_root_casts = false;
  bool inherit_child_of_hidden_visible = true;
  bool inherit_child_of_off_casts = true;
  bool local_child_of_hidden_visible = false;
  bool inherit_child_inherits = false;
  bool invalid_mode_rejected = false;
  bool invalid_mode_preserved = false;
};

struct NodeFlagsSnapshot {
  NativeStatus status {};

  bool is_static = false;
  bool ray_casting_selectable = true;
  bool ignore_parent_transform = false;
  float composed_world_x = 0.0F;
  float ignored_parent_world_x = 0.0F;
};

thread_local char last_native_error[1024] {};

auto NativeFailure(std::string message) -> NativeStatus
{
  strcpy_s(last_native_error, message.c_str());
  return NativeStatus { .succeeded = false,
    .error_message = last_native_error };
}

template <typename TResult, typename TAction>
auto CaptureNative(TResult& result, TAction action) -> void
{
  try {
    action();
  } catch (const std::exception& exception) {
    result.status = NativeFailure(exception.what());
  } catch (...) {
    result.status = NativeFailure("unknown native exception");
  }
}

auto BuildContext(oxygen::scene::Scene& scene) -> CommandContext
{
  CommandContext context {};
  context.Scene = oxygen::observer_ptr { &scene };
  return context;
}

auto CreateTestScene(const char* name) -> std::shared_ptr<oxygen::scene::Scene>
{
  return std::make_shared<oxygen::scene::Scene>(name);
}

auto ReadEnvironmentSnapshot(oxygen::scene::Scene& scene) -> EnvironmentSnapshot
{
  namespace engine = oxygen::engine;
  namespace env = oxygen::scene::environment;

  EnvironmentSnapshot snapshot {};

  const auto environment = scene.GetEnvironment();
  snapshot.environment_exists = environment != nullptr;
  if (!environment) {
    return snapshot;
  }

  const auto sky = environment->TryGetSystem<env::SkyAtmosphere>();
  snapshot.sky_exists = sky != nullptr;
  if (sky) {
    snapshot.sky_enabled = sky->IsEnabled();
    snapshot.sky_sun_disk_enabled = sky->GetSunDiskEnabled();
    snapshot.sky_render_in_main_pass = sky->GetRenderInMainPass();
    snapshot.sky_transform_mode = static_cast<int>(sky->GetTransformMode());
    snapshot.sky_planet_radius_m = sky->GetPlanetRadiusMeters();
    snapshot.sky_atmosphere_height_m = sky->GetAtmosphereHeightMeters();
    snapshot.sky_ground_albedo_y = sky->GetGroundAlbedoRgb().y;
    snapshot.sky_rayleigh_scale_height_m
      = sky->GetRayleighScaleHeightMeters();
    snapshot.sky_mie_scale_height_m = sky->GetMieScaleHeightMeters();
    snapshot.sky_mie_anisotropy = sky->GetMieAnisotropy();
    snapshot.sky_luminance_factor_x = sky->GetSkyLuminanceFactorRgb().x;
    snapshot.sky_aerial_luminance_factor_x
      = sky->GetSkyAndAerialPerspectiveLuminanceFactorRgb().x;
    snapshot.sky_aerial_distance_scale
      = sky->GetAerialPerspectiveDistanceScale();
    snapshot.sky_aerial_scattering_strength
      = sky->GetAerialScatteringStrength();
    snapshot.sky_aerial_start_depth_m
      = sky->GetAerialPerspectiveStartDepthMeters();
    snapshot.sky_height_fog_contribution = sky->GetHeightFogContribution();
    snapshot.sky_trace_sample_count_scale = sky->GetTraceSampleCountScale();
    snapshot.sky_min_light_elevation_deg
      = sky->GetTransmittanceMinLightElevationDeg();
  }

  const auto sky_light = environment->TryGetSystem<env::SkyLight>();
  snapshot.sky_light_exists = sky_light != nullptr;
  if (sky_light) {
    snapshot.sky_light_enabled = sky_light->IsEnabled();

    snapshot.sky_light_affects_reflections = sky_light->GetAffectReflections();
  }

  const auto post = environment->TryGetSystem<env::PostProcessVolume>();
  snapshot.post_exists = post != nullptr;
  if (post) {
    snapshot.tone_mapper = static_cast<int>(post->GetToneMapper());
    snapshot.exposure_mode = static_cast<int>(post->GetExposureMode());
    snapshot.exposure_enabled = post->GetExposureEnabled();
    snapshot.exposure_compensation_ev = post->GetExposureCompensationEv();
    snapshot.exposure_key = post->GetExposureKey();
    snapshot.manual_exposure_ev = post->GetManualExposureEv();
    snapshot.auto_exposure_min_ev = post->GetAutoExposureMinEv();
    snapshot.auto_exposure_max_ev = post->GetAutoExposureMaxEv();
    snapshot.auto_exposure_speed_up = post->GetAutoExposureSpeedUp();
    snapshot.auto_exposure_speed_down = post->GetAutoExposureSpeedDown();
    snapshot.auto_exposure_metering_mode
      = static_cast<int>(post->GetAutoExposureMeteringMode());
    snapshot.auto_exposure_low_percentile
      = post->GetAutoExposureLowPercentile();
    snapshot.auto_exposure_high_percentile
      = post->GetAutoExposureHighPercentile();
    snapshot.auto_exposure_min_log_luminance
      = post->GetAutoExposureMinLogLuminance();
    snapshot.auto_exposure_log_luminance_range
      = post->GetAutoExposureLogLuminanceRange();
    snapshot.auto_exposure_target_luminance
      = post->GetAutoExposureTargetLuminance();
    snapshot.auto_exposure_spot_meter_radius
      = post->GetAutoExposureSpotMeterRadius();
    const auto& exposure = post->GetExposureSettings();
    snapshot.auto_exposure_black_influence = exposure.black_influence;
    snapshot.auto_exposure_transition_distance_ev = exposure.transition_distance;
    snapshot.exposure_curve_preserved = exposure.compensation_curve
      == std::vector<oxygen::scene::ExposureCompensationKey> {
        { .metered_ev = -4.0F, .compensation_ev = 1.0F },
        { .metered_ev = 12.0F, .compensation_ev = -0.5F },
      };
    snapshot.bloom_intensity = post->GetBloomIntensity();
    snapshot.bloom_threshold = post->GetBloomThreshold();
    snapshot.saturation = post->GetSaturation();
    snapshot.contrast = post->GetContrast();
    snapshot.vignette_intensity = post->GetVignetteIntensity();
    snapshot.display_gamma = post->GetDisplayGamma();
  } else {
    snapshot.exposure_mode = static_cast<int>(engine::ExposureMode::kAuto);
  }

  const auto fog = environment->TryGetSystem<env::Fog>();
  snapshot.fog_exists = fog != nullptr;
  if (fog) {
    snapshot.fog_enabled = fog->IsEnabled();
  }

  return snapshot;
}

auto RunExecuteWithMissingSceneIsNoOp() -> NativeStatus
{
  NativeStatus status {};
  try {
    CommandContext context {};
    SkyAtmosphereParams atmosphere {};
    PostProcessParams post_process {};
    SetEnvironmentCommand command(atmosphere, post_process);

    command.Execute(context);
  } catch (const std::exception& exception) {
    status = NativeFailure(exception.what());
  } catch (...) {
    status = NativeFailure("unknown native exception");
  }

  return status;
}

auto RunEnabledAtmosphereCreatesRuntimeEnvironmentWithAuthoredValues(
  EnvironmentSnapshot& result) -> void
{
  CaptureNative(result, [&result] {
    auto scene = CreateTestScene("EnvironmentCommandTest");
    auto context = BuildContext(*scene);

    SkyAtmosphereParams atmosphere {};
    atmosphere.enabled = true;
    atmosphere.sun_disk_enabled = false;
    atmosphere.planet_radius_m = 6400000.0F;
    atmosphere.atmosphere_height_m = 90000.0F;
    atmosphere.ground_albedo_rgb = { 0.1F, 0.2F, 0.3F };
    atmosphere.rayleigh_scale_height_m = 7000.0F;
    atmosphere.mie_scale_height_m = 1400.0F;
    atmosphere.mie_anisotropy = 0.7F;
    atmosphere.sky_luminance_factor_rgb = { 1.1F, 1.0F, 0.9F };
    atmosphere.aerial_perspective_distance_scale = 1.2F;
    atmosphere.aerial_scattering_strength = 0.8F;
    atmosphere.aerial_perspective_start_depth_m = 40.0F;
    atmosphere.height_fog_contribution = 0.6F;

    PostProcessParams post_process {};
    post_process.tone_mapper = 3;
    post_process.exposure_mode = 1;
    post_process.exposure_enabled = false;
    post_process.exposure_compensation_ev = 1.25F;
    post_process.exposure_key = 11.0F;
    post_process.manual_exposure_ev = 5.5F;
    post_process.auto_exposure_min_ev = -3.0F;
    post_process.auto_exposure_max_ev = 14.0F;
    post_process.auto_exposure_speed_up = 4.0F;
    post_process.auto_exposure_speed_down = 2.0F;
    post_process.auto_exposure_metering_mode = 2;
    post_process.auto_exposure_low_percentile = 0.2F;
    post_process.auto_exposure_high_percentile = 0.8F;
    post_process.auto_exposure_min_log_luminance = -10.0F;
    post_process.auto_exposure_log_luminance_range = 20.0F;
    post_process.auto_exposure_target_luminance = 0.25F;
    post_process.auto_exposure_spot_meter_radius = 0.4F;
    post_process.auto_exposure_black_influence = 0.35F;
    post_process.auto_exposure_transition_distance_ev = 2.5F;
    post_process.auto_exposure_compensation_curve = {
      { .metered_ev = -4.0F, .compensation_ev = 1.0F },
      { .metered_ev = 12.0F, .compensation_ev = -0.5F },
    };
    post_process.bloom_intensity = 0.7F;
    post_process.bloom_threshold = 1.5F;
    post_process.saturation = 0.9F;
    post_process.contrast = 1.1F;
    post_process.vignette_intensity = 0.3F;
    post_process.display_gamma = 2.4F;

    SetEnvironmentCommand command(atmosphere, post_process);
    const auto authoring_before = scene->GetEnvironmentAuthoringRevision();
    command.Execute(context);
    if (scene->GetEnvironmentAuthoringRevision() != authoring_before + 1U) {
      throw std::runtime_error("Environment command did not publish authoring intent");
    }

    result = ReadEnvironmentSnapshot(*scene);
  });
}

auto RunDisabledAtmosphereDoesNotCreateMissingAtmosphere(
  EnvironmentSnapshot& result) -> void
{
  CaptureNative(result, [&result] {
    auto scene = CreateTestScene("EnvironmentCommandTest");
    auto context = BuildContext(*scene);

    SkyAtmosphereParams atmosphere {};
    atmosphere.enabled = false;
    PostProcessParams post_process {};
    SetEnvironmentCommand command(atmosphere, post_process);

    command.Execute(context);

    result = ReadEnvironmentSnapshot(*scene);
  });
}

auto RunExistingAtmosphereCanBeDisabledAndReEnabled(
  ExistingAtmosphereSnapshot& result) -> void
{
  namespace env = oxygen::scene::environment;

  CaptureNative(result, [&result] {
    auto scene = CreateTestScene("EnvironmentCommandTest");
    auto context = BuildContext(*scene);
    if (!scene->GetSkyAtmosphere().Attach()) {
      throw std::runtime_error("The scene took no atmosphere");
    }
    const auto authored_atmosphere
      = scene->GetEnvironment()->TryGetSystem<env::SkyAtmosphere>();

    SkyAtmosphereParams disabled {};
    disabled.enabled = false;
    PostProcessParams post_process {};
    SetEnvironmentCommand disable_command(disabled, post_process);
    disable_command.Execute(context);

    result.disabled_enabled_value = authored_atmosphere->IsEnabled();
    result.disabled_planet_radius_m
      = authored_atmosphere->GetPlanetRadiusMeters();

    SkyAtmosphereParams enabled {};
    enabled.enabled = true;
    enabled.atmosphere_height_m = 100000.0F;
    enabled.aerial_perspective_start_depth_m = 100.0F;
    SetEnvironmentCommand enable_command(enabled, post_process);
    enable_command.Execute(context);

    result.reenabled_value = authored_atmosphere->IsEnabled();
    result.reenabled_atmosphere_height_m
      = authored_atmosphere->GetAtmosphereHeightMeters();
    result.reenabled_aerial_start_depth_m
      = authored_atmosphere->GetAerialPerspectiveStartDepthMeters();
    result.reenabled_transform_mode
      = static_cast<int>(authored_atmosphere->GetTransformMode());
    result.reenabled_render_in_main_pass
      = authored_atmosphere->GetRenderInMainPass();
  });
}

auto RunAttachDirectionalSunConfiguresAtmosphereLightRole(
  DirectionalLightSnapshot& result) -> void
{
  CaptureNative(result, [&result] {
    auto scene = CreateTestScene("DirectionalLightCommandTest");
    auto node = scene->CreateNode("Sun");
    auto context = BuildContext(*scene);

    auto candidate = oxygen::scene::DirectionalLightSettings {};
    candidate.common.casts_shadows = true;
    candidate.intensity_lux = 100000.0F;
    candidate.angular_size_radians = 0.0095F;
    candidate.atmosphere_light_slot = oxygen::scene::AtmosphereLightSlot::kPrimary;
    candidate.use_per_pixel_atmosphere_transmittance = true;
    candidate.atmosphere_disk_luminance_scale = { 1.0F, 0.95F, 0.9F };
    AttachLightCommand<oxygen::scene::DirectionalLight> command(
      node.GetHandle(), candidate);

    command.Execute(context);

    auto light = node.GetLightAs<oxygen::scene::DirectionalLight>();
    result.has_light = light.has_value();
    if (light) {
      result.atmosphere_slot
        = static_cast<int>(light->get().GetAtmosphereLightSlot());
      result.per_pixel_transmittance
        = light->get().GetUsePerPixelAtmosphereTransmittance();
      result.disk_luminance_scale_y
        = light->get().GetAtmosphereDiskLuminanceScale().y;
    }
  });
}

auto RunAttachDirectionalNonSunClearsAtmosphereLightRole(
  DirectionalLightSnapshot& result) -> void
{
  CaptureNative(result, [&result] {
    auto scene = CreateTestScene("DirectionalLightCommandTest");
    auto node = scene->CreateNode("Fill");
    auto context = BuildContext(*scene);

    auto candidate = oxygen::scene::DirectionalLightSettings {};
    candidate.intensity_lux = 5000.0F;
    candidate.angular_size_radians = 0.0095F;
    AttachLightCommand<oxygen::scene::DirectionalLight> command(
      node.GetHandle(), candidate);

    command.Execute(context);

    auto light = node.GetLightAs<oxygen::scene::DirectionalLight>();
    result.has_light = light.has_value();
    if (light) {
      result.atmosphere_slot
        = static_cast<int>(light->get().GetAtmosphereLightSlot());
      result.per_pixel_transmittance
        = light->get().GetUsePerPixelAtmosphereTransmittance();
      result.disk_luminance_scale_y
        = light->get().GetAtmosphereDiskLuminanceScale().y;
    }
  });
}

auto RunSetPropertiesNodeFlagsApplyLocalValues(NodeFlagsSnapshot& result)
  -> void
{
  CaptureNative(result, [&result] {
    auto scene = CreateTestScene("NodeFlagsPropertyCommandTest");
    auto parent = scene->CreateNode("Parent");
    auto child = scene->CreateChildNode(parent, "Child").value();
    auto context = BuildContext(*scene);
    PropertyApplierRegistry::Bootstrap();

    (void)parent.GetTransform().SetLocalPosition({ 10.0F, 0.0F, 0.0F });
    (void)child.GetTransform().SetLocalPosition({ 1.0F, 0.0F, 0.0F });
    scene->Update();
    result.composed_world_x
      = child.GetTransform().GetWorldPosition().value_or(oxygen::Vec3 {}).x;

    const auto field = [](const NodeField value) -> std::uint16_t {
      return static_cast<std::uint16_t>(value);
    };
    SetPropertiesCommand(child.GetHandle(),
      {
        { ComponentId::kNode, field(NodeField::kStatic), true },
        { ComponentId::kNode, field(NodeField::kRayCastingSelectable), false },
        { ComponentId::kNode, field(NodeField::kIgnoreParentTransform), true },
      })
      .Execute(context);
    scene->Update();

    const auto flags = child.GetFlags().Get().value();
    result.is_static
      = flags.GetEffectiveValue(oxygen::scene::SceneNodeFlags::kStatic);
    result.ray_casting_selectable = flags.GetEffectiveValue(
      oxygen::scene::SceneNodeFlags::kRayCastingSelectable);
    result.ignore_parent_transform = flags.GetEffectiveValue(
      oxygen::scene::SceneNodeFlags::kIgnoreParentTransform);
    result.ignored_parent_world_x
      = child.GetTransform().GetWorldPosition().value_or(oxygen::Vec3 {}).x;
  });
}

auto RunSetPropertiesNodeFlagSourceModes(NodeFlagSourcesSnapshot& result)
  -> void
{
  CaptureNative(result, [&result] {
    auto scene = CreateTestScene("NodeFlagSourcesPropertyCommandTest");
    auto parent = scene->CreateNode("Parent");
    auto child = scene->CreateChildNode(parent, "Child").value();
    auto context = BuildContext(*scene);
    PropertyApplierRegistry::Bootstrap();

    const auto entry = [](const NodeField field, const auto mode) {
      return PropertyEntry { .component = ComponentId::kNode,
        .field = static_cast<std::uint16_t>(field),
        .value = static_cast<std::int32_t>(mode) };
    };
    const auto effective = [](oxygen::scene::SceneNode& node,
                             const oxygen::scene::SceneNodeFlags flag) {
      return node.GetFlags().Get()->GetEffectiveValue(flag);
    };
    using oxygen::scene::SceneNodeFlags;

    // A root's Inherit resolves the scene defaults Shown and On.
    SetPropertiesCommand(parent.GetHandle(),
      { entry(NodeField::kVisible, VisibilitySource::kInherit),
        entry(NodeField::kCastsShadows, ShadowSource::kInherit) })
      .Execute(context);
    SetPropertiesCommand(child.GetHandle(),
      { entry(NodeField::kVisible, VisibilitySource::kInherit),
        entry(NodeField::kCastsShadows, ShadowSource::kInherit) })
      .Execute(context);
    scene->Update();
    result.inherit_root_visible
      = effective(parent, SceneNodeFlags::kVisible);
    result.inherit_root_casts
      = effective(parent, SceneNodeFlags::kCastsShadows);
    result.inherit_child_inherits
      = child.GetFlags().Get()->IsInherited(SceneNodeFlags::kVisible);

    // Inherit copies the parent's resolved value.
    SetPropertiesCommand(parent.GetHandle(),
      { entry(NodeField::kVisible, VisibilitySource::kHidden),
        entry(NodeField::kCastsShadows, ShadowSource::kOff) })
      .Execute(context);
    scene->Update();
    result.inherit_child_of_hidden_visible
      = effective(child, SceneNodeFlags::kVisible);
    result.inherit_child_of_off_casts
      = effective(child, SceneNodeFlags::kCastsShadows);

    // A local value replaces inheritance.
    SetPropertiesCommand(child.GetHandle(),
      { entry(NodeField::kVisible, VisibilitySource::kShown) })
      .Execute(context);
    scene->Update();
    result.local_child_of_hidden_visible
      = effective(child, SceneNodeFlags::kVisible);

    try {
      SetPropertiesCommand(child.GetHandle(),
        { { ComponentId::kNode,
          static_cast<std::uint16_t>(NodeField::kVisible), 3.0F } })
        .Execute(context);
    } catch (const std::invalid_argument&) {
      result.invalid_mode_rejected = true;
    }
    scene->Update();
    result.invalid_mode_preserved = effective(child, SceneNodeFlags::kVisible)
      && !child.GetFlags().Get()->IsInherited(SceneNodeFlags::kVisible);
  });
}

auto RunSetPropertiesDirectionalLightEditInvalidatesResolvedSun(
  DirectionalLightPropertySnapshot& result) -> void
{
  CaptureNative(result, [&result] {
    auto scene = CreateTestScene("DirectionalLightPropertyCommandTest");
    auto node = scene->CreateNode("Sun");
    auto context = BuildContext(*scene);

    auto candidate = oxygen::scene::DirectionalLightSettings {};
    candidate.intensity_lux = 5000.0F;
    candidate.angular_size_radians = 0.0095F;
    AttachLightCommand<oxygen::scene::DirectionalLight> attach_command(
      node.GetHandle(), candidate);

    attach_command.Execute(context);
    PropertyApplierRegistry::Bootstrap();
    const auto visibility_revision = scene->GetEnvironmentAuthoringRevision();
    const auto set_visible = [&](const bool visible) -> void {
      SetPropertiesCommand(node.GetHandle(),
        { { ComponentId::kNode, static_cast<std::uint16_t>(NodeField::kVisible),
          static_cast<std::int32_t>(visible ? VisibilitySource::kShown
                                     : VisibilitySource::kHidden) } })
        .Execute(context);
    };
    set_visible(false);
    set_visible(true);
    if (scene->GetEnvironmentAuthoringRevision() != visibility_revision + 2U) {
      throw std::runtime_error("Visibility edits did not publish authoring intent");
    }

    scene->Update();
    scene->SyncObservers();
    result.primary_sun_resolved_before
      = scene->GetDirectionalLightResolver().ResolvePrimarySun().has_value();

    std::vector<PropertyEntry> entries {
      { ComponentId::kDirectionalLight,
        static_cast<std::uint16_t>(
          DirectionalLightField::kUsePerPixelAtmosphereTransmittance),
        true },
      { ComponentId::kDirectionalLight,
        static_cast<std::uint16_t>(DirectionalLightField::kAtmosphereLightSlot),
        std::int32_t { 1 } },
      { ComponentId::kDirectionalLight,
        static_cast<std::uint16_t>(DirectionalLightField::kIntensityLux),
        90000.0F },
    };
    SetPropertiesCommand edit_command(node.GetHandle(), std::move(entries));
    edit_command.Execute(context);
    std::vector<PropertyEntry> invalid_entries {
      { ComponentId::kDirectionalLight, static_cast<std::uint16_t>(DirectionalLightField::kIntensityLux), 123.0F },
      { ComponentId::kDirectionalLight, static_cast<std::uint16_t>(DirectionalLightField::kCascadeCount), std::int32_t { 0 } },
    };
    try {
      SetPropertiesCommand invalid(node.GetHandle(), std::move(invalid_entries));
      invalid.Execute(context);
    } catch (const std::invalid_argument&) {
      result.invalid_edit_preserved = node.GetLightAs<oxygen::scene::DirectionalLight>()->get().GetIntensityLux() == 90000.0F;
    }


    const auto resolved
      = scene->GetDirectionalLightResolver().ResolvePrimarySun();
    result.primary_sun_resolved_after = resolved.has_value();

    auto light = node.GetLightAs<oxygen::scene::DirectionalLight>();
    if (light) {
      result.per_pixel_transmittance
        = light->get().GetUsePerPixelAtmosphereTransmittance();
      result.atmosphere_slot = static_cast<int>(light->get().GetAtmosphereLightSlot());
      result.intensity_lux = light->get().GetIntensityLux();
    }
  });
}

struct BackgroundSnapshot {
  NativeStatus status {};
  bool exists = false;
  bool presentation_source = false;
  bool hdr_sky_preserved = false;
  bool excluded_from_reflections = false;
  bool atmosphere_takes_precedence = false;
  bool atmosphere_disabled = false;
  bool preserved_after_atmosphere_cycle = false;
  bool invalid_rejected = false;
  float red = 0.0F;
  float green = 0.0F;
  float blue = 0.0F;
};

// Exercises background values, independent atmosphere toggling and rejection
// through the same environment command used by the managed editor.
void RunBackgroundContract(BackgroundSnapshot& result) {
  CaptureNative(result, [&result] {
    auto scene = CreateTestScene("Background");
    auto context = BuildContext(*scene);
    SkyAtmosphereParams atmosphere;
    atmosphere.enabled = false;
    SkyParams sky;
    sky.sky_sphere.enabled = true;
    sky.sky_sphere.source = 1;
    sky.sky_sphere.solid_color_rgb = { 0.8F, 0.1F, 0.2F };
    sky.sky_sphere.intensity = 64.0F;
    sky.background.enabled = true;
    sky.background.color_rgb = { 0.25F, 0.5F, 0.75F };
    SetEnvironmentCommand(atmosphere, PostProcessParams {}, FogParams {}, sky)
      .Execute(context);
    EnvironmentObservation observed;
    ObserveEnvironmentCommand observe(
      [&observed](EnvironmentObservation value) { observed = std::move(value); });
    observe.Execute(context);
    const auto& background = observed.sky.background;
    result.exists = observed.background_exists && background.enabled;
    result.red = background.color_rgb.x;
    result.green = background.color_rgb.y;
    result.blue = background.color_rgb.z;
    result.atmosphere_disabled
      = !observed.atmosphere_exists || !observed.atmosphere.enabled;
    oxygen::vortex::RenderContext render_context;
    render_context.scene = oxygen::observer_ptr { scene.get() };
    const auto selected = oxygen::vortex::environment::ResolveSceneBackground(render_context);
    result.presentation_source = selected.has_value() && *selected == background.color_rgb;
    result.hdr_sky_preserved = observed.sky_sphere_exists
      && observed.sky.sky_sphere.solid_color_rgb == oxygen::Vec3(0.8F, 0.1F, 0.2F)
      && observed.sky.sky_sphere.intensity == 64.0F;
    render_context.current_view.is_reflection_capture = true;
    result.excluded_from_reflections = !oxygen::vortex::environment::ResolveSceneBackground(render_context).has_value();
    render_context.current_view.is_reflection_capture = false;
    atmosphere.enabled = true;
    SetEnvironmentCommand(atmosphere, PostProcessParams {}, FogParams {}, sky)
      .Execute(context);
    render_context.current_view.with_atmosphere = true;
    result.atmosphere_takes_precedence = !oxygen::vortex::environment::ResolveSceneBackground(render_context).has_value();
    observe.Execute(context);
    result.preserved_after_atmosphere_cycle = observed.atmosphere.enabled
      && observed.sky.background.color_rgb == oxygen::Vec3(0.25F, 0.5F, 0.75F);
    try {
      auto invalid = sky;
      invalid.background.color_rgb
        = { std::numeric_limits<float>::quiet_NaN(), 0.0F, 0.0F };
      SetEnvironmentCommand(atmosphere, PostProcessParams {}, FogParams {}, invalid)
        .Execute(context);
    } catch (const std::invalid_argument&) {
      result.invalid_rejected = true;
    }
    observe.Execute(context);
    result.invalid_rejected = result.invalid_rejected
      && observed.sky.background.color_rgb == oxygen::Vec3(0.25F, 0.5F, 0.75F);
  });
}

// Sky Sphere and Sky Light reach the scene and its observation; invalid values
// and cubemaps without asset request state are rejected without a write.
auto RunSkyContracts() -> NativeStatus
{
  try {
    auto scene = CreateTestScene("Sky edits");
    auto context = BuildContext(*scene);
    SkyAtmosphereParams atmosphere {};
    atmosphere.enabled = false;
    SkyParams sky {};
    sky.sky_sphere.enabled = true;
    sky.sky_sphere.source = 1;
    sky.sky_sphere.solid_color_rgb = { 0.1F, 0.2F, 0.3F };
    sky.sky_sphere.illuminance_lux = 12000.0F;
    sky.sky_sphere.intensity = 2.5F;
    sky.sky_sphere.rotation_radians = 0.75F;
    sky.sky_sphere.tint_rgb = { 0.9F, 0.8F, 0.7F };
    sky.sky_light.enabled = true;
    sky.sky_light.source = 0;
    sky.sky_light.illuminance_lux = 9000.0F;
    sky.sky_light.intensity = 1.5F;
    sky.sky_light.tint_rgb = { 0.6F, 0.7F, 0.8F };
    sky.sky_light.diffuse_intensity = 0.5F;
    sky.sky_light.specular_intensity = 0.25F;
    sky.sky_light.cubemap_angle_radians = 1.25F;
    sky.sky_light.lower_hemisphere_color = { 0.05F, 0.04F, 0.03F };
    sky.sky_light.lower_hemisphere_is_solid_color = false;
    sky.sky_light.lower_hemisphere_blend_alpha = 0.4F;
    sky.sky_light.volumetric_scattering_intensity = 2.0F;
    sky.sky_light.affect_reflections = false;
    SetEnvironmentCommand(atmosphere, PostProcessParams {}, FogParams {}, sky)
      .Execute(context);

    namespace env = oxygen::scene::environment;
    const auto sphere = scene->GetEnvironment()->TryGetSystem<env::SkySphere>();
    const auto light = scene->GetEnvironment()->TryGetSystem<env::SkyLight>();
    if (!sphere || !sphere->IsEnabled()
      || sphere->GetSource() != env::SkySphereSource::kSolidColor
      || sphere->GetSolidColorRgb() != oxygen::Vec3(0.1F, 0.2F, 0.3F)
      || sphere->GetIntensity() != 2.5F || sphere->GetRotationRadians() != 0.75F
      || sphere->GetIlluminanceLux() != 12000.0F
      || sphere->GetTintRgb() != oxygen::Vec3(0.9F, 0.8F, 0.7F)) {
      throw std::runtime_error("Authored sky sphere did not reach the scene");
    }
    if (!light || !light->IsEnabled()
      || light->GetSource() != env::SkyLightSource::kCapturedScene
      || light->GetIntensityMul() != 1.5F || light->GetIlluminanceLux() != 9000.0F
      || light->GetTintRgb() != oxygen::Vec3(0.6F, 0.7F, 0.8F)
      || light->GetDiffuseIntensity() != 0.5F
      || light->GetSpecularIntensity() != 0.25F
      || light->GetSourceCubemapAngleRadians() != 1.25F
      || light->GetLowerHemisphereColor() != oxygen::Vec3(0.05F, 0.04F, 0.03F)
      || light->GetLowerHemisphereIsSolidColor()
      || light->GetLowerHemisphereBlendAlpha() != 0.4F
      || light->GetVolumetricScatteringIntensity() != 2.0F
      || light->GetAffectReflections()) {
      throw std::runtime_error("Authored sky light did not reach the scene");
    }

    EnvironmentObservation observed {};
    ObserveEnvironmentCommand(
      [&observed](EnvironmentObservation value) { observed = std::move(value); })
      .Execute(context);
    if (!observed.sky_sphere_exists || !observed.sky_light_exists
      || observed.sky.sky_sphere.source != 1
      || observed.sky.sky_sphere.rotation_radians != 0.75F
      || observed.sky.sky_light.specular_intensity != 0.25F
      || observed.sky.sky_light.lower_hemisphere_blend_alpha != 0.4F
      || observed.sky.sky_light.affect_reflections
      || observed.sky_sphere_cubemap.key.get() != 0U
      || observed.sky_light_cubemap.key.get() != 0U) {
      throw std::runtime_error("Sky observation does not report authored values");
    }

    const auto expect_rejected = [&](SkyParams candidate, auto exception_tag) {
      using Exception = decltype(exception_tag);
      bool rejected = false;
      try {
        SetEnvironmentCommand(
          atmosphere, PostProcessParams {}, FogParams {}, std::move(candidate))
          .Execute(context);
      } catch (const Exception&) {
        rejected = true;
      }
      if (!rejected || sphere->GetIntensity() != 2.5F
        || light->GetSpecularIntensity() != 0.25F) {
        throw std::runtime_error("Invalid sky edit was not rejected atomically");
      }
    };
    auto invalid_tint = sky;
    invalid_tint.sky_sphere.tint_rgb.y = std::numeric_limits<float>::quiet_NaN();
    invalid_tint.sky_sphere.intensity = 9.0F;
    expect_rejected(invalid_tint, std::invalid_argument("tag"));
    auto invalid_blend = sky;
    invalid_blend.sky_light.lower_hemisphere_blend_alpha = 1.5F;
    invalid_blend.sky_light.specular_intensity = 9.0F;
    expect_rejected(invalid_blend, std::invalid_argument("tag"));
    auto invalid_source = sky;
    invalid_source.sky_light.source = 7;
    expect_rejected(invalid_source, std::invalid_argument("tag"));
    auto unrequested = sky;
    unrequested.sky_sphere.source = 0;
    unrequested.sky_sphere.intensity = 9.0F;
    unrequested.sky_sphere.cubemap.virtual_path = "/Content/Textures/Sky.otex";
    expect_rejected(unrequested, std::logic_error("tag"));
    return {};
  } catch (const std::exception& error) {
    return NativeFailure(error.what());
  }
}

auto RunExposureEditContracts() -> NativeStatus
{
  try {
    auto scene = CreateTestScene("Exposure edits");
    auto context = BuildContext(*scene);
    SkyAtmosphereParams atmosphere {};
    atmosphere.enabled = false;
    const PostProcessParams original {};
    SetEnvironmentCommand(atmosphere, original).Execute(context);
    const auto volume = scene->GetEnvironment()
      ->TryGetSystem<oxygen::scene::environment::PostProcessVolume>();
    const auto before = volume->GetExposureSettings();
    auto invalid_values = std::vector<PostProcessParams>(5, original);
    invalid_values[0].auto_exposure_black_influence = 2.0F;
    invalid_values[1].auto_exposure_transition_distance_ev = 0.0F;
    invalid_values[2].auto_exposure_compensation_curve = {
      { .metered_ev = 1.0F, .compensation_ev = 0.0F },
      { .metered_ev = 1.0F, .compensation_ev = 2.0F },
    };
    invalid_values[3].auto_exposure_metering_mode = 99;
    invalid_values[4].manual_exposure_ev = std::numeric_limits<float>::infinity();
    for (const auto& invalid : invalid_values) {
      bool rejected = false;
      try {
        SetEnvironmentCommand(atmosphere, invalid).Execute(context);
      } catch (const std::invalid_argument&) {
        rejected = true;
      }
      if (!rejected || volume->GetExposureSettings() != before) {
        throw std::runtime_error("Invalid exposure edit was not rejected atomically");
      }
    }

    auto camera_node = scene->CreateNode("Camera");
    if (!camera_node.GetCamera<oxygen::scene::PerspectiveCamera>().Attach()) {
      throw std::runtime_error("Failed to attach test camera");
    }
    const auto camera = camera_node.GetCameraAs<oxygen::scene::PerspectiveCamera>();
    PerspectiveCameraPropertyApplier applier;
    const auto entry = [](PerspectiveCameraField field, float value) {
      return PropertyEntry { .component = ComponentId::kPerspectiveCamera,
        .field = static_cast<std::uint16_t>(field), .value = value };
    };
    const auto authored = std::vector {
      entry(PerspectiveCameraField::kApertureF, 8.0F),
      entry(PerspectiveCameraField::kShutterRate, 60.0F),
      entry(PerspectiveCameraField::kIso, 200.0F),
    };
    applier.Apply(camera_node, authored);
    for (const float invalid : { 0.0F, -1.0F, std::numeric_limits<float>::infinity(),
           std::numeric_limits<float>::quiet_NaN() }) {
      const auto edits = std::vector {
        entry(PerspectiveCameraField::kApertureF, invalid),
        entry(PerspectiveCameraField::kShutterRate, invalid),
        entry(PerspectiveCameraField::kIso, invalid),
      };
      bool rejected = false;
      try {
        applier.Apply(camera_node, edits);
      } catch (const std::invalid_argument&) {
        rejected = true;
      }
      if (!rejected) {
        throw std::runtime_error("Invalid physical camera edit was accepted");
      }
    }
    if (!camera || camera->get().Exposure().aperture_f != 8.0F
      || camera->get().Exposure().shutter_rate != 60.0F
      || camera->get().Exposure().iso != 200.0F) {
      throw std::runtime_error("Physical camera values were lost or invalid edits were accepted");
    }
    return {};
  } catch (const std::exception& error) {
    return NativeFailure(error.what());
  }
}

auto RunAuthoredFogContracts() -> NativeStatus
{
  try {
    auto scene = CreateTestScene("Fog edits");
    auto context = BuildContext(*scene);
    SkyAtmosphereParams atmosphere {};
    atmosphere.enabled = false;
    FogParams fog {};
    fog.enabled = true;
    fog.density = 0.03F;
    fog.height_falloff = 0.1F;
    fog.second_density = 0.01F;
    fog.second_height_offset_meters = 25.0F;
    fog.max_opacity = 0.8F;
    fog.inscattering_luminance_rgb = { 0.2F, 0.3F, 0.4F };
    fog.end_distance_meters = 900.0F;
    fog.directional_inscattering_exponent = 8.0F;
    fog.volumetric_fog_enabled = true;
    fog.volumetric_albedo_rgb = { 0.5F, 0.6F, 0.7F };
    fog.volumetric_distance_meters = 300.0F;
    fog.override_light_colors_with_fog_inscattering = true;
    fog.visible_in_reflection_captures = false;
    SetEnvironmentCommand(atmosphere, PostProcessParams {}, fog)
      .Execute(context);

    const auto native = scene->GetEnvironment()
      ->TryGetSystem<oxygen::scene::environment::Fog>();
    if (!native || !native->IsEnabled() || !native->GetEnableHeightFog()
      || native->GetExtinctionSigmaTPerMeter() != 0.03F
      || native->GetHeightFalloffPerMeter() != 0.1F
      || native->GetSecondFogDensity() != 0.01F
      || native->GetSecondFogHeightOffset() != 25.0F
      || native->GetMaxOpacity() != 0.8F
      || native->GetFogInscatteringLuminance() != oxygen::Vec3(0.2F, 0.3F, 0.4F)
      || native->GetEndDistanceMeters() != 900.0F
      || native->GetDirectionalInscatteringExponent() != 8.0F
      || !native->GetEnableVolumetricFog()
      || native->GetVolumetricFogAlbedo() != oxygen::Vec3(0.5F, 0.6F, 0.7F)
      || native->GetVolumetricFogDistance() != 300.0F
      || !native->GetOverrideLightColorsWithFogInscatteringColors()
      || native->GetVisibleInReflectionCaptures()) {
      throw std::runtime_error("Authored fog did not reach the scene environment");
    }

    EnvironmentObservation observed {};
    ObserveEnvironmentCommand(
      [&observed](EnvironmentObservation value) { observed = std::move(value); })
      .Execute(context);
    if (!observed.fog_exists || !observed.fog.enabled
      || observed.fog.density != 0.03F
      || observed.fog.volumetric_albedo_rgb != oxygen::Vec3(0.5F, 0.6F, 0.7F)
      || observed.fog.visible_in_reflection_captures) {
      throw std::runtime_error("Fog observation does not report authored values");
    }

    auto invalid = fog;
    invalid.density = std::numeric_limits<float>::quiet_NaN();
    bool rejected = false;
    try {
      SetEnvironmentCommand(atmosphere, PostProcessParams {}, invalid)
        .Execute(context);
    } catch (const std::invalid_argument&) {
      rejected = true;
    }
    if (!rejected || native->GetExtinctionSigmaTPerMeter() != 0.03F) {
      throw std::runtime_error("Non-finite fog was not rejected atomically");
    }

    SetEnvironmentCommand(atmosphere, PostProcessParams {}, FogParams {})
      .Execute(context);
    if (native->IsEnabled() || native->GetEnableVolumetricFog()) {
      throw std::runtime_error("Default fog parameters did not disable fog");
    }
    return {};
  } catch (const std::exception& error) {
    return NativeFailure(error.what());
  }
}

//! Whether `action` completes; false when it throws std::invalid_argument.
template <typename TAction>
auto Accepts(TAction action) -> bool
{
  try {
    action();
    return true;
  } catch (const std::invalid_argument&) {
    return false;
  }
}

auto ValidLightCommon() -> LightCommonValues
{
  return {
    .color = { 1.0F, 1.0F, 1.0F },
    .affects_world = true,
    .casts_shadows = true,
    .shadow_bias = 0.0F,
    .shadow_normal_bias = 0.02F,
    .contact_shadows = false,
    .shadow_resolution_hint = 1,
    .exposure_compensation = 0.0F,
  };
}

auto ValidDirectionalLight() -> DirectionalLightValues
{
  return {
    .common = ValidLightCommon(),
    .intensity_lux = 100000.0F,
    .angular_size_radians = 0.00935F,
    .atmosphere_light_slot = 0,
    .use_per_pixel_atmosphere_transmittance = false,
    .disk_luminance_scale = { 1.0F, 1.0F, 1.0F },
    .cascade_count = 4,
    .split_mode = 0,
    .max_shadow_distance = 160.0F,
    .cascade_distances = { 8.0F, 24.0F, 64.0F, 160.0F },
    .distribution_exponent = 3.0F,
    .transition_fraction = 0.1F,
    .distance_fadeout_fraction = 0.1F,
  };
}

auto ValidPointLight() -> PointLightValues
{
  return {
    .common = ValidLightCommon(),
    .luminous_flux_lm = 1600.0F,
    .range = 20.0F,
    .source_radius = 0.0F,
  };
}

auto RunAttachAndCrossFieldContracts() -> NativeStatus
{
  try {
    auto scene = CreateTestScene("Attach and cross-field rules");

    // The perspective applier refuses a candidate whose far plane is not
    // beyond its near plane, and leaves the camera unchanged.
    auto camera_node = scene->CreateNode("Perspective");
    if (!camera_node.GetCamera<oxygen::scene::PerspectiveCamera>().Attach()) {
      throw std::runtime_error("Failed to attach test camera");
    }
    const auto camera
      = camera_node.GetCameraAs<oxygen::scene::PerspectiveCamera>();
    PerspectiveCameraPropertyApplier perspective;
    const auto planes = [](const float near_plane, const float far_plane) {
      return std::vector {
        PropertyEntry { .component = ComponentId::kPerspectiveCamera,
          .field = static_cast<std::uint16_t>(PerspectiveCameraField::kNearPlane),
          .value = near_plane },
        PropertyEntry { .component = ComponentId::kPerspectiveCamera,
          .field = static_cast<std::uint16_t>(PerspectiveCameraField::kFarPlane),
          .value = far_plane },
      };
    };
    perspective.Apply(camera_node, planes(1.0F, 50.0F));
    const auto far_only = std::vector { PropertyEntry {
      .component = ComponentId::kPerspectiveCamera,
      .field = static_cast<std::uint16_t>(PerspectiveCameraField::kFarPlane),
      .value = 0.5F } };
    if (Accepts([&] { perspective.Apply(camera_node, planes(10.0F, 5.0F)); })
      || Accepts([&] { perspective.Apply(camera_node, planes(5.0F, 5.0F)); })
      || Accepts([&] { perspective.Apply(camera_node, far_only); })
      || camera->get().GetNearPlane() != 1.0F
      || camera->get().GetFarPlane() != 50.0F) {
      throw std::runtime_error("A perspective candidate with far not beyond near was applied");
    }
    if (!Accepts([&] { perspective.Apply(camera_node, planes(60.0F, 70.0F)); })
      || camera->get().GetNearPlane() != 60.0F
      || camera->get().GetFarPlane() != 70.0F) {
      throw std::runtime_error("A valid perspective plane pair was refused");
    }

    // The applier refuses a node without a perspective camera.
    auto bare = scene->CreateNode("Bare");
    if (Accepts([&] { perspective.Apply(bare, planes(1.0F, 50.0F)); })) {
      throw std::runtime_error("A perspective edit of a node without a camera was accepted");
    }

    // The orthographic attach refuses an out-of-range projection or aspect
    // mode when the command is made.
    const auto ortho = [&](const OrthographicCameraProjection& projection,
                         const oxygen::CameraAspectMode mode) {
      return Accepts([&] {
        (void)AttachOrthographicCameraCommand(bare.GetHandle(), projection, mode);
      });
    };
    constexpr OrthographicCameraProjection kValidOrtho {
      .orthographic_size = 5.0F,
      .aspect_ratio = 1.5F,
      .near_plane = 0.1F,
      .far_plane = 100.0F,
    };
    auto zero_size = kValidOrtho;
    zero_size.orthographic_size = 0.0F;
    auto flat_aspect = kValidOrtho;
    flat_aspect.aspect_ratio = -1.0F;
    auto inverted = kValidOrtho;
    inverted.far_plane = 0.05F;
    if (!ortho(kValidOrtho, oxygen::CameraAspectMode::kFixed)
      || ortho(zero_size, oxygen::CameraAspectMode::kAuto)
      || ortho(flat_aspect, oxygen::CameraAspectMode::kAuto)
      || ortho(inverted, oxygen::CameraAspectMode::kAuto)
      || ortho(kValidOrtho, static_cast<oxygen::CameraAspectMode>(2))) {
      throw std::runtime_error("The orthographic attach does not follow the generated ranges");
    }

    // The perspective attach refuses far not beyond near.
    if (Accepts([&] {
          (void)AttachPerspectiveCameraCommand(bare.GetHandle(), 1.0F, 1.0F,
            10.0F, 10.0F, oxygen::CameraAspectMode::kAuto);
        })) {
      throw std::runtime_error("A perspective attach with far not beyond near was accepted");
    }

    // A light attach checks every value against its field.
    if (!Accepts([] { (void)MakeDirectionalLight(ValidDirectionalLight()); })) {
      throw std::runtime_error("A valid directional light was refused");
    }
    using DirectionalMutation = void (*)(DirectionalLightValues&);
    for (const DirectionalMutation mutate : {
           static_cast<DirectionalMutation>([](DirectionalLightValues& v) { v.common.color.x = 1.5F; }),
           static_cast<DirectionalMutation>([](DirectionalLightValues& v) { v.atmosphere_light_slot = 3; }),
           static_cast<DirectionalMutation>([](DirectionalLightValues& v) { v.common.exposure_compensation = 10.5F; }),
           static_cast<DirectionalMutation>([](DirectionalLightValues& v) { v.common.shadow_bias = -0.1F; }),
           static_cast<DirectionalMutation>([](DirectionalLightValues& v) { v.common.shadow_resolution_hint = 4; }),
           static_cast<DirectionalMutation>([](DirectionalLightValues& v) { v.cascade_count = 5; }),
           static_cast<DirectionalMutation>([](DirectionalLightValues& v) { v.split_mode = 2; }),
           static_cast<DirectionalMutation>([](DirectionalLightValues& v) { v.transition_fraction = 1.5F; }),
         }) {
      auto invalid = ValidDirectionalLight();
      mutate(invalid);
      if (Accepts([&] { (void)MakeDirectionalLight(invalid); })) {
        throw std::runtime_error("A directional light value outside its field was accepted");
      }
    }

    auto bright_point = ValidPointLight();
    bright_point.common.color.y = 1.5F;
    auto no_range = ValidPointLight();
    no_range.range = 0.0F;
    if (!Accepts([] { (void)MakePointLight(ValidPointLight()); })
      || Accepts([&] { (void)MakePointLight(bright_point); })
      || Accepts([&] { (void)MakePointLight(no_range); })) {
      throw std::runtime_error("The point light attach does not follow the generated ranges");
    }

    const SpotLightValues valid_spot {
      .local = ValidPointLight(),
      .inner_cone_angle_radians = 0.3F,
      .outer_cone_angle_radians = 0.6F,
    };
    auto wide_spot = valid_spot;
    wide_spot.outer_cone_angle_radians = 2.0F;
    if (!Accepts([&] { (void)MakeSpotLight(valid_spot); })
      || Accepts([&] { (void)MakeSpotLight(wide_spot); })) {
      throw std::runtime_error("The spot light attach does not follow the generated ranges");
    }
    return {};
  } catch (const std::exception& error) {
    return NativeFailure(error.what());
  }
}

auto RunGeneratedRangeContracts() -> NativeStatus
{
  try {
    auto scene = CreateTestScene("Generated ranges");
    auto context = BuildContext(*scene);
    PropertyApplierRegistry::Bootstrap();

    const auto accepts
      = [&](oxygen::scene::SceneNode& node, const PropertyEntry& entry) {
          try {
            SetPropertiesCommand(node.GetHandle(), { entry }).Execute(context);
            return true;
          } catch (const std::invalid_argument&) {
            return false;
          }
        };

    auto sun = scene->CreateNode("Sun");
    AttachLightCommand<oxygen::scene::DirectionalLight>(sun.GetHandle(), {})
      .Execute(context);
    const auto light_entry = [](DirectionalLightField field, FieldValue value) {
      return PropertyEntry { .component = ComponentId::kDirectionalLight,
        .field = static_cast<std::uint16_t>(field), .value = value };
    };
    if (!accepts(sun, light_entry(DirectionalLightField::kCascadeCount, std::int32_t { 4 }))
      || accepts(sun, light_entry(DirectionalLightField::kCascadeCount, std::int32_t { 5 }))
      || accepts(sun, light_entry(DirectionalLightField::kCascadeCount, std::int32_t { 0 }))) {
      throw std::runtime_error("Cascade count does not follow the generated range");
    }
    if (accepts(sun, light_entry(DirectionalLightField::kShadowResolutionHint, std::int32_t { 4 }))
      || accepts(sun, light_entry(DirectionalLightField::kSplitMode, std::int32_t { 2 }))
      || accepts(sun, light_entry(DirectionalLightField::kAtmosphereLightSlot, std::int32_t { 3 }))
      || !accepts(sun, light_entry(DirectionalLightField::kShadowResolutionHint, std::int32_t { 3 }))) {
      throw std::runtime_error("Enumeration fields do not follow the generated members");
    }
    if (accepts(sun, light_entry(DirectionalLightField::kColorR, 1.0001F))
      || accepts(sun, light_entry(DirectionalLightField::kExposureCompensation, 10.5F))
      || accepts(sun, light_entry(DirectionalLightField::kShadowBias, 10.001F))
      || accepts(sun, light_entry(DirectionalLightField::kIntensityLux, -1.0F))
      || !accepts(sun, light_entry(DirectionalLightField::kColorR, 1.0F))
      || !accepts(sun, light_entry(DirectionalLightField::kExposureCompensation, -10.0F))) {
      throw std::runtime_error("Directional light floats do not follow the generated ranges");
    }

    auto camera_node = scene->CreateNode("Camera");
    if (!camera_node.GetCamera<oxygen::scene::PerspectiveCamera>().Attach()) {
      throw std::runtime_error("Failed to attach test camera");
    }
    const auto camera_entry = [](PerspectiveCameraField field, FieldValue value) {
      return PropertyEntry { .component = ComponentId::kPerspectiveCamera,
        .field = static_cast<std::uint16_t>(field), .value = value };
    };
    const auto& fov_range
      = oxygen::data::schema::perspective_camera::kFieldOfViewYRadiansRange;
    if (!accepts(camera_node, camera_entry(PerspectiveCameraField::kFieldOfViewYRadians, *fov_range.min))
      || !accepts(camera_node, camera_entry(PerspectiveCameraField::kFieldOfViewYRadians, *fov_range.max))
      || accepts(camera_node, camera_entry(PerspectiveCameraField::kFieldOfViewYRadians, 3.1416F))
      || accepts(camera_node, camera_entry(PerspectiveCameraField::kFieldOfViewYRadians, 0.0F))
      || accepts(camera_node, camera_entry(PerspectiveCameraField::kNearPlane, 0.0F))
      || accepts(camera_node, camera_entry(PerspectiveCameraField::kAspectMode, std::int32_t { 2 }))) {
      throw std::runtime_error("Perspective camera fields do not follow the generated ranges");
    }

    // A refused attach is reported when the command is made; the generated
    // field-of-view maximum is accepted.
    auto attach_target = scene->CreateNode("Attach");
    if (Accepts([&] {
          (void)AttachPerspectiveCameraCommand(attach_target.GetHandle(),
            3.1416F, 1.0F, 0.1F, 100.0F, oxygen::CameraAspectMode::kAuto);
        })) {
      throw std::runtime_error("A field of view above the generated range was attached");
    }
    AttachPerspectiveCameraCommand(attach_target.GetHandle(), *fov_range.max,
      1.0F, 0.1F, 100.0F, oxygen::CameraAspectMode::kAuto)
      .Execute(context);
    if (!attach_target.GetCameraAs<oxygen::scene::PerspectiveCamera>()) {
      throw std::runtime_error("The generated field-of-view maximum was refused");
    }

    // The local fog attach path refuses a value the volume's setters would
    // clamp.
    LocalFogVolumeValues values {};
    values.fog_phase_g = 0.999F;
    if (MakeLocalFogVolume(values).fog_phase_g != 0.999F) {
      throw std::runtime_error("The fog phase boundary was not built");
    }
    using Mutation = void (*)(LocalFogVolumeValues&);
    for (const Mutation mutate : {
           static_cast<Mutation>([](LocalFogVolumeValues& v) { v.radial_fog_extinction = -1.0F; }),
           static_cast<Mutation>([](LocalFogVolumeValues& v) { v.height_fog_extinction = -1.0F; }),
           static_cast<Mutation>([](LocalFogVolumeValues& v) { v.height_fog_falloff = -1.0F; }),
           static_cast<Mutation>([](LocalFogVolumeValues& v) {
             v.height_fog_offset = std::numeric_limits<float>::quiet_NaN();
           }),
           static_cast<Mutation>([](LocalFogVolumeValues& v) { v.fog_phase_g = 0.9995F; }),
           static_cast<Mutation>([](LocalFogVolumeValues& v) { v.fog_albedo.x = 1.5F; }),
           static_cast<Mutation>([](LocalFogVolumeValues& v) { v.fog_albedo.y = -0.1F; }),
           static_cast<Mutation>([](LocalFogVolumeValues& v) { v.fog_albedo.z = 1.5F; }),
           static_cast<Mutation>([](LocalFogVolumeValues& v) { v.fog_emissive.x = -1.0F; }),
           static_cast<Mutation>([](LocalFogVolumeValues& v) { v.fog_emissive.y = -1.0F; }),
           static_cast<Mutation>([](LocalFogVolumeValues& v) { v.fog_emissive.z = -1.0F; }),
           static_cast<Mutation>([](LocalFogVolumeValues& v) { v.sort_priority = 128; }),
           static_cast<Mutation>([](LocalFogVolumeValues& v) { v.sort_priority = -128; }),
         }) {
      auto invalid = values;
      mutate(invalid);
      bool refused = false;
      try {
        (void)MakeLocalFogVolume(invalid);
      } catch (const std::invalid_argument&) {
        refused = true;
      }
      if (!refused) {
        throw std::runtime_error("A local fog value outside the generated range was built");
      }
    }
    return {};
  } catch (const std::exception& error) {
    return NativeFailure(error.what());
  }
}

auto RunLocalFogVolumeContracts() -> NativeStatus
{
  try {
    using oxygen::scene::environment::LocalFogVolume;
    auto scene = CreateTestScene("Local fog volumes");
    auto context = BuildContext(*scene);
    auto node = scene->CreateNode("Fog");
    oxygen::scene::environment::LocalFogVolumeSettings authored;
    authored.radial_fog_extinction = 2.0F;
    authored.fog_albedo = { 0.5F, 0.6F, 0.7F };
    authored.sort_priority = 3;
    AttachLocalFogVolumeCommand(node.GetHandle(), authored).Execute(context);
    const auto read = [&node]() -> const LocalFogVolume* {
      auto impl = node.GetImpl();
      return impl && impl->get().HasComponent<LocalFogVolume>()
        ? &impl->get().GetComponent<LocalFogVolume>()
        : nullptr;
    };
    if (read() == nullptr || read()->GetRadialFogExtinction() != 2.0F
      || read()->GetSortPriority() != 3) {
      throw std::runtime_error("Attached local fog volume lost authored values");
    }

    authored.height_fog_offset = 4.0F;
    AttachLocalFogVolumeCommand(node.GetHandle(), authored).Execute(context);
    if (read()->GetHeightFogOffset() != 4.0F) {
      throw std::runtime_error("Re-attaching did not replace the local fog volume");
    }

    LocalFogVolumePropertyApplier applier;
    const auto entry = [](LocalFogVolumeField field, FieldValue value) {
      return PropertyEntry { .component = ComponentId::kLocalFogVolume,
        .field = static_cast<std::uint16_t>(field), .value = value };
    };
    const auto edits = std::vector {
      entry(LocalFogVolumeField::kEnabled, false),
      entry(LocalFogVolumeField::kFogEmissiveG, 0.25F),
      entry(LocalFogVolumeField::kSortPriority, std::int32_t { -5 }),
    };
    applier.Apply(node, edits);
    if (read()->IsEnabled() || read()->GetFogEmissive().y != 0.25F
      || read()->GetSortPriority() != -5) {
      throw std::runtime_error("Local fog volume property edits were not applied");
    }

    const auto invalid = std::vector {
      entry(LocalFogVolumeField::kRadialFogExtinction, 9.0F),
      entry(LocalFogVolumeField::kFogAlbedoR, 2.0F),
    };
    bool rejected = false;
    try {
      applier.Apply(node, invalid);
    } catch (const std::invalid_argument&) {
      rejected = true;
    }
    if (!rejected || read()->GetRadialFogExtinction() != 2.0F) {
      throw std::runtime_error("Invalid local fog volume edit was not rejected atomically");
    }

    // The generated range ends at 0.999: the boundary is accepted and a value
    // above it is refused, never clamped by the setter.
    applier.Apply(node, std::vector { entry(LocalFogVolumeField::kFogPhaseG, 0.999F) });
    if (read()->GetFogPhaseG() != 0.999F) {
      throw std::runtime_error("The fog phase boundary was not accepted");
    }
    for (const float outside : { 0.9995F, 1.0F, -0.0001F }) {
      bool refused = false;
      try {
        applier.Apply(node, std::vector { entry(LocalFogVolumeField::kFogPhaseG, outside) });
      } catch (const std::invalid_argument&) {
        refused = true;
      }
      if (!refused || read()->GetFogPhaseG() != 0.999F) {
        throw std::runtime_error("A fog phase outside the generated range was accepted");
      }
    }

    // A value of another type than its field's schema type never reaches an
    // applier: the command refuses it.
    for (const auto& mistyped : { entry(LocalFogVolumeField::kSortPriority, 3.0F),
           entry(LocalFogVolumeField::kEnabled, std::int32_t { 1 }),
           entry(LocalFogVolumeField::kFogPhaseG, true) }) {
      bool refused = false;
      try {
        SetPropertiesCommand(node.GetHandle(), { mistyped });
      } catch (const std::invalid_argument&) {
        refused = true;
      }
      if (!refused) {
        throw std::runtime_error("A value of another type than its field's was accepted");
      }
    }

    DetachLocalFogVolumeCommand(node.GetHandle()).Execute(context);
    if (read() != nullptr) {
      throw std::runtime_error("Detach left the local fog volume attached");
    }
    return {};
  } catch (const std::exception& error) {
    return NativeFailure(error.what());
  }
}

} // namespace

#pragma managed

using namespace Microsoft::VisualStudio::TestTools::UnitTesting;

namespace {

auto NativeMessage(const NativeStatus& status) -> System::String^
{
  return gcnew System::String(
    status.error_message != nullptr ? status.error_message : "");
}

auto AssertSucceeded(const NativeStatus& status) -> void
{
  Assert::IsTrue(status.succeeded, NativeMessage(status));
}

} // namespace

namespace InteropTests {

[TestClass]
public ref class EnvironmentCommandCliTests {
public:
  [TestMethod]
  void LocalFogVolumesAttachEditAndDetachAtomically()
  {
    AssertSucceeded(RunLocalFogVolumeContracts());
  }

  [TestMethod]
  void PropertyAppliersAndAttachCommandsFollowTheGeneratedRanges()
  {
    AssertSucceeded(RunGeneratedRangeContracts());
  }

  [TestMethod]
  void AttachCommandsAndAppliersRefuseInvalidCandidates()
  {
    AssertSucceeded(RunAttachAndCrossFieldContracts());
  }

  [TestMethod]
  void AuthoredFogReachesTheSceneAndRejectsNonFiniteValues()
  {
    AssertSucceeded(RunAuthoredFogContracts());
  }

  [TestMethod]
  void ExposureEditsPreservePhysicalValuesAndRejectInvalidCandidates()
  {
    AssertSucceeded(RunExposureEditContracts());
  }

  [TestMethod]
  void SkySphereAndSkyLightReachTheSceneAndRejectInvalidValues()
  {
    AssertSucceeded(RunSkyContracts());
  }

  [TestMethod]
  void SolidBackgroundPreservesColorAndAtmosphereIndependence()
  {
    BackgroundSnapshot snapshot;
    RunBackgroundContract(snapshot);
    AssertSucceeded(snapshot.status);
    Assert::IsTrue(snapshot.exists);
    Assert::IsTrue(snapshot.presentation_source);
    Assert::IsTrue(snapshot.hdr_sky_preserved);
    Assert::IsTrue(snapshot.excluded_from_reflections);
    Assert::IsTrue(snapshot.atmosphere_takes_precedence);
    Assert::IsTrue(snapshot.atmosphere_disabled);
    Assert::IsTrue(snapshot.preserved_after_atmosphere_cycle);
    Assert::IsTrue(snapshot.invalid_rejected);
    Assert::AreEqual(0.25F, snapshot.red, 0.0001F);
    Assert::AreEqual(0.5F, snapshot.green, 0.0001F);
    Assert::AreEqual(0.75F, snapshot.blue, 0.0001F);
  }

  [TestMethod]
  void ExecuteWithMissingSceneIsNoOp()
  {
    AssertSucceeded(RunExecuteWithMissingSceneIsNoOp());
  }

  [TestMethod]
  void EnabledAtmosphereCreatesRuntimeEnvironmentWithAuthoredValues()
  {
    EnvironmentSnapshot snapshot {};
    RunEnabledAtmosphereCreatesRuntimeEnvironmentWithAuthoredValues(snapshot);

    AssertSucceeded(snapshot.status);
    Assert::IsTrue(snapshot.environment_exists);
    Assert::IsTrue(snapshot.sky_exists);
    Assert::IsTrue(snapshot.sky_enabled);
    Assert::IsFalse(snapshot.sky_sun_disk_enabled);
    Assert::AreEqual(6400000.0F, snapshot.sky_planet_radius_m, 0.0001F);
    Assert::AreEqual(90000.0F, snapshot.sky_atmosphere_height_m, 0.0001F);
    Assert::AreEqual(0.2F, snapshot.sky_ground_albedo_y, 0.0001F);
    Assert::AreEqual(7000.0F, snapshot.sky_rayleigh_scale_height_m, 0.0001F);
    Assert::AreEqual(1400.0F, snapshot.sky_mie_scale_height_m, 0.0001F);
    Assert::AreEqual(0.7F, snapshot.sky_mie_anisotropy, 0.0001F);
    Assert::AreEqual(1.1F, snapshot.sky_luminance_factor_x, 0.0001F);
    Assert::AreEqual(1.1F, snapshot.sky_aerial_luminance_factor_x, 0.0001F);
    Assert::AreEqual(1.2F, snapshot.sky_aerial_distance_scale, 0.0001F);
    Assert::AreEqual(0.8F, snapshot.sky_aerial_scattering_strength, 0.0001F);
    Assert::AreEqual(40.0F, snapshot.sky_aerial_start_depth_m, 0.0001F);
    Assert::AreEqual(0.6F, snapshot.sky_height_fog_contribution, 0.0001F);
    Assert::AreEqual(1.0F, snapshot.sky_trace_sample_count_scale, 0.0001F);
    Assert::AreEqual(-90.0F, snapshot.sky_min_light_elevation_deg, 0.0001F);
    Assert::IsTrue(snapshot.sky_render_in_main_pass);

    Assert::IsTrue(snapshot.sky_light_exists);
    Assert::IsTrue(snapshot.sky_light_enabled);
    Assert::IsTrue(snapshot.sky_light_affects_reflections);

    Assert::IsTrue(snapshot.post_exists);
    Assert::AreEqual(
      static_cast<int>(oxygen::engine::ToneMapper::kReinhard),
      snapshot.tone_mapper);
    Assert::AreEqual(
      static_cast<int>(oxygen::engine::ExposureMode::kManualCamera),
      snapshot.exposure_mode);
    Assert::IsFalse(snapshot.exposure_enabled);
    Assert::AreEqual(1.25F, snapshot.exposure_compensation_ev, 0.0001F);
    Assert::AreEqual(11.0F, snapshot.exposure_key, 0.0001F);
    Assert::AreEqual(5.5F, snapshot.manual_exposure_ev, 0.0001F);
    Assert::AreEqual(-3.0F, snapshot.auto_exposure_min_ev, 0.0001F);
    Assert::AreEqual(14.0F, snapshot.auto_exposure_max_ev, 0.0001F);
    Assert::AreEqual(4.0F, snapshot.auto_exposure_speed_up, 0.0001F);
    Assert::AreEqual(2.0F, snapshot.auto_exposure_speed_down, 0.0001F);
    Assert::AreEqual(static_cast<int>(oxygen::engine::MeteringMode::kSpot),
      snapshot.auto_exposure_metering_mode);
    Assert::AreEqual(0.2F, snapshot.auto_exposure_low_percentile, 0.0001F);
    Assert::AreEqual(0.8F, snapshot.auto_exposure_high_percentile, 0.0001F);
    Assert::AreEqual(
      -10.0F, snapshot.auto_exposure_min_log_luminance, 0.0001F);
    Assert::AreEqual(
      20.0F, snapshot.auto_exposure_log_luminance_range, 0.0001F);
    Assert::AreEqual(
      0.25F, snapshot.auto_exposure_target_luminance, 0.0001F);
    Assert::AreEqual(
      0.4F, snapshot.auto_exposure_spot_meter_radius, 0.0001F);
    Assert::AreEqual(0.35F, snapshot.auto_exposure_black_influence, 0.0001F);
    Assert::AreEqual(2.5F, snapshot.auto_exposure_transition_distance_ev, 0.0001F);
    Assert::IsTrue(snapshot.exposure_curve_preserved);
    Assert::AreEqual(0.7F, snapshot.bloom_intensity, 0.0001F);
    Assert::AreEqual(1.5F, snapshot.bloom_threshold, 0.0001F);
    Assert::AreEqual(0.9F, snapshot.saturation, 0.0001F);
    Assert::AreEqual(1.1F, snapshot.contrast, 0.0001F);
    Assert::AreEqual(0.3F, snapshot.vignette_intensity, 0.0001F);
    Assert::AreEqual(2.4F, snapshot.display_gamma, 0.0001F);
  }

  [TestMethod]
  void DisabledAtmosphereDoesNotCreateMissingAtmosphere()
  {
    EnvironmentSnapshot snapshot {};
    RunDisabledAtmosphereDoesNotCreateMissingAtmosphere(snapshot);

    AssertSucceeded(snapshot.status);
    Assert::IsTrue(snapshot.environment_exists);
    Assert::IsFalse(snapshot.sky_exists);
    Assert::IsTrue(snapshot.sky_light_exists);
    Assert::IsTrue(snapshot.sky_light_enabled);
    Assert::IsTrue(snapshot.post_exists);
    Assert::AreEqual(static_cast<int>(oxygen::engine::ExposureMode::kManual),
      snapshot.exposure_mode);
    Assert::AreEqual(
      oxygen::engine::kExposureCalibrationKey, snapshot.exposure_key, 0.0001F);
    Assert::AreEqual(13.0F, snapshot.manual_exposure_ev, 0.0001F);
    Assert::IsTrue(snapshot.fog_exists);
    Assert::IsFalse(snapshot.fog_enabled);
  }

  [TestMethod]
  void ExistingAtmosphereCanBeDisabledAndReEnabled()
  {
    ExistingAtmosphereSnapshot snapshot {};
    RunExistingAtmosphereCanBeDisabledAndReEnabled(snapshot);

    AssertSucceeded(snapshot.status);
    Assert::IsFalse(snapshot.disabled_enabled_value);
    Assert::AreEqual(oxygen::engine::atmos::kDefaultPlanetRadiusM,
      snapshot.disabled_planet_radius_m, 0.0001F);
    Assert::IsTrue(snapshot.reenabled_value);
    Assert::AreEqual(
      100000.0F, snapshot.reenabled_atmosphere_height_m, 0.0001F);
    Assert::AreEqual(
      100.0F, snapshot.reenabled_aerial_start_depth_m, 0.0001F);
    Assert::AreEqual(
      static_cast<int>(oxygen::scene::environment::
          SkyAtmosphereTransformMode::kPlanetTopAtAbsoluteWorldOrigin),
      snapshot.reenabled_transform_mode);
    Assert::IsTrue(snapshot.reenabled_render_in_main_pass);
  }

  [TestMethod]
  void AttachDirectionalSunConfiguresAtmosphereLightRole()
  {
    DirectionalLightSnapshot snapshot {};
    RunAttachDirectionalSunConfiguresAtmosphereLightRole(snapshot);

    AssertSucceeded(snapshot.status);
    Assert::IsTrue(snapshot.has_light);
    Assert::AreEqual(
      static_cast<int>(oxygen::scene::AtmosphereLightSlot::kPrimary),
      snapshot.atmosphere_slot);
    Assert::IsTrue(snapshot.per_pixel_transmittance);
    Assert::AreEqual(0.95F, snapshot.disk_luminance_scale_y, 0.0001F);
  }

  [TestMethod]
  void AttachDirectionalNonSunClearsAtmosphereLightRole()
  {
    DirectionalLightSnapshot snapshot {};
    RunAttachDirectionalNonSunClearsAtmosphereLightRole(snapshot);

    AssertSucceeded(snapshot.status);
    Assert::IsTrue(snapshot.has_light);
    Assert::AreEqual(
      static_cast<int>(oxygen::scene::AtmosphereLightSlot::kNone),
      snapshot.atmosphere_slot);
    Assert::IsFalse(snapshot.per_pixel_transmittance);
    Assert::AreEqual(1.0F, snapshot.disk_luminance_scale_y, 0.0001F);
  }

  [TestMethod]
  void SetPropertiesNodeFlagsApplyLocalValues()
  {
    NodeFlagsSnapshot snapshot {};
    RunSetPropertiesNodeFlagsApplyLocalValues(snapshot);

    AssertSucceeded(snapshot.status);
    Assert::IsTrue(snapshot.is_static);
    Assert::IsFalse(snapshot.ray_casting_selectable);
    Assert::IsTrue(snapshot.ignore_parent_transform);
    Assert::AreEqual(11.0F, snapshot.composed_world_x, 0.0001F);
    Assert::AreEqual(1.0F, snapshot.ignored_parent_world_x, 0.0001F);
  }

  [TestMethod]
  void SetPropertiesNodeFlagSourceModes()
  {
    NodeFlagSourcesSnapshot snapshot {};
    RunSetPropertiesNodeFlagSourceModes(snapshot);

    AssertSucceeded(snapshot.status);
    Assert::IsTrue(snapshot.inherit_root_visible);
    Assert::IsTrue(snapshot.inherit_root_casts);
    Assert::IsTrue(snapshot.inherit_child_inherits);
    Assert::IsFalse(snapshot.inherit_child_of_hidden_visible);
    Assert::IsFalse(snapshot.inherit_child_of_off_casts);
    Assert::IsTrue(snapshot.local_child_of_hidden_visible);
    Assert::IsTrue(snapshot.invalid_mode_rejected);
    Assert::IsTrue(snapshot.invalid_mode_preserved);
  }

  [TestMethod]
  void SetPropertiesDirectionalLightEditInvalidatesResolvedSun()
  {
    DirectionalLightPropertySnapshot snapshot {};
    RunSetPropertiesDirectionalLightEditInvalidatesResolvedSun(snapshot);

    AssertSucceeded(snapshot.status);
    Assert::IsFalse(snapshot.primary_sun_resolved_before);
    Assert::IsTrue(snapshot.primary_sun_resolved_after);
    Assert::IsTrue(snapshot.per_pixel_transmittance);
    Assert::AreEqual(1, snapshot.atmosphere_slot);
    Assert::IsTrue(snapshot.invalid_edit_preserved);
    Assert::AreEqual(90000.0F, snapshot.intensity_lux, 0.0001F);
  }
};

} // namespace InteropTests
