//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include <glm/ext/matrix_float4x4.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/PostProcess.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Profiling/CpuProfileScope.h>
#include <Oxygen/Profiling/ProfileScope.h>
#include <Oxygen/Scene/Environment/PostProcessVolume.h>
#include <Oxygen/Scene/Environment/SceneEnvironment.h>
#include <Oxygen/Scene/ExposureSettings.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/SceneSync/RuntimeMotionProducerModule.h>
#include <Oxygen/Vortex/Internal/DeformationHistoryCache.h>
#include <Oxygen/Vortex/PostProcess/PostProcessService.h>
#include <Oxygen/Vortex/RenderContext.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Resources/DrawMetadataEmitter.h>
#include <Oxygen/Vortex/Resources/MaterialResidency.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/Resources/ResidentTextures.h>
#include <Oxygen/Vortex/Resources/TextureResidency.h>
#include <Oxygen/Vortex/ScenePrep/CollectionConfig.h>
#include <Oxygen/Vortex/ScenePrep/FinalizationConfig.h>
#include <Oxygen/Vortex/ScenePrep/PreparedScene.h>
#include <Oxygen/Vortex/ScenePrep/RenderItemData.h>
#include <Oxygen/Vortex/ScenePrep/ScenePrepPipeline.h>
#include <Oxygen/Vortex/ScenePrep/ScenePrepState.h>
#include <Oxygen/Vortex/ScenePrep/ShownLods.h>
#include <Oxygen/Vortex/SceneRenderer/SceneTextures.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/InitViews/InitViewsModule.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>
#include <Oxygen/Vortex/Types/VelocityPublications.h>
#include <Oxygen/Vortex/Upload/TransientStructuredBuffer.h>

namespace oxygen::vortex {

namespace {

  auto ResolvePreparedFrameExposure(const scene::Scene& scene,
    const RenderContext::ViewExecutionEntry& view,
    const observer_ptr<PostProcessService> post_process_service) -> float
  {
    if (post_process_service == nullptr) {
      return 1.0F;
    }
    auto requested = scene::ExposureSettings {};
    if (const auto environment = scene.GetEnvironment();
      environment != nullptr) {
      if (const auto post_process
        = environment->TryGetSystem<scene::environment::PostProcessVolume>();
        post_process != nullptr) {
        requested = post_process->GetExposureSettings();
      }
    }
    if (view.exposure_override.has_value()) {
      requested = *view.exposure_override;
    } else if (view.composition_view != nullptr
      && view.composition_view->render_settings.exposure.has_value()) {
      requested = *view.composition_view->render_settings.exposure;
    }
    const auto camera_ev = view.resolved_view != nullptr
      ? view.resolved_view->CameraEv()
      : std::optional<float> {};
    const auto& active = post_process_service
                           ->CaptureViewExposureSettings(view.view_id,
                             view.view_state_handle, requested, camera_ev,
                             false, observer_ptr<const scene::Scene> { &scene })
                           .resolved;
    // Auto gain is GPU-owned. Never derive this early scalar from inactive
    // Manual EV or independently exponentiate an authored Auto compensation.
    return active.authored.mode == engine::ExposureMode::kAuto
      ? 1.0F
      : active.fixed_scale;
  }

  auto BeginResourceManagerFrame(
    upload::TransientStructuredBuffer* const current_material_wpo_buffer,
    upload::TransientStructuredBuffer* const previous_material_wpo_buffer,
    upload::TransientStructuredBuffer* const
      current_motion_vector_status_buffer,
    upload::TransientStructuredBuffer* const
      previous_motion_vector_status_buffer,
    upload::TransientStructuredBuffer* const velocity_draw_metadata_buffer,
    sceneprep::ScenePrepState& state, const RenderContext& ctx) -> void
  {
    const auto tag = internal::RendererTagFactory::Get();
    if (const auto draw_emitter = state.GetDrawMetadataEmitter();
      draw_emitter != nullptr) {
      draw_emitter->OnFrameStart(tag, ctx.frame_sequence, ctx.frame_slot);
    }
    if (current_material_wpo_buffer != nullptr) {
      current_material_wpo_buffer->OnFrameStart(
        ctx.frame_sequence, ctx.frame_slot);
    }
    if (previous_material_wpo_buffer != nullptr) {
      previous_material_wpo_buffer->OnFrameStart(
        ctx.frame_sequence, ctx.frame_slot);
    }
    if (current_motion_vector_status_buffer != nullptr) {
      current_motion_vector_status_buffer->OnFrameStart(
        ctx.frame_sequence, ctx.frame_slot);
    }
    if (previous_motion_vector_status_buffer != nullptr) {
      previous_motion_vector_status_buffer->OnFrameStart(
        ctx.frame_sequence, ctx.frame_slot);
    }
    if (velocity_draw_metadata_buffer != nullptr) {
      velocity_draw_metadata_buffer->OnFrameStart(
        ctx.frame_sequence, ctx.frame_slot);
    }
  }

  template <typename PublicationT>
  auto PublishTransientPayload(upload::TransientStructuredBuffer* const buffer,
    std::span<const PublicationT> publications, const char* const label)
    -> ShaderVisibleIndex
  {
    if (buffer == nullptr || publications.empty()) {
      return kInvalidShaderVisibleIndex;
    }

    auto allocation
      = buffer->Allocate(static_cast<std::uint32_t>(publications.size()));
    if (!allocation) {
      LOG_F(ERROR, "InitViewsModule failed to allocate {} payload: {}", label,
        allocation.error().message());
      return kInvalidShaderVisibleIndex;
    }
    if (!allocation->TryWriteRange(publications)) {
      LOG_F(ERROR, "InitViewsModule failed to write {} payload", label);
      return kInvalidShaderVisibleIndex;
    }
    return allocation->srv;
  }

  auto ResolveMotionPublicationCapabilities(
    const scenesync::MaterialMotionCapabilityFlags& capabilities,
    const bool has_runtime_payload) -> std::uint32_t
  {
    std::uint32_t flags = 0U;
    if (capabilities.uses_world_position_offset) {
      flags |= static_cast<std::uint32_t>(
        MotionPublicationCapabilityBits::kUsesWorldPositionOffset);
    }
    if (capabilities.uses_motion_vector_world_offset) {
      flags |= static_cast<std::uint32_t>(
        MotionPublicationCapabilityBits::kUsesMotionVectorWorldOffset);
    }
    if (capabilities.uses_temporal_responsiveness) {
      flags |= static_cast<std::uint32_t>(
        MotionPublicationCapabilityBits::kUsesTemporalResponsiveness);
    }
    if (capabilities.has_pixel_animation) {
      flags |= static_cast<std::uint32_t>(
        MotionPublicationCapabilityBits::kHasPixelAnimation);
    }
    if (has_runtime_payload) {
      flags |= static_cast<std::uint32_t>(
        MotionPublicationCapabilityBits::kHasRuntimePayload);
    }
    return flags;
  }

  auto BuildMaterialWpoPublication(
    const scenesync::PublishedRuntimeMaterialMotionState& state)
    -> MaterialWpoPublication
  {
    auto publication = MaterialWpoPublication {
      .contract_hash = state.contract_hash,
      .capability_flags = ResolveMotionPublicationCapabilities(
        state.capabilities, state.has_runtime_wpo_input),
    };
    publication.parameter_block0 = state.wpo_parameter_block0;
    return publication;
  }

  auto BuildMotionVectorStatusPublication(
    const scenesync::PublishedRuntimeMaterialMotionState& state)
    -> MotionVectorStatusPublication
  {
    auto publication = MotionVectorStatusPublication {
      .contract_hash = state.contract_hash,
      .capability_flags = ResolveMotionPublicationCapabilities(
        state.capabilities, state.has_runtime_motion_vector_input),
    };
    publication.parameter_block0 = state.motion_vector_parameter_block0;
    return publication;
  }

  //! The transient buffers that receive one view's velocity publications.
  struct VelocityPublicationBuffers {
    upload::TransientStructuredBuffer* current_material_wpo;
    upload::TransientStructuredBuffer* previous_material_wpo;
    upload::TransientStructuredBuffer* current_motion_vector_status;
    upload::TransientStructuredBuffer* previous_motion_vector_status;
    upload::TransientStructuredBuffer* velocity_draw_metadata;
  };

  auto PublishVelocityPublications(Renderer& renderer,
    const observer_ptr<const scenesync::PublishedRuntimeMotionSnapshot>
      snapshot,
    const observer_ptr<resources::DrawMetadataEmitter> draw_emitter,
    const VelocityPublicationBuffers& buffers,
    InitViewsModule::PreparedSceneViewStorage& storage) -> void
  {
    storage.current_material_wpo_publications.clear();
    storage.previous_material_wpo_publications.clear();
    storage.current_motion_vector_status_publications.clear();
    storage.previous_motion_vector_status_publications.clear();
    storage.velocity_draw_metadata.clear();

    auto& prepared_frame = storage.prepared_frame;
    prepared_frame.current_material_wpo_publications = {};
    prepared_frame.previous_material_wpo_publications = {};
    prepared_frame.current_motion_vector_status_publications = {};
    prepared_frame.previous_motion_vector_status_publications = {};
    prepared_frame.velocity_draw_metadata = {};
    prepared_frame.bindless_current_material_wpo_slot
      = kInvalidShaderVisibleIndex;
    prepared_frame.bindless_previous_material_wpo_slot
      = kInvalidShaderVisibleIndex;
    prepared_frame.bindless_current_motion_vector_status_slot
      = kInvalidShaderVisibleIndex;
    prepared_frame.bindless_previous_motion_vector_status_slot
      = kInvalidShaderVisibleIndex;
    prepared_frame.bindless_velocity_draw_metadata_slot
      = kInvalidShaderVisibleIndex;

    if (draw_emitter == nullptr) {
      return;
    }

    const auto sources = draw_emitter->GetVelocityPublicationSources();
    if (sources.empty()) {
      return;
    }

    const auto draw_count = sources.size();
    storage.current_material_wpo_publications.assign(draw_count, {});
    storage.previous_material_wpo_publications.assign(draw_count, {});
    storage.current_motion_vector_status_publications.assign(draw_count, {});
    storage.previous_motion_vector_status_publications.assign(draw_count, {});
    storage.velocity_draw_metadata.assign(draw_count, {});

    auto& deformation_history = renderer.GetDeformationHistoryCache();
    for (const auto& [draw_index, source] : std::views::enumerate(sources)) {
      auto& velocity_metadata = storage.velocity_draw_metadata.at(
        static_cast<std::size_t>(draw_index));
      velocity_metadata = VelocityDrawMetadata {};

      if (snapshot == nullptr) {
        continue;
      }

      const auto current_state = snapshot->FindMaterialMotionState(
        scenesync::RuntimeMaterialMotionKey {
          .node_handle = source.node_handle,
          .geometry_asset_key = source.geometry_asset_key,
          .lod_index = source.lod_index,
          .submesh_index = source.submesh_index,
        });
      if (current_state == nullptr) {
        continue;
      }

      const auto current_material_wpo
        = BuildMaterialWpoPublication(*current_state);
      const auto current_motion_vector_status
        = BuildMotionVectorStatusPublication(*current_state);

      const auto material_wpo_history
        = deformation_history.TouchCurrentMaterialWpo(
          internal::RenderMotionIdentityKey {
            .node_handle = source.node_handle,
            .geometry_asset_key = source.geometry_asset_key,
            .lod_index = source.lod_index,
            .submesh_index = source.submesh_index,
            .producer_family = VelocityProducerFamily::kMaterialWpo,
            .contract_hash = current_material_wpo.contract_hash,
          },
          current_material_wpo);
      const auto motion_vector_status_history
        = deformation_history.TouchCurrentMotionVectorStatus(
          internal::RenderMotionIdentityKey {
            .node_handle = source.node_handle,
            .geometry_asset_key = source.geometry_asset_key,
            .lod_index = source.lod_index,
            .submesh_index = source.submesh_index,
            .producer_family = VelocityProducerFamily::kMotionVectorStatus,
            .contract_hash = current_motion_vector_status.contract_hash,
          },
          current_motion_vector_status);

      storage.current_material_wpo_publications.at(
        static_cast<std::size_t>(draw_index)) = material_wpo_history.current;
      storage.previous_material_wpo_publications.at(
        static_cast<std::size_t>(draw_index)) = material_wpo_history.previous;
      storage.current_motion_vector_status_publications.at(
        static_cast<std::size_t>(draw_index))
        = motion_vector_status_history.current;
      storage.previous_motion_vector_status_publications.at(
        static_cast<std::size_t>(draw_index))
        = motion_vector_status_history.previous;

      velocity_metadata.current_material_wpo_index
        = static_cast<std::uint32_t>(draw_index);
      velocity_metadata.previous_material_wpo_index
        = static_cast<std::uint32_t>(draw_index);
      velocity_metadata.current_motion_vector_status_index
        = static_cast<std::uint32_t>(draw_index);
      velocity_metadata.previous_motion_vector_status_index
        = static_cast<std::uint32_t>(draw_index);
      velocity_metadata.publication_flags |= static_cast<std::uint32_t>(
        VelocityDrawPublicationFlagBits::kCurrentMaterialWpoValid);
      velocity_metadata.publication_flags |= static_cast<std::uint32_t>(
        VelocityDrawPublicationFlagBits::kPreviousMaterialWpoValid);
      velocity_metadata.publication_flags |= static_cast<std::uint32_t>(
        VelocityDrawPublicationFlagBits::kCurrentMotionVectorStatusValid);
      velocity_metadata.publication_flags |= static_cast<std::uint32_t>(
        VelocityDrawPublicationFlagBits::kPreviousMotionVectorStatusValid);
      if (material_wpo_history.previous_valid) {
        velocity_metadata.publication_flags |= static_cast<std::uint32_t>(
          VelocityDrawPublicationFlagBits::kMaterialWpoHistoryValid);
      }
      if (motion_vector_status_history.previous_valid) {
        velocity_metadata.publication_flags |= static_cast<std::uint32_t>(
          VelocityDrawPublicationFlagBits::kMotionVectorStatusHistoryValid);
      }
    }

    prepared_frame.current_material_wpo_publications
      = storage.current_material_wpo_publications;
    prepared_frame.previous_material_wpo_publications
      = storage.previous_material_wpo_publications;
    prepared_frame.current_motion_vector_status_publications
      = storage.current_motion_vector_status_publications;
    prepared_frame.previous_motion_vector_status_publications
      = storage.previous_motion_vector_status_publications;
    prepared_frame.velocity_draw_metadata = storage.velocity_draw_metadata;

    prepared_frame.bindless_current_material_wpo_slot
      = PublishTransientPayload(buffers.current_material_wpo,
        std::span<const MaterialWpoPublication>(
          storage.current_material_wpo_publications.data(),
          storage.current_material_wpo_publications.size()),
        "current material WPO");
    prepared_frame.bindless_previous_material_wpo_slot
      = PublishTransientPayload(buffers.previous_material_wpo,
        std::span<const MaterialWpoPublication>(
          storage.previous_material_wpo_publications.data(),
          storage.previous_material_wpo_publications.size()),
        "previous material WPO");
    prepared_frame.bindless_current_motion_vector_status_slot
      = PublishTransientPayload(buffers.current_motion_vector_status,
        std::span<const MotionVectorStatusPublication>(
          storage.current_motion_vector_status_publications.data(),
          storage.current_motion_vector_status_publications.size()),
        "current motion-vector status");
    prepared_frame.bindless_previous_motion_vector_status_slot
      = PublishTransientPayload(buffers.previous_motion_vector_status,
        std::span<const MotionVectorStatusPublication>(
          storage.previous_motion_vector_status_publications.data(),
          storage.previous_motion_vector_status_publications.size()),
        "previous motion-vector status");
    prepared_frame.bindless_velocity_draw_metadata_slot
      = PublishTransientPayload(buffers.velocity_draw_metadata,
        std::span<const VelocityDrawMetadata>(
          storage.velocity_draw_metadata.data(),
          storage.velocity_draw_metadata.size()),
        "velocity draw metadata");
  }

  auto PublishPreparedSceneFrame(const sceneprep::ScenePrepState& state,
    InitViewsModule::PreparedSceneViewStorage& storage) -> void
  {
    const auto collected_items = state.CollectedItems();
    storage.render_items.assign(collected_items.begin(), collected_items.end());
    storage.draw_metadata.clear();
    storage.partitions.clear();
    storage.draw_bounding_spheres.clear();
    storage.draw_sources.clear();
    storage.draw_cull_records.clear();

    auto& prepared_frame = storage.prepared_frame;
    prepared_frame = {};
    prepared_frame.render_items = std::span<const sceneprep::RenderItemData>(
      storage.render_items.data(), storage.render_items.size());

    if (const auto draw_emitter = state.GetDrawMetadataEmitter();
      draw_emitter != nullptr) {
      // TODO(vortex/multiview): keep these per-view CPU spans stable without
      // copying every finalized buffer once the scene-prep resource managers
      // expose view-owned snapshots or frame-arena-backed slices.
      const auto draw_metadata_bytes = draw_emitter->GetDrawMetadataBytes();
      if (!draw_metadata_bytes.empty()) {
        CHECK_F(draw_metadata_bytes.size() % sizeof(DrawMetadata) == 0U,
          "Draw metadata byte span size {} is not a DrawMetadata multiple",
          draw_metadata_bytes.size());
        const auto draw_metadata_count
          = draw_metadata_bytes.size() / sizeof(DrawMetadata);
        const auto* const draw_metadata
          // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
          = reinterpret_cast<const DrawMetadata*>(draw_metadata_bytes.data());
        const auto records = std::span(draw_metadata, draw_metadata_count);
        storage.draw_metadata.assign(records.begin(), records.end());
      }
      prepared_frame.draw_metadata_bytes
        = std::as_bytes(std::span(storage.draw_metadata));

      const auto partitions = draw_emitter->GetPartitions();
      storage.partitions.assign(partitions.begin(), partitions.end());
      prepared_frame.partitions = storage.partitions;

      const auto draw_bounding_spheres = draw_emitter->GetDrawBoundingSpheres();
      storage.draw_bounding_spheres.assign(
        draw_bounding_spheres.begin(), draw_bounding_spheres.end());
      prepared_frame.draw_bounding_spheres = storage.draw_bounding_spheres;
      const auto draw_sources = draw_emitter->GetVelocityPublicationSources();
      storage.draw_sources.reserve(draw_sources.size());
      for (const auto& source : draw_sources) {
        storage.draw_sources.push_back(PreparedSceneFrame::DrawSource {
          .node = source.node_handle,
          .lod_index = source.lod_index,
          .submesh_index = source.submesh_index,
          .mesh_view_index = source.mesh_view_index,
        });
      }
      prepared_frame.draw_sources = storage.draw_sources;
      const auto cull_records = draw_emitter->GetDrawCullRecords();
      storage.draw_cull_records.assign(
        cull_records.begin(), cull_records.end());
      prepared_frame.draw_cull_records = storage.draw_cull_records;
      const auto shadow_sources = draw_emitter->GetShadowCasterSources();
      storage.shadow_caster_sources.assign(
        shadow_sources.begin(), shadow_sources.end());
      prepared_frame.shadow_caster_sources = storage.shadow_caster_sources;
      prepared_frame.bindless_draw_metadata_slot
        = draw_emitter->GetDrawMetadataSrvIndex();
      prepared_frame.bindless_draw_bounds_slot
        = draw_emitter->GetDrawBoundingSpheresSrvIndex();
      prepared_frame.bindless_draw_cull_records_slot
        = draw_emitter->GetDrawCullRecordsSrvIndex();
      prepared_frame.bindless_instance_data_slot
        = draw_emitter->GetInstanceDataSrvIndex();
    }

    if (const auto materials = state.GetMaterialResidency();
      materials != nullptr) {
      const auto constants = materials->Materials().ShadingConstants();
      storage.shadow_materials.assign(constants.begin(), constants.end());
      prepared_frame.shadow_materials = storage.shadow_materials;
    }
  }

} // namespace

InitViewsModule::InitViewsModule(
  Renderer& renderer, const observer_ptr<PostProcessService> post_process)
  : renderer_(renderer)
  , post_process_(post_process)
{
  if (const auto gfx = renderer_.GetGraphics();
    gfx != nullptr && renderer_.GetAssetLoader() != nullptr) {
    auto& staging_provider = renderer_.GetStagingProvider();
    auto& inline_transfers = renderer_.GetInlineTransfersCoordinator();

    textures_ = renderer_.GetTextureResidency();

    const auto geometry = renderer_.GetGeometryResidency();
    const auto materials = renderer_.GetMaterialResidency();

    auto draw_metadata_emitter
      = std::make_unique<resources::DrawMetadataEmitter>(
        observer_ptr { gfx.get() }, observer_ptr { &staging_provider },
        geometry, materials, observer_ptr { &inline_transfers });
    current_material_wpo_buffer_
      = std::make_unique<upload::TransientStructuredBuffer>(
        observer_ptr { gfx.get() }, staging_provider,
        static_cast<std::uint32_t>(sizeof(MaterialWpoPublication)),
        observer_ptr { &inline_transfers }, "InitViews.CurrentMaterialWpo");
    previous_material_wpo_buffer_
      = std::make_unique<upload::TransientStructuredBuffer>(
        observer_ptr { gfx.get() }, staging_provider,
        static_cast<std::uint32_t>(sizeof(MaterialWpoPublication)),
        observer_ptr { &inline_transfers }, "InitViews.PreviousMaterialWpo");
    current_motion_vector_status_buffer_
      = std::make_unique<upload::TransientStructuredBuffer>(
        observer_ptr { gfx.get() }, staging_provider,
        static_cast<std::uint32_t>(sizeof(MotionVectorStatusPublication)),
        observer_ptr { &inline_transfers },
        "InitViews.CurrentMotionVectorStatus");
    previous_motion_vector_status_buffer_
      = std::make_unique<upload::TransientStructuredBuffer>(
        observer_ptr { gfx.get() }, staging_provider,
        static_cast<std::uint32_t>(sizeof(MotionVectorStatusPublication)),
        observer_ptr { &inline_transfers },
        "InitViews.PreviousMotionVectorStatus");
    velocity_draw_metadata_buffer_
      = std::make_unique<upload::TransientStructuredBuffer>(
        observer_ptr { gfx.get() }, staging_provider,
        static_cast<std::uint32_t>(sizeof(VelocityDrawMetadata)),
        observer_ptr { &inline_transfers }, "InitViews.VelocityDrawMetadata");

    scene_prep_state_.AttachResourceManagers(
      geometry, materials, std::move(draw_metadata_emitter));
    row_write_pass_ = renderer_.GetRowWritePass();
  }

  auto collection_cfg = sceneprep::CreateBasicCollectionConfig();
  auto finalization_cfg = sceneprep::CreateStandardFinalizationConfig();
  scene_prep_ = std::make_unique<sceneprep::ScenePrepPipelineImpl<
    decltype(collection_cfg), decltype(finalization_cfg)>>(
    collection_cfg, finalization_cfg);
}

InitViewsModule::~InitViewsModule() = default;

auto InitViewsModule::OnFrameStart(const frame::Slot slot) -> void
{
  scene_prep_state_.ResetFrameData();
  scene_prep_state_.SetPreparedScene(nullptr);
  ForgetPreparedViews();
  std::erase_if(prepared_scenes_, [](const auto& entry) -> bool {
    return entry.second->GetScene() == nullptr;
  });
  for (const auto& [_, scene] : prepared_scenes_) {
    scene->OnFrameStart(slot);
  }
}

auto InitViewsModule::KeepScene(const RenderContext& ctx)
  -> observer_ptr<sceneprep::PreparedScene>
{
  if (row_write_pass_ == nullptr) {
    return nullptr;
  }
  const auto& scene = *ctx.GetScene();
  auto& kept = prepared_scenes_[scene.GetLifetimeId()];
  if (kept == nullptr) {
    kept = std::make_unique<sceneprep::PreparedScene>(
      observer_ptr { renderer_.GetGraphics().get() }, scene.weak_from_this());
    kept->OnFrameStart(ctx.frame_slot);
  }
  return observer_ptr { kept.get() };
}

auto InitViewsModule::ForgetPreparedViews() -> void
{
  for (auto& [_, storage] : prepared_views_) {
    storage.published = false;
    storage.render_items.clear();
    storage.draw_metadata.clear();
    storage.partitions.clear();
    storage.draw_bounding_spheres.clear();
    storage.draw_sources.clear();
    storage.draw_cull_records.clear();
    storage.prepared_frame = {};
  }
}

void InitViewsModule::Execute(RenderContext& ctx, SceneTextures& scene_textures)
{
  const profiling::CpuProfileScope cpu_scope(
    "Vortex.InitViews.Execute", profiling::ProfileCategory::kPass);
  (void)scene_textures;
  (void)renderer_;

  ForgetPreparedViews();

  const auto scene = ctx.GetScene();
  if (scene == nullptr || scene_prep_ == nullptr) {
    return;
  }
  if (std::ranges::none_of(ctx.frame_views, [](const auto& view) -> auto {
        return view.is_scene_view && view.resolved_view != nullptr;
      })) {
    return;
  }

  BeginResourceManagerFrame(current_material_wpo_buffer_.get(),
    previous_material_wpo_buffer_.get(),
    current_motion_vector_status_buffer_.get(),
    previous_motion_vector_status_buffer_.get(),
    velocity_draw_metadata_buffer_.get(), scene_prep_state_, ctx);
  const auto prepared_scene = KeepScene(ctx);
  if (prepared_scene != nullptr) {
    prepared_scene->Prepare(ctx.frame_sequence);
  }
  scene_prep_state_.SetPreparedScene(prepared_scene);
  scene_prep_->BeginFrameCollection(
    *scene, ctx.frame_sequence, scene_prep_state_);
  const auto runtime_motion_producer
    = renderer_.GetRuntimeMotionProducerModule();
  const auto runtime_motion_snapshot = runtime_motion_producer != nullptr
    ? runtime_motion_producer->GetPublishedSnapshot(
        observer_ptr { scene.get() })
    : nullptr;

  for (const auto& view_entry : ctx.frame_views) {
    if (!view_entry.is_scene_view || view_entry.resolved_view == nullptr) {
      continue;
    }

    auto [it, _] = prepared_views_.try_emplace(view_entry.view_id);
    auto& storage = it->second;

    const bool keeps_state = view_entry.view_state_handle
      != CompositionView::kInvalidViewStateHandle;
    const auto camera = view_entry.resolved_view->CameraPosition();
    auto scene_view = observer_ptr<sceneprep::SceneView> {};
    auto shown_lods = observer_ptr<sceneprep::ShownLods> {};
    if (prepared_scene != nullptr) {
      scene_view.reset(
        &prepared_scene->StartView(view_entry.view_id, keeps_state));
      shown_lods.reset(&scene_view->lods);
      shown_lods->Choose(prepared_scene->GetLodInputs(),
        {
          .position = camera,
          .focal_length = view_entry.resolved_view->FocalLengthPixels(),
        });
    }
    scene_prep_->PrepareView(*scene, *view_entry.resolved_view,
      ctx.frame_sequence, scene_prep_state_, shown_lods);
    if (scene_view != nullptr) {
      prepared_scene->PrepareDraws(*scene_view, camera,
        {
          .meshes = scene_prep_state_.GetGeometryResidency(),
          .materials = scene_prep_state_.GetMaterialResidency(),
        });
    }
    scene_prep_->FinalizeView(scene_prep_state_);
    if (next_preparation_revision_
      == std::numeric_limits<std::uint64_t>::max()) {
      throw std::overflow_error("Scene preparation revisions exhausted");
    }
    PublishPreparedSceneFrame(scene_prep_state_, storage);
    storage.prepared_frame.preparation_revision = next_preparation_revision_++;
    storage.shadow_texture_revisions.clear();
    for (const auto& material : storage.shadow_materials) {
      storage.shadow_texture_revisions.push_back(textures_ != nullptr
          ? textures_->Textures()
              .RevisionOf(material.base_color_texture_index)
              .get()
          : 0U);
    }
    storage.prepared_frame.shadow_texture_revisions
      = storage.shadow_texture_revisions;
    storage.prepared_frame.exposure
      = ResolvePreparedFrameExposure(*scene, view_entry, post_process_);
    PublishVelocityPublications(renderer_, runtime_motion_snapshot,
      scene_prep_state_.GetDrawMetadataEmitter(),
      VelocityPublicationBuffers {
        .current_material_wpo = current_material_wpo_buffer_.get(),
        .previous_material_wpo = previous_material_wpo_buffer_.get(),
        .current_motion_vector_status
        = current_motion_vector_status_buffer_.get(),
        .previous_motion_vector_status
        = previous_motion_vector_status_buffer_.get(),
        .velocity_draw_metadata = velocity_draw_metadata_buffer_.get(),
      },
      storage);
    storage.published = true;
  }
  if (prepared_scene != nullptr) {
    UploadRows(*prepared_scene);
  }

  std::erase_if(prepared_views_,
    [](const auto& entry) -> bool { return !entry.second.published; });
}

auto InitViewsModule::UploadRows(sceneprep::PreparedScene& scene) -> void
{
  const auto materials = scene_prep_state_.GetMaterialResidency();
  // The places come last: when they are sent, the scene is drawn.
  if (!materials->SendChanges()) {
    throw std::runtime_error("the materials that changed cannot be sent");
  }
  if (!scene.SendChanges(*row_write_pass_)) {
    throw std::runtime_error(
      "the shapes and draws that changed cannot be sent");
  }
  for (auto& [view, storage] : prepared_views_) {
    storage.prepared_frame.bindless_material_shading_slot
      = materials->GetMaterialShadingSrvIndex();
    storage.prepared_frame.bindless_procedural_grid_material_slot
      = materials->GetProceduralGridMaterialsSrvIndex();
    storage.prepared_frame.bindless_shape_rows_slot
      = scene.Shapes().OnGpu().GetSrv();
  }
}

auto InitViewsModule::GetShapeStats() const -> resources::ResidencyStats
{
  auto all = resources::ResidencyStats {};
  for (const auto& [_, scene] : prepared_scenes_) {
    all += scene->GetStats();
  }
  return all;
}

auto InitViewsModule::GetDrawStats() const -> resources::ResidencyStats
{
  auto all = resources::ResidencyStats {};
  for (const auto& [_, scene] : prepared_scenes_) {
    all += scene->Draws().GetStats();
  }
  return all;
}

auto InitViewsModule::RemoveViewState(const ViewId view_id) -> void
{
  for (const auto& [_, scene] : prepared_scenes_) {
    scene->ForgetView(view_id);
  }
}

auto InitViewsModule::GetPreparedSceneFrame(const ViewId view_id) const
  -> const PreparedSceneFrame*
{
  const auto it = prepared_views_.find(view_id);
  if (it == prepared_views_.end() || !it->second.published) {
    return nullptr;
  }

  return &it->second.prepared_frame;
}

} // namespace oxygen::vortex
