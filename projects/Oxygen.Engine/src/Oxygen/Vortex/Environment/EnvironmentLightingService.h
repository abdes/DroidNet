//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Vortex/Environment/Internal/LocalFogVolumeState.h>
#include <Oxygen/Vortex/Environment/Passes/LocalFogVolumeTiledCullingPass.h>
#include <Oxygen/Vortex/Environment/Passes/VolumetricFogPass.h>
#include <Oxygen/Vortex/Environment/Types/EnvironmentProbeState.h>
#include <Oxygen/Vortex/Environment/Types/EnvironmentViewProducts.h>
#include <Oxygen/Vortex/Environment/Types/IblCaptureLease.h>
#include <Oxygen/Vortex/Internal/ChangedLogLine.h>
#include <Oxygen/Vortex/Resources/ResidentTextures.h>
#include <Oxygen/Vortex/Types/EnvironmentFrameBindings.h>
#include <Oxygen/Vortex/Types/EnvironmentStaticData.h>
#include <Oxygen/Vortex/Types/EnvironmentViewData.h>
#include <Oxygen/Vortex/Types/SkyLightRuntimeState.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::scene {
class Scene;
}

namespace oxygen::graphics {
class CommandRecorder;
}

namespace oxygen::vortex {
namespace testing {
  struct RendererPublicationProbe;
}

struct RenderContext;
class Renderer;
class SceneTextures;

namespace internal {
  template <typename Payload> class PerViewStructuredPublisher;
}

namespace environment {
  class SkyRenderer;
  class AtmosphereRenderer;
  class FogRenderer;
  class LocalFogVolumeTiledCullingPass;
  class LocalFogVolumeComposePass;
  class AtmosphereTransmittanceLutPass;
  class AtmosphereMultiScatteringLutPass;
  class DistantSkyLightLutPass;
  class AtmosphereSkyViewLutPass;
  class AtmosphereCameraAerialPerspectivePass;
  class VolumetricFogPass;
  namespace internal {
    struct StableAtmosphereState;
    struct ResolvedAtmosphereLightState;
    class AtmosphereState;
    class AtmosphereLightState;
    class AtmosphereLutCache;
    class IblProcessor;
    struct IblGpuProducts;
    class LocalFogVolumeState;
  }
} // namespace environment

class EnvironmentLightingService {
public:
  //! Per-view radiance resources paired with the published shader descriptors.
  //! Requirements express authored/view intent even when a producer fails.
  struct ViewRadianceResources {
    bool atmosphere_required { false };
    bool volumetric_fog_required { false };
    std::shared_ptr<const graphics::Texture> sky_view;
    std::shared_ptr<const graphics::Texture> aerial_perspective;
    std::shared_ptr<const graphics::Texture> volumetric_fog;
  };

  struct ProbeRefreshState {
    frame::SequenceNumber frame_sequence { 0U };
    frame::Slot frame_slot { frame::kInvalidSlot };
    bool requested { false };
    bool refreshed { false };
    bool valid { false };
    std::uint32_t probe_revision { 0U };
  };

  struct PublicationState {
    frame::SequenceNumber frame_sequence { 0U };
    frame::Slot frame_slot { frame::kInvalidSlot };
    std::uint32_t published_view_count { 0U };
    std::uint32_t published_environment_view_count { 0U };
    std::uint32_t published_environment_view_products_count { 0U };
    std::uint32_t probe_revision { 0U };
    bool sky_light_authored_enabled { false };
    bool sky_light_ibl_valid { false };
    bool sky_light_ibl_unavailable { false };
    bool sky_light_ibl_stale { false };
    environment::StaticSkyLightProductStatus sky_light_ibl_status {
      environment::StaticSkyLightProductStatus::kDisabled,
    };
    environment::StaticSkyLightUnavailableReason
      sky_light_ibl_unavailable_reason {
        environment::StaticSkyLightUnavailableReason::kNone,
      };
    bool volumetric_fog_authored_enabled { false };
    bool integrated_light_scattering_valid { false };
    bool integrated_light_scattering_unavailable { false };
  };

  struct ViewProductGenerationState {
    ViewId view_id { kInvalidViewId };
    bool environment_view_published { false };
    ShaderVisibleIndex environment_view_slot { kInvalidShaderVisibleIndex };
    bool atmosphere_lut_cache_valid { false };
    std::uint32_t atmosphere_lut_cache_revision { 0U };
    std::uint32_t atmosphere_light_count { 0U };
    bool dual_atmosphere_lights_participating { false };
    bool transmittance_lut_requested { false };
    bool transmittance_lut_executed { false };
    ShaderVisibleIndex transmittance_lut_srv { kInvalidShaderVisibleIndex };
    std::uint32_t transmittance_width { 0U };
    std::uint32_t transmittance_height { 0U };
    std::uint32_t transmittance_dispatch_count_x { 0U };
    std::uint32_t transmittance_dispatch_count_y { 0U };
    std::uint32_t transmittance_dispatch_count_z { 0U };
    bool multi_scattering_lut_requested { false };
    bool multi_scattering_lut_executed { false };
    ShaderVisibleIndex multi_scattering_lut_srv { kInvalidShaderVisibleIndex };
    std::uint32_t multi_scattering_width { 0U };
    std::uint32_t multi_scattering_height { 0U };
    std::uint32_t multi_scattering_dispatch_count_x { 0U };
    std::uint32_t multi_scattering_dispatch_count_y { 0U };
    std::uint32_t multi_scattering_dispatch_count_z { 0U };
    bool distant_sky_light_lut_requested { false };
    bool distant_sky_light_lut_executed { false };
    ShaderVisibleIndex distant_sky_light_lut_srv { kInvalidShaderVisibleIndex };
    std::uint32_t distant_sky_light_dispatch_count_x { 0U };
    std::uint32_t distant_sky_light_dispatch_count_y { 0U };
    std::uint32_t distant_sky_light_dispatch_count_z { 0U };
    bool sky_view_lut_requested { false };
    bool sky_view_lut_executed { false };
    ShaderVisibleIndex sky_view_lut_srv { kInvalidShaderVisibleIndex };
    std::uint32_t sky_view_width { 0U };
    std::uint32_t sky_view_height { 0U };
    std::uint32_t sky_view_dispatch_count_x { 0U };
    std::uint32_t sky_view_dispatch_count_y { 0U };
    std::uint32_t sky_view_dispatch_count_z { 0U };
    bool camera_aerial_perspective_requested { false };
    bool camera_aerial_perspective_executed { false };
    ShaderVisibleIndex camera_aerial_perspective_srv {
      kInvalidShaderVisibleIndex
    };
    std::uint32_t camera_aerial_width { 0U };
    std::uint32_t camera_aerial_height { 0U };
    std::uint32_t camera_aerial_depth { 0U };
    float camera_aerial_sample_count_per_slice { 0.0F };
    std::uint32_t camera_aerial_dispatch_count_x { 0U };
    std::uint32_t camera_aerial_dispatch_count_y { 0U };
    std::uint32_t camera_aerial_dispatch_count_z { 0U };
    bool environment_view_products_published { false };
    ShaderVisibleIndex environment_view_products_slot {
      kInvalidShaderVisibleIndex
    };
    bool sky_light_authored_enabled { false };
    bool sky_light_ibl_valid { false };
    bool sky_light_ibl_unavailable { false };
    environment::StaticSkyLightProductStatus sky_light_ibl_status {
      environment::StaticSkyLightProductStatus::kDisabled,
    };
    environment::StaticSkyLightUnavailableReason
      sky_light_ibl_unavailable_reason {
        environment::StaticSkyLightUnavailableReason::kNone,
      };
    bool volumetric_fog_authored_enabled { false };
    bool integrated_light_scattering_valid { false };
    bool integrated_light_scattering_unavailable { false };
    bool volumetric_fog_view_constants_bound { false };
    bool volumetric_fog_ue_log_depth_distribution { false };
    bool volumetric_fog_directional_shadowed_light_requested { false };
    bool volumetric_fog_height_fog_media_requested { false };
    bool volumetric_fog_height_fog_media_executed { false };
    bool volumetric_fog_sky_light_injection_requested { false };
    bool volumetric_fog_sky_light_injection_executed { false };
    bool volumetric_fog_temporal_history_requested { false };
    bool volumetric_fog_temporal_history_reprojection_executed { false };
    bool volumetric_fog_temporal_history_reset { false };
    bool volumetric_fog_local_fog_injection_requested { false };
    bool volumetric_fog_local_fog_injection_executed { false };
    std::uint32_t volumetric_fog_local_fog_instance_count { 0U };
  };

  struct Stage15State {
    ViewId view_id { kInvalidViewId };
    bool requested { false };
    bool sky_requested { false };
    bool sky_executed { false };
    std::uint32_t sky_draw_count { 0U };
    bool atmosphere_requested { false };
    bool atmosphere_executed { false };
    std::uint32_t atmosphere_draw_count { 0U };
    bool fog_requested { false };
    bool fog_executed { false };
    std::uint32_t fog_draw_count { 0U };
    bool local_fog_requested { false };
    bool local_fog_executed { false };
    std::uint32_t local_fog_draw_count { 0U };
    std::uint32_t total_draw_count { 0U };
  };

  struct Stage14State {
    ViewId view_id { kInvalidViewId };
    bool requested { false };
    bool local_fog_requested { false };
    bool local_fog_executed { false };
    bool local_fog_hzb_consumed { false };
    bool local_fog_hzb_unavailable { false };
    bool local_fog_buffer_ready { false };
    bool local_fog_skipped { false };
    std::uint32_t local_fog_instance_count { 0U };
    std::uint32_t local_fog_dispatch_count_x { 0U };
    std::uint32_t local_fog_dispatch_count_y { 0U };
    std::uint32_t local_fog_dispatch_count_z { 0U };
    bool volumetric_fog_requested { false };
    bool volumetric_fog_executed { false };
    bool integrated_light_scattering_valid { false };
    ShaderVisibleIndex integrated_light_scattering_srv {
      kInvalidShaderVisibleIndex
    };
    std::uint32_t volumetric_fog_grid_width { 0U };
    std::uint32_t volumetric_fog_grid_height { 0U };
    std::uint32_t volumetric_fog_grid_depth { 0U };
    std::uint32_t volumetric_fog_dispatch_count_x { 0U };
    std::uint32_t volumetric_fog_dispatch_count_y { 0U };
    std::uint32_t volumetric_fog_dispatch_count_z { 0U };
    bool volumetric_fog_view_constants_bound { false };
    bool volumetric_fog_ue_log_depth_distribution { false };
    bool volumetric_fog_directional_shadowed_light_requested { false };
    bool volumetric_fog_height_fog_media_requested { false };
    bool volumetric_fog_height_fog_media_executed { false };
    bool volumetric_fog_sky_light_injection_requested { false };
    bool volumetric_fog_sky_light_injection_executed { false };
    bool volumetric_fog_temporal_history_requested { false };
    bool volumetric_fog_temporal_history_reprojection_executed { false };
    bool volumetric_fog_temporal_history_reset { false };
    bool volumetric_fog_local_fog_injection_requested { false };
    bool volumetric_fog_local_fog_injection_executed { false };
    std::uint32_t volumetric_fog_local_fog_instance_count { 0U };
  };

  OXGN_VRTX_API explicit EnvironmentLightingService(Renderer& renderer);
  OXGN_VRTX_API ~EnvironmentLightingService();

  EnvironmentLightingService(const EnvironmentLightingService&) = delete;
  auto operator=(const EnvironmentLightingService&)
    -> EnvironmentLightingService& = delete;
  EnvironmentLightingService(EnvironmentLightingService&&) = delete;
  auto operator=(EnvironmentLightingService&&)
    -> EnvironmentLightingService& = delete;

  OXGN_VRTX_API auto OnFrameStart(
    frame::SequenceNumber sequence, frame::Slot slot) -> void;
  OXGN_VRTX_API auto RemoveViewState(ViewId view_id) -> void;
  OXGN_VRTX_API auto RefreshPersistentProbeState(
    bool environment_source_changed) -> void;
  struct ViewRadianceLayout {
    glm::uvec3 sky_view {};
    glm::uvec3 aerial_perspective {};
    glm::uvec3 volumetric_fog {};
    float aerial_rgb_gain { 1.0F };
  };
  //! Describe required allocations before any view-dependent radiance is
  //! written.
  OXGN_VRTX_NDAPI auto DescribeViewRadianceLayout(const RenderContext& ctx)
    -> ViewRadianceLayout;
  OXGN_VRTX_NDAPI auto BuildBindings(ShaderVisibleIndex environment_static_slot,
    ShaderVisibleIndex environment_view_slot,
    ShaderVisibleIndex environment_view_products_slot,
    const environment::EnvironmentViewProducts& view_products) const
    -> EnvironmentFrameBindings;
  OXGN_VRTX_API auto PublishEnvironmentBindings(RenderContext& ctx,
    graphics::CommandRecorder& recorder,
    ShaderVisibleIndex environment_static_slot = kInvalidShaderVisibleIndex,
    ShaderVisibleIndex environment_view_slot = kInvalidShaderVisibleIndex,
    const SceneTextures* scene_textures = nullptr) -> ShaderVisibleIndex;
  OXGN_VRTX_API auto RenderSkyAndFog(RenderContext& ctx,
    graphics::CommandRecorder& recorder, const SceneTextures& scene_textures)
    -> void;

  OXGN_VRTX_NDAPI auto InspectBindings(ViewId view_id) const
    -> const EnvironmentFrameBindings*;
  OXGN_VRTX_NDAPI auto InspectEnvironmentViewData(ViewId view_id) const
    -> const EnvironmentViewData*;
  OXGN_VRTX_NDAPI auto InspectEnvironmentStaticData(ViewId view_id) const
    -> const EnvironmentStaticData*;
  OXGN_VRTX_NDAPI auto InspectEnvironmentViewProducts(ViewId view_id) const
    -> const environment::EnvironmentViewProducts*;
  OXGN_VRTX_NDAPI auto InspectViewRadianceResources(ViewId view_id) const
    -> const ViewRadianceResources*;
  OXGN_VRTX_NDAPI auto ResolveEnvironmentFrameSlot(ViewId view_id) const
    -> ShaderVisibleIndex;
  OXGN_VRTX_NDAPI auto InspectProbeState() const noexcept
    -> const EnvironmentProbeState&
  {
    return probe_state_;
  }
  OXGN_VRTX_NDAPI auto GetLastProbeRefreshState() const noexcept
    -> const ProbeRefreshState&
  {
    return last_probe_refresh_state_;
  }
  OXGN_VRTX_NDAPI auto GetLastPublicationState() const noexcept
    -> const PublicationState&
  {
    return last_publication_state_;
  }
  OXGN_VRTX_NDAPI auto GetLastViewProductGenerationState() const noexcept
    -> const ViewProductGenerationState&
  {
    return last_view_product_generation_state_;
  }
  OXGN_VRTX_NDAPI auto GetLastStage15State() const noexcept
    -> const Stage15State&
  {
    return last_stage15_state_;
  }
  OXGN_VRTX_NDAPI auto GetLastStage14State() const noexcept
    -> const Stage14State&
  {
    return last_stage14_state_;
  }
  OXGN_VRTX_NDAPI auto InspectAtmosphereState() const noexcept
    -> const environment::internal::StableAtmosphereState&;
  OXGN_VRTX_NDAPI auto InspectSkyLight(const scene::Scene& scene) const
    -> SkyLightRuntimeState;
  OXGN_VRTX_NDAPI auto AcquireIblCapture(ViewId view)
    -> Result<environment::IblCaptureLease, environment::IblCaptureError>;
  OXGN_VRTX_NDAPI auto InspectAtmosphereLightState() const noexcept
    -> const environment::internal::ResolvedAtmosphereLightState&;

private:
  friend struct testing::RendererPublicationProbe;
  struct PublishedView {
    ShaderVisibleIndex slot { kInvalidShaderVisibleIndex };
    std::array<std::byte,
      alignof(EnvironmentFrameBindings) - sizeof(ShaderVisibleIndex)>
      slot_alignment_padding {};
    EnvironmentFrameBindings bindings {};
    EnvironmentStaticData static_data {};
    EnvironmentViewData view_data {};
    environment::EnvironmentViewProducts view_products {};
    ViewRadianceResources radiance;
    std::shared_ptr<const environment::internal::IblGpuProducts> ibl;
  };
  static_assert(sizeof(PublishedView)
    == sizeof(ShaderVisibleIndex)
      + sizeof(PublishedView::slot_alignment_padding)
      + sizeof(EnvironmentFrameBindings) + sizeof(EnvironmentStaticData)
      + sizeof(EnvironmentViewData)
      + sizeof(environment::EnvironmentViewProducts)
      + sizeof(ViewRadianceResources)
      + sizeof(std::shared_ptr<const environment::internal::IblGpuProducts>));

  auto EnsurePublishResources() -> bool;
  //! The cube of the Sky Sphere, held for this frame; none until it is ready,
  //! and for a texture that is not a cube.
  auto HoldSkyCube(content::ResourceKey cubemap) -> resources::TextureHold;
  auto PrepareLocalFogForStage14(RenderContext& ctx,
    graphics::CommandRecorder& recorder, const SceneTextures& scene_textures)
    -> const environment::internal::LocalFogVolumeState::ViewProducts&;
  //! Warns that a Sky Sphere cubemap asked for a calibration it cannot have.
  auto ReportUncalibratedSkyCubemap(
    content::ResourceKey cubemap, Format format, float target_lux) -> void;
  OXGN_VRTX_NDAPI auto BuildEnvironmentStaticData(const RenderContext& ctx,
    const environment::EnvironmentViewProducts& view_products)
    -> EnvironmentStaticData;
  [[nodiscard]] auto BuildEnvironmentViewData(const RenderContext& ctx) const
    -> EnvironmentViewData;
  auto RefreshStableAtmosphereState(const scene::Scene* scene) -> void;

  Renderer& renderer_;
  frame::SequenceNumber current_sequence_ { 0U };
  frame::Slot current_slot_ { frame::kInvalidSlot };
  EnvironmentProbeState probe_state_ {};
  ProbeRefreshState last_probe_refresh_state_ {};
  PublicationState last_publication_state_ {};
  ViewProductGenerationState last_view_product_generation_state_ {};
  Stage14State last_stage14_state_ {};
  // Per-frame reports are logged only when they change.
  vortex::internal::ChangedLogLine local_fog_log_;
  vortex::internal::ChangedLogLine view_products_log_;
  vortex::internal::ChangedLogLine stage14_log_;
  Stage15State last_stage15_state_ {};
  std::unique_ptr<
    internal::PerViewStructuredPublisher<EnvironmentFrameBindings>>
    bindings_publisher_;
  std::unique_ptr<internal::PerViewStructuredPublisher<EnvironmentStaticData>>
    static_data_publisher_;
  std::unique_ptr<internal::PerViewStructuredPublisher<EnvironmentViewData>>
    view_data_publisher_;
  std::unique_ptr<
    internal::PerViewStructuredPublisher<environment::EnvironmentViewProducts>>
    view_products_publisher_;
  std::unordered_map<ViewId, PublishedView> published_views_;
  std::unique_ptr<environment::SkyRenderer> sky_;
  std::unique_ptr<environment::AtmosphereRenderer> atmosphere_;
  std::unique_ptr<environment::FogRenderer> fog_;
  std::unique_ptr<environment::internal::AtmosphereLightState>
    atmosphere_light_state_;
  std::unique_ptr<environment::internal::AtmosphereState> atmosphere_state_;
  std::unique_ptr<environment::internal::LocalFogVolumeState> local_fog_state_;
  std::unique_ptr<environment::LocalFogVolumeTiledCullingPass>
    local_fog_tiled_culling_;
  std::unique_ptr<environment::LocalFogVolumeComposePass> local_fog_compose_;
  std::unique_ptr<environment::internal::AtmosphereLutCache>
    atmosphere_lut_cache_;
  std::unique_ptr<environment::AtmosphereTransmittanceLutPass>
    transmittance_lut_pass_;
  std::unique_ptr<environment::AtmosphereMultiScatteringLutPass>
    multi_scattering_lut_pass_;
  std::unique_ptr<environment::DistantSkyLightLutPass>
    distant_sky_light_lut_pass_;
  std::unique_ptr<environment::AtmosphereSkyViewLutPass> sky_view_lut_pass_;
  std::unique_ptr<environment::AtmosphereCameraAerialPerspectivePass>
    camera_aerial_perspective_pass_;
  std::unique_ptr<environment::VolumetricFogPass> volumetric_fog_pass_;
  std::vector<resources::TextureHold> sky_cubes_;
  content::ResourceKey logged_uncalibrated_sky_cubemap_ {};
  environment::VolumetricFogPass::RecordState pending_volumetric_fog_state_ {};
  environment::LocalFogVolumeTiledCullingPass::RecordState
    pending_local_fog_culling_state_ {};
  ViewId pending_local_fog_view_id_ { kInvalidViewId };
  frame::SequenceNumber pending_local_fog_sequence_ { 0U };
  std::unique_ptr<environment::internal::IblProcessor> ibl_;
};

} // namespace oxygen::vortex
