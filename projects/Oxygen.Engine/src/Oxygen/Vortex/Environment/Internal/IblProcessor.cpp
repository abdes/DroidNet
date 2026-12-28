//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <new>
#include <numbers>
#include <optional>
#include <ratio>
#include <string>
#include <unordered_map>
#include <utility>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Base/ScopeGuard.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Vortex/Diagnostics/DiagnosticsService.h>
#include <Oxygen/Vortex/Diagnostics/DiagnosticsTypes.h>
#include <Oxygen/Vortex/Environment/Internal/AtmosphereState.h>
#include <Oxygen/Vortex/Environment/Internal/CapturedSkySource.h>
#include <Oxygen/Vortex/Environment/Internal/IblGpuProcessor.h>
#include <Oxygen/Vortex/Environment/Internal/IblGpuValidation.h>
#include <Oxygen/Vortex/Environment/Internal/IblProcessor.h>
#include <Oxygen/Vortex/Environment/Internal/IblWorkBudget.h>
#include <Oxygen/Vortex/Environment/Passes/IblProbePass.h>
#include <Oxygen/Vortex/Environment/Types/EnvironmentProbeState.h>
#include <Oxygen/Vortex/Environment/Types/IblCaptureLease.h>
#include <Oxygen/Vortex/Environment/Types/SkyLightEnvironmentModel.h>
#include <Oxygen/Vortex/Environment/Types/StaticSkyLightProducts.h>
#include <Oxygen/Vortex/Internal/GpuTimelineAccess.h>
#include <Oxygen/Vortex/RenderContext.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/Resources/CubeIlluminance.h>
#include <Oxygen/Vortex/Resources/ResidentTextures.h>
#include <Oxygen/Vortex/Resources/TextureResidency.h>
#include <Oxygen/Vortex/Types/EnvironmentStaticData.h>
#include <Oxygen/Vortex/Types/SkyLightRuntimeState.h>

namespace oxygen::vortex::environment::internal {

namespace {
  auto MakePublishedState(const IblGpuProducts& product,
    const StaticSkyLightProductKey& key, const bool enabled)
    -> EnvironmentProbeState
  {
    auto result = EnvironmentProbeState {};
    result.probes = {
      .environment_map_srv = product.processed_srv,
      .diffuse_sh_srv = product.diffuse_sh_srv,
      .prefiltered_map_srv = product.specular_srv,
      .probe_revision = product.revision,
      .product_metadata_srv = product.metadata_srv,
    };
    result.static_sky_light = {
      .key = key,
      .processed_cubemap_srv = product.processed_srv,
      .diffuse_irradiance_sh_srv = product.diffuse_sh_srv,
      .prefiltered_cubemap_srv = product.specular_srv,
      .processed_cubemap_max_mip = product.maximum_mip,
      .prefiltered_cubemap_max_mip = product.maximum_mip,
      .product_revision = product.revision,
      .status = enabled ? StaticSkyLightProductStatus::kValidCurrentKey
                        : StaticSkyLightProductStatus::kDisabled,
    };
    result.valid = true;
    result.flags = kEnvironmentProbeStateFlagResourcesValid;
    return result;
  }

  //! Why the sky light has no image-based lighting, for people reading logs.
  constexpr auto UnavailableMessage(
    const StaticSkyLightUnavailableReason reason) -> const char*
  {
    switch (reason) {
    case StaticSkyLightUnavailableReason::kMissingCubemap:
      return "the specified-cubemap source has no cubemap";
    case StaticSkyLightUnavailableReason::kResourceResolveFailed:
      return "its cubemap failed to load";
    case StaticSkyLightUnavailableReason::kNotTextureCube:
      return "its cubemap is not a six-face cube texture";
    case StaticSkyLightUnavailableReason::kUnsupportedFormat:
      return "its cubemap is not a float (HDR) format; LDR radiance cannot "
             "light the scene";
    case StaticSkyLightUnavailableReason::kProcessingFailed:
      return "IBL processing failed";
    case StaticSkyLightUnavailableReason::kNone:
    case StaticSkyLightUnavailableReason::kGpuProductsPending:
      break;
    }
    return "its cubemap is not resident yet";
  }

  //! Largest processed face for a cube source.
  constexpr std::uint32_t kMaximumCubeFaceSize = 256U;

  //! Folds a cube's texture revision into the captured sky identity.
  constexpr auto CombineRevision(
    const std::uint64_t capture, const std::uint64_t content) -> std::uint64_t
  {
    return capture
      ^ (content + 0x9E3779B97F4A7C15ULL + (capture << 6U) + (capture >> 2U));
  }
} // namespace

struct IblProcessor::Cache {
  struct SceneCache {
    std::weak_ptr<const scene::Scene> scene;
    std::unique_ptr<IblGpuProcessor> processor;
    std::unique_ptr<CapturedSkySource> captured;
    std::shared_ptr<const IblGpuProducts> published;
    StaticSkyLightProductKey key;
    StaticSkyLightProductKey desired_key;
    frame::SequenceNumber published_frame;
    std::uint32_t candidate_revision {};
    //! The cube that the sky light reads, also while it is on its way.
    resources::TextureHold cube;
    std::uint32_t source {};
    bool enabled { false };
    bool empty_capture { false };
    double cpu_update_ms {};
    std::shared_ptr<IblGpuJob> candidate;
    StaticSkyLightProductKey candidate_key;
    frame::SequenceNumber candidate_frame;
    scene::AuthoredRevision authored_revision;
    frame::SequenceNumber last_frame;
    RefreshState frame_result;
    bool has_frame { false };
    bool retry_immediate { false };
    std::unique_ptr<IblGpuValidation> validation;
    bool validation_allocation_failed { false };
    StaticSkyLightUnavailableReason logged_reason {
      StaticSkyLightUnavailableReason::kNone,
    };
    content::ResourceKey logged_uncalibrated;
  };
  std::unordered_map<std::uint64_t, SceneCache> scenes;
  std::unique_ptr<IblBrdfResources> brdf;
  std::shared_ptr<const IblGpuProducts> published;
  std::uint32_t revision {};
  std::uint64_t active_scene_lifetime {};
  bool publication_invalidated { false };
  std::shared_ptr<IblWorkBudget> budget { std::make_shared<IblWorkBudget>() };
  //! Held while IBL work is pending, so the budget gets GPU timing.
  GpuTimelineLease timing_lease;
  bool recorded_work { false };
  std::optional<frame::SequenceNumber> diagnostics_frame;
};

IblProcessor::IblProcessor(Renderer& renderer)
  : renderer_(renderer)
  , cache_(std::make_unique<Cache>())
{
  vortex::internal::GpuTimelineAccess { renderer_.GetDiagnosticsService() }
    .AddSink(cache_->budget);
}
IblProcessor::~IblProcessor() { cache_->budget->Close(); }

auto IblProcessor::OnFrameStart(const frame::SequenceNumber sequence) -> bool
{
  if (!cache_->recorded_work) {
    cache_->timing_lease.Release();
  }
  cache_->recorded_work = false;
  RetireExpiredScenes();
  // Embedded/offscreen views may start the same scene renderer more than once
  // in a frame. Poll and request metadata only on its first frame entry.
  if (cache_->diagnostics_frame == sequence) {
    return std::exchange(cache_->publication_invalidated, false);
  }
  cache_->diagnostics_frame = sequence;
  auto& diagnostics = renderer_.GetDiagnosticsService();
  const bool collect = HasAnyFeature(
    diagnostics.GetEnabledFeatures(), DiagnosticsFeature::kFrameLedger);
  for (auto& [lifetime, scene] : cache_->scenes) {
    try {
      // Drain already requested observations even when collection is disabled.
      if (scene.validation) {
        for (const auto& observed : scene.validation->Poll()) {
          if (!observed || observed->status == SkyLightGpuValidation::kValid) {
            continue;
          }
          const bool invalid
            = observed->status == SkyLightGpuValidation::kInvalid;
          diagnostics.ReportIssue({
            .severity = invalid ? DiagnosticsSeverity::kError
                                : DiagnosticsSeverity::kWarning,
            .code = invalid ? "ibl.gpu-invalid" : "ibl.readback-unavailable",
            .message = std::string(invalid
                           ? "Invalid GPU sky-light generation "
                           : "Readback unavailable for sky-light generation ")
              + std::to_string(observed->revision) + " in scene "
              + std::to_string(lifetime)
              + (invalid ? ". Its lighting contribution is zero." : "."),
            .pass_name = "Vortex.Diagnostics.IBL.Metadata",
            .product_name = "SkyLight",
          });
        }
      }
      if (!collect || !scene.published || !scene.processor
        || !scene.processor->IsOpen()) {
        continue;
      }
      try {
        if (!scene.validation) {
          scene.validation_allocation_failed = true;
          scene.validation
            = std::make_unique<IblGpuValidation>(renderer_.GetGraphics());
          scene.validation_allocation_failed = false;
        }
        scene.validation->Request(*scene.published, diagnostics);
      } catch (const std::bad_alloc&) { // NOLINT(bugprone-empty-catch)
        // Diagnostic allocation does not alter the accepted lighting products.
      }
      if (!scene.validation
        || scene.validation->Inspect(*scene.published, collect).gpu_validation
          == SkyLightGpuValidation::kUnavailable) {
        diagnostics.ReportIssue({
          .severity = DiagnosticsSeverity::kWarning,
          .code = "ibl.readback-unavailable",
          .message = "GPU sky-light validation unavailable for scene "
            + std::to_string(lifetime),
          .pass_name = "Vortex.Diagnostics.IBL.Metadata",
          .product_name = "SkyLight",
        });
      }
    } catch (const std::bad_alloc&) { // NOLINT(bugprone-empty-catch)
      // Reporting an unavailable diagnostic must not reject a healthy frame.
    }
  }
  // An execution-uncertain diagnostic submission closes the same Nexus pool
  // as any other reader. Invalidate that publication before view preparation.
  RetireExpiredScenes();
  return std::exchange(cache_->publication_invalidated, false);
}

auto IblProcessor::RetireExpiredScenes() -> void
{
  auto& cache = *cache_;
  if (cache.published && !GetPublishedProducts()) {
    cache.publication_invalidated = true;
    cache.published.reset();
  }
  std::erase_if(cache.scenes, [](const auto& entry) -> bool {
    return entry.first != 0U && entry.second.scene.expired();
  });
}

auto IblProcessor::RefreshPersistentProbes(
  const EnvironmentProbeState& current, const bool changed) -> RefreshState
{
  const auto result = IblProbePass {}.Refresh(current, changed);
  return {
    .requested = result.requested,
    .refreshed = result.refreshed,
    .probe_state = result.probe_state,
  };
}

auto IblProcessor::GetPublishedProducts() const
  -> std::shared_ptr<const IblGpuProducts>
{
  const auto found = cache_->scenes.find(cache_->active_scene_lifetime);
  if (found == cache_->scenes.end()
    || (found->first != 0U && found->second.scene.expired())
    || (found->second.processor && !found->second.processor->IsOpen())) {
    return {};
  }
  return cache_->published;
}

auto IblProcessor::GetCachedSceneCount() const -> std::size_t
{
  return cache_->scenes.size();
}

auto IblProcessor::InspectState(const std::uint64_t scene_lifetime) const
  -> SkyLightRuntimeState
{
  const auto found = cache_->scenes.find(scene_lifetime);
  if (found == cache_->scenes.end()
    || (scene_lifetime != 0U && found->second.scene.expired())) {
    return {};
  }
  const auto& cached = found->second;
  const auto& state = cached.frame_result.probe_state;
  const bool open = cached.processor && cached.processor->IsOpen();
  auto result = SkyLightRuntimeState {
    .observed = cached.has_frame,
    .enabled = cached.enabled,
    .usable = state.valid && open && cached.published != nullptr,
    .empty_capture = cached.empty_capture,
    .source = cached.source,
    .source_cubemap = cached.desired_key.source_cubemap,
    .scene_lifetime = scene_lifetime,
    .frame_sequence = cached.last_frame,
    .published_source_revision = cached.key.source_revision,
    .desired_source_revision = cached.desired_key.source_revision,
    .published_revision = cached.published ? cached.published->revision : 0U,
    .building_revision = cached.candidate ? cached.candidate_revision : 0U,
    .face_size = cached.published ? cached.key.output_face_size : 0U,
    .source_age_frames = cached.published && cached.key != cached.desired_key
      ? cached.last_frame - cached.published_frame
      : frame::Count { 0U },
    .cpu_update_ms = cached.cpu_update_ms,
    .status = state.static_sky_light.status,
    .unavailable_reason = state.static_sky_light.unavailable_reason,
  };
  if (cached.processor && !open) {
    result.status = StaticSkyLightProductStatus::kUnavailable;
    result.unavailable_reason
      = StaticSkyLightUnavailableReason::kProcessingFailed;
    result.building_revision = 0U;
  }
  if (!result.usable) {
    result.published_revision = 0U;
    result.published_source_revision = 0U;
    result.face_size = 0U;
    result.source_age_frames = frame::Count { 0U };
  }
  if (result.usable) {
    const bool collect
      = HasAnyFeature(renderer_.GetDiagnosticsService().GetEnabledFeatures(),
        DiagnosticsFeature::kFrameLedger);
    auto validation = SkyLightRuntimeState {};
    if (cached.validation) {
      validation = cached.validation->Inspect(*cached.published, collect);
    } else if (cached.validation_allocation_failed) {
      validation.gpu_validation = SkyLightGpuValidation::kUnavailable;
    } else {
      validation.gpu_validation = collect
        ? SkyLightGpuValidation::kPending
        : SkyLightGpuValidation::kNotRequested;
    }
    result.gpu_validation = validation.gpu_validation;
    result.validated_revision = validation.validated_revision;
    result.last_failed_gpu_revision = validation.last_failed_gpu_revision;
    result.source_radiance_scale = validation.source_radiance_scale;
    result.average_brightness = validation.average_brightness;
  }
  return result;
}

auto IblProcessor::GetTimingSampleCount() const -> std::uint64_t
{
  return cache_->budget->SampleCount();
}

auto IblProcessor::GetActivePoolStats() const -> IblGpuProcessor::Stats
{
  const auto found = cache_->scenes.find(cache_->active_scene_lifetime);
  return found != cache_->scenes.end() && found->second.processor
    ? found->second.processor->GetStats()
    : IblGpuProcessor::Stats {};
}

auto IblProcessor::AcquireCapture(
  const std::shared_ptr<const IblGpuProducts>& products)
  -> Result<IblCaptureLease, IblCaptureError>
{
  RetireExpiredScenes();
  if (!products) {
    return Err(IblCaptureError::kUnavailable);
  }
  return products->AcquireCapture();
}

auto IblProcessor::RefreshSkyLightProducts(const EnvironmentProbeState& current,
  RenderContext& ctx, const StableAtmosphereState& stable,
  const GpuFogParams& fog,
  const observer_ptr<resources::TextureResidency> textures) -> RefreshState
try {
  auto& cache = *cache_;
  const auto scene = ctx.GetScene();
  const auto lifetime = scene ? scene->GetLifetimeId().get() : 0U;
  // No other scene's product can escape a failed current-scene update.
  cache.published.reset();
  // This refresh returns the replacement probe state to the caller.
  cache.publication_invalidated = false;
  RetireExpiredScenes();
  cache.active_scene_lifetime = lifetime;
  auto& scene_cache = cache.scenes[lifetime];
  if (scene) {
    scene_cache.scene = scene->weak_from_this();
  }
  const auto& light = stable.view_products.sky_light;
  auto next = EnvironmentProbeState {};
  next.probes.probe_revision = current.probes.probe_revision;
  const auto unavailable
    = [&](const StaticSkyLightUnavailableReason reason) -> RefreshState {
    // A pending upload resolves by itself; every other reason leaves the scene
    // without image-based lighting until its author changes something.
    if (reason != StaticSkyLightUnavailableReason::kGpuProductsPending) {
      const auto message = std::string("Sky light has no image-based "
                                       "lighting in scene ")
        + std::to_string(lifetime) + ": " + UnavailableMessage(reason) + ".";
      renderer_.GetDiagnosticsService().ReportIssue({
        .severity = DiagnosticsSeverity::kWarning,
        .code = "ibl.unavailable",
        .message = message,
        .pass_name = "Vortex.Environment.IBL",
        .product_name = "SkyLight",
      });
      if (scene_cache.logged_reason != reason) {
        LOG_F(WARNING, "{}", message);
        scene_cache.logged_reason = reason;
      }
    }
    scene_cache.candidate.reset();
    scene_cache.retry_immediate = true;
    next.static_sky_light.status = StaticSkyLightProductStatus::kUnavailable;
    next.static_sky_light.unavailable_reason = reason;
    next.flags = kEnvironmentProbeStateFlagUnavailable;
    scene_cache.frame_result
      = { .requested = true, .refreshed = false, .probe_state = next };
    return scene_cache.frame_result;
  };
  if (scene_cache.processor && !scene_cache.processor->IsOpen()) {
    scene_cache.enabled = light.enabled;
    scene_cache.source = light.source;
    scene_cache.empty_capture = false;
    scene_cache.desired_key = {
      .source_cubemap = light.source == kSkyLightSourceSpecifiedCubemap
        ? light.cubemap_resource
        : content::ResourceKey {},
      .source_revision
      = light.enabled && light.source == kSkyLightSourceCapturedScene
        ? HashSkyCaptureInputs(stable)
        : 0U,
    };
    scene_cache.last_frame = ctx.frame_sequence;
    scene_cache.has_frame = true;
    scene_cache.cpu_update_ms = 0.0;
    return unavailable(StaticSkyLightUnavailableReason::kProcessingFailed);
  }
  if (scene_cache.has_frame && scene_cache.last_frame == ctx.frame_sequence) {
    if (scene_cache.frame_result.probe_state.valid) {
      cache.published = scene_cache.published;
    }
    return {
      .requested = false,
      .refreshed = false,
      .probe_state = scene_cache.frame_result.probe_state,
    };
  }
  const auto cpu_begin = std::chrono::steady_clock::now();
  const ScopeGuard cpu_time([&] noexcept -> void {
    scene_cache.cpu_update_ms = std::chrono::duration<double, std::milli>(
      std::chrono::steady_clock::now() - cpu_begin)
                                  .count();
  });
  scene_cache.enabled = light.enabled;
  scene_cache.source = light.source;
  scene_cache.empty_capture = false;
  const bool resumed = scene_cache.has_frame
    && ctx.frame_sequence != scene_cache.last_frame + frame::Count { 1U };
  const bool authoring
    = stable.authored_revision != scene_cache.authored_revision;
  scene_cache.authored_revision = stable.authored_revision;
  scene_cache.last_frame = ctx.frame_sequence;
  scene_cache.has_frame = true;
  const bool retry_immediate = scene_cache.retry_immediate;
  // Until source resolution classifies this update, failure cannot reuse an
  // earlier source as the result of an authoring or structural replacement.
  scene_cache.retry_immediate = true;
  const bool specified = light.source == kSkyLightSourceSpecifiedCubemap;
  // Without an authored atmosphere a captured scene reads the Sky Sphere, as
  // a scene-level choice: per-view backdrop overrides never change lighting.
  const auto& sky_sphere = stable.sky_sphere;
  const bool captured_sky_sphere = !specified
    && !stable.view_products.atmosphere.enabled && sky_sphere.enabled
    && (sky_sphere.solid_color || sky_sphere.cubemap_resource.get() != 0U);
  auto cube_resource = content::ResourceKey {};
  if (specified) {
    cube_resource = light.cubemap_resource;
  } else if (captured_sky_sphere && !sky_sphere.solid_color) {
    cube_resource = sky_sphere.cubemap_resource;
  }
  const bool cube_source
    = light.enabled && (specified || cube_resource.get() != 0U);
  const auto capture_hash = light.enabled ? HashSkyCaptureInputs(stable) : 0U;
  // A specified cubemap is identified by its content and calibration; a
  // captured cube by the capture inputs, which include its calibration, and
  // its content.
  const auto cube_revision = [&](const std::uint64_t content) -> std::uint64_t {
    return CombineRevision(specified
        ? std::uint64_t { std::bit_cast<std::uint32_t>(light.illuminance_lux) }
        : capture_hash,
      content);
  };
  auto key = StaticSkyLightProductKey {
    .source_cubemap = cube_resource,
    .source_revision = capture_hash,
    .output_face_size = 128U,
    .source_format_class = light.enabled ? light.source : 0xFFFFFFFFU,
    .source_rotation_radians
    = light.enabled && light.source == kSkyLightSourceSpecifiedCubemap
      ? light.source_cubemap_angle_radians
      : 0.0F,
    .lower_hemisphere_solid_color = light.lower_hemisphere_is_solid_color,
    .lower_hemisphere_color = light.lower_hemisphere_color,
    .lower_hemisphere_blend_alpha = light.lower_hemisphere_blend_alpha,
  };
  if (!light.enabled) {
    key = { .output_face_size = 128U, .source_format_class = 0xFFFFFFFFU };
  }
  scene_cache.desired_key = key;
  if (cube_source) {
    scene_cache.desired_key.source_revision = 0U;
  }
  if (!cube_source) {
    scene_cache.cube.reset();
  }
  resources::TextureHold resident;
  std::optional<float> cube_measured_lux;
  if (cube_source) {
    if (cube_resource.get() == 0U) {
      return unavailable(StaticSkyLightUnavailableReason::kMissingCubemap);
    }
    if (!textures) {
      return unavailable(
        StaticSkyLightUnavailableReason::kResourceResolveFailed);
    }
    scene_cache.cube = textures->Hold(cube_resource);
    using State = resources::ResidentTexture::State;
    const auto& cube = *scene_cache.cube;
    if (cube.state == State::kReady) {
      scene_cache.desired_key.source_revision
        = cube_revision(cube.revision.get());
      if (scene_cache.published
        && scene_cache.key.source_cubemap == key.source_cubemap
        && scene_cache.key.source_format_class == key.source_format_class
        && scene_cache.key.source_revision
          == scene_cache.desired_key.source_revision) {
        scene_cache.desired_key.output_face_size
          = scene_cache.key.output_face_size;
      }
    }
    // An unchanged resident descriptor also proves unchanged layout, so a
    // runtime edit that fails later may retain its prior products.
    if (scene_cache.published && !authoring && !resumed && !retry_immediate
      && scene_cache.key.source_cubemap == key.source_cubemap
      && scene_cache.key.source_format_class == key.source_format_class
      && cube.state == State::kReady
      && cube_revision(cube.revision.get())
        == scene_cache.key.source_revision) {
      scene_cache.retry_immediate = false;
    }
    if (cube.state != State::kReady) {
      return unavailable(cube.state == State::kFailed
          ? StaticSkyLightUnavailableReason::kResourceResolveFailed
          : StaticSkyLightUnavailableReason::kGpuProductsPending);
    }
    resident = scene_cache.cube;
    const auto& source_desc = resident->texture->GetDescriptor();
    if (source_desc.texture_type != TextureType::kTextureCube
      || source_desc.array_size != 6U) {
      return unavailable(StaticSkyLightUnavailableReason::kNotTextureCube);
    }
    switch (source_desc.format) {
    case Format::kRGBA16Float:
    case Format::kRGBA32Float:
    case Format::kBC6HFloatU:
    case Format::kBC6HFloatS:
    case Format::kR11G11B10Float:
    case Format::kR9G9B9E5Float:
      break;
    default:
      return unavailable(StaticSkyLightUnavailableReason::kUnsupportedFormat);
    }
    key.source_revision = cube_revision(resident->revision.get());
    // Lighting needs no more than kMaximumCubeFaceSize; the source is read
    // at the matching mip, so reducing the face averages rather than aliases.
    key.output_face_size
      = std::min(std::bit_floor(source_desc.width), kMaximumCubeFaceSize);
    cube_measured_lux = resident->cube_illuminance;
    const auto target_lux
      = specified ? light.illuminance_lux : sky_sphere.illuminance_lux;
    if (target_lux > 0.0F && !cube_measured_lux) {
      const auto message = std::string("Sky light cubemap ")
        + std::to_string(cube_resource.get()) + " in scene "
        + std::to_string(lifetime) + " is " + to_string(source_desc.format)
        + ", which cannot be measured: it lights the scene uncalibrated.";
      renderer_.GetDiagnosticsService().ReportIssue({
        .severity = DiagnosticsSeverity::kWarning,
        .code = "ibl.uncalibrated",
        .message = message,
        .pass_name = "Vortex.Environment.IBL",
        .product_name = "SkyLight",
      });
      if (scene_cache.logged_uncalibrated != cube_resource) {
        LOG_F(WARNING, "{}", message);
        scene_cache.logged_uncalibrated = cube_resource;
      }
    }
  }
  // Scales the source radiance to its calibrated illuminance. A solid color
  // of luminance L delivers pi * L upward.
  const auto measured_lux = !cube_source && captured_sky_sphere
    ? std::numbers::pi_v<float>
      * ((0.2126F * sky_sphere.solid_color_rgb.x)
        + (0.7152F * sky_sphere.solid_color_rgb.y)
        + (0.0722F * sky_sphere.solid_color_rgb.z))
    : cube_measured_lux.value_or(0.0F);
  const auto calibration = resources::CalibrationScale(
    specified ? light.illuminance_lux : sky_sphere.illuminance_lux,
    measured_lux);
  const bool changed = !scene_cache.published || scene_cache.key != key;
  scene_cache.desired_key = key;
  // The hold keeps the descriptor and the texture for the job.
  const auto resident_view = [&] -> IblCubeView {
    if (!resident) {
      return {};
    }
    return {
      .texture = resident->texture,
      .srv = resident->index,
      .owner = resident,
    };
  };
  constexpr auto capture_fog_flags = kGpuFogFlagEnabled
    | kGpuFogFlagHeightFogEnabled | kGpuFogFlagVisibleInRealTimeSkyCaptures;
  const bool empty_capture = light.source == kSkyLightSourceCapturedScene
    && !stable.view_products.atmosphere.enabled && !captured_sky_sphere
    && ((fog.flags & capture_fog_flags) != capture_fog_flags
      || (fog.primary_density <= 0.0F && fog.secondary_density <= 0.0F)
      || fog.max_opacity <= 0.0F);
  const bool structural = scene_cache.key.source_cubemap != key.source_cubemap
    || scene_cache.key.source_format_class != key.source_format_class
    || scene_cache.key.output_face_size != key.output_face_size;
  scene_cache.empty_capture = empty_capture;
  const bool immediate = !scene_cache.published || authoring || resumed
    || structural || !light.enabled || empty_capture || retry_immediate;
  if (immediate) {
    scene_cache.candidate.reset();
  }
  scene_cache.retry_immediate = immediate && changed;
  const bool requested = changed || scene_cache.candidate != nullptr;
  if (requested) {
    cache.recorded_work = true;
    if (!cache.timing_lease.IsActive()) {
      cache.timing_lease
        = vortex::internal::GpuTimelineAccess { renderer_
                                                  .GetDiagnosticsService() }
            .AcquireLease();
    }
  }
  bool snapshot_started = false;
  bool refreshed = false;
  const auto publish = [&](const std::shared_ptr<const IblGpuProducts>& product,
                         const StaticSkyLightProductKey& product_key) -> void {
    scene_cache.published = product;
    scene_cache.key = product_key;
    scene_cache.published_frame
      = immediate ? ctx.frame_sequence : scene_cache.candidate_frame;
    scene_cache.retry_immediate = false;
    scene_cache.logged_reason = StaticSkyLightUnavailableReason::kNone;
    refreshed = true;
  };
  const auto processing_failed = [&] -> RefreshState {
    if (immediate || !scene_cache.processor
      || !scene_cache.processor->IsOpen()) {
      return unavailable(StaticSkyLightUnavailableReason::kProcessingFailed);
    }
    scene_cache.candidate.reset();
    cache.published = scene_cache.published;
    next = MakePublishedState(*cache.published, scene_cache.key, light.enabled);
    next.flags |= kEnvironmentProbeStateFlagStale;
    next.static_sky_light.status
      = StaticSkyLightProductStatus::kRegeneratingCurrentKey;
    next.static_sky_light.unavailable_reason
      = StaticSkyLightUnavailableReason::kProcessingFailed;
    scene_cache.frame_result
      = { .requested = true, .refreshed = false, .probe_state = next };
    return scene_cache.frame_result;
  };
  if (changed && !scene_cache.candidate) {
    auto graphics = renderer_.GetGraphics();
    if (!graphics) {
      return processing_failed();
    }
    if (!scene_cache.processor) {
      auto processor = std::make_unique<IblGpuProcessor>(renderer_);
      auto captured = std::make_unique<CapturedSkySource>(renderer_);
      scene_cache.processor = std::move(processor);
      scene_cache.captured = std::move(captured);
    }
    scene_cache.processor->SetTimingContext(cache.budget, ctx.frame_sequence);
    if (!cache.brdf) {
      cache.brdf = std::make_unique<IblBrdfResources>(renderer_);
    }
    const auto brdf = cache.brdf->Prepare();
    if (!brdf) {
      return processing_failed();
    }
    const auto settings = IblProcessSettings {
      .face_size = key.output_face_size,
      .source_rotation_radians = key.source_rotation_radians,
      .source_scale = specified ? calibration : 1.0F,
      .lower_hemisphere_solid_color = key.lower_hemisphere_solid_color,
      .lower_hemisphere_color = { key.lower_hemisphere_color.x,
        key.lower_hemisphere_color.y, key.lower_hemisphere_color.z, },
      .lower_hemisphere_blend_alpha = key.lower_hemisphere_blend_alpha,
      .dispatch_tile_size = immediate ? 0U : 64U,
    };
    const auto revision
      = cache.revision == UINT32_MAX ? 1U : cache.revision + 1U;
    if (immediate) {
      const auto process
        = [&] -> std::expected<std::shared_ptr<const IblGpuProducts>,
                IblProcessError> {
        if (!light.enabled) {
          return scene_cache.processor->ProcessSky(
            {}, *brdf, settings, revision);
        }
        if (specified) {
          return scene_cache.processor->ProcessCubeView(resident->texture,
            resident->index, resident, *brdf, settings, revision);
        }
        return scene_cache.captured->Process(ctx, stable, fog,
          *scene_cache.processor, *brdf, settings, revision, resident_view(),
          calibration);
      };
      const auto result = process();
      if (!result) {
        return processing_failed();
      }
      publish(*result, key);
      cache.revision = revision;
    } else {
      const auto job = specified
        ? scene_cache.processor->BeginCubeView(resident->texture,
            resident->index, resident, *brdf, settings, revision)
        : scene_cache.captured->Begin(ctx, stable, fog, *scene_cache.processor,
            *brdf, settings, revision, resident_view(), calibration);
      if (job) {
        scene_cache.candidate = *job;
        scene_cache.candidate_key = key;
        scene_cache.candidate_frame = ctx.frame_sequence;
        scene_cache.candidate_revision = revision;
        snapshot_started = true;
        cache.revision = revision;
      } else {
        return processing_failed();
      }
    }
  }
  if (scene_cache.candidate) {
    scene_cache.processor->SetTimingContext(cache.budget, ctx.frame_sequence);
    const auto pending
      = scene_cache.processor->PendingDispatches(*scene_cache.candidate);
    // A candidate is to be complete within this many frames.
    constexpr auto kDeadline = frame::Count { 4U };
    constexpr auto kLastFrame = frame::Count { 1U };
    const auto age = ctx.frame_sequence - scene_cache.candidate_frame;
    const auto frames_left = age < kDeadline ? kDeadline - age : kLastFrame;
    double remaining_ms = 0.0;
    for (const auto& step : pending) {
      remaining_ms += cache.budget->Predict(step);
    }
    // Balance remaining work against the completion deadline. A delayed timing
    // sample must not turn a short candidate into a long series of tiny
    // batches.
    const auto allowance = std::max(IblWorkBudget::kFrameBudgetMs
        - (snapshot_started ? IblWorkBudget::kSnapshotReserveMs : 0.0),
      remaining_ms / static_cast<double>(frames_left.get()));
    const auto selection = cache.budget->Select(pending, allowance);
    const auto advanced = scene_cache.processor->Advance(scene_cache.candidate,
      frames_left == kLastFrame ? static_cast<std::uint32_t>(pending.size())
                                : selection.count);
    if (advanced && advanced->products) {
      publish(advanced->products, scene_cache.candidate_key);
      scene_cache.candidate.reset();
    } else if (!advanced) {
      return processing_failed();
    }
  }
  cache.published = scene_cache.published;
  next = MakePublishedState(*cache.published, scene_cache.key, light.enabled);
  if (scene_cache.key != key) {
    next.flags |= kEnvironmentProbeStateFlagStale;
    next.static_sky_light.status
      = StaticSkyLightProductStatus::kRegeneratingCurrentKey;
  }
  scene_cache.frame_result
    = { .requested = requested, .refreshed = refreshed, .probe_state = next };
  return scene_cache.frame_result;
} catch (const std::bad_alloc&) {
  const auto found = cache_->scenes.find(cache_->active_scene_lifetime);
  if (found != cache_->scenes.end()) {
    auto& scene_cache = found->second;
    scene_cache.candidate.reset();
    if (scene_cache.published && !scene_cache.retry_immediate
      && scene_cache.processor && scene_cache.processor->IsOpen()) {
      cache_->published = scene_cache.published;
      auto retained
        = MakePublishedState(*scene_cache.published, scene_cache.key, true);
      retained.flags |= kEnvironmentProbeStateFlagStale;
      retained.static_sky_light.status
        = StaticSkyLightProductStatus::kRegeneratingCurrentKey;
      retained.static_sky_light.unavailable_reason
        = StaticSkyLightUnavailableReason::kProcessingFailed;
      scene_cache.frame_result
        = { .requested = true, .refreshed = false, .probe_state = retained };
      return scene_cache.frame_result;
    }
  }
  cache_->published.reset();
  auto unavailable = EnvironmentProbeState {};
  unavailable.probes.probe_revision = current.probes.probe_revision;
  unavailable.static_sky_light.status
    = StaticSkyLightProductStatus::kUnavailable;
  unavailable.static_sky_light.unavailable_reason
    = StaticSkyLightUnavailableReason::kProcessingFailed;
  unavailable.flags = kEnvironmentProbeStateFlagUnavailable;
  if (found != cache_->scenes.end()) {
    found->second.retry_immediate = true;
    found->second.frame_result
      = { .requested = true, .refreshed = false, .probe_state = unavailable };
  }
  return { .requested = true, .refreshed = false, .probe_state = unavailable };
}
} // namespace oxygen::vortex::environment::internal
