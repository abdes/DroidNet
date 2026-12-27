//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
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
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/PostProcess.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Profiling/CpuProfileScope.h>
#include <Oxygen/Profiling/ProfileScope.h>
#include <Oxygen/Scene/Detail/RenderableComponent.h>
#include <Oxygen/Scene/Environment/PostProcessVolume.h>
#include <Oxygen/Scene/Environment/SceneEnvironment.h>
#include <Oxygen/Scene/ExposureSettings.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/SceneSync/RuntimeMotionProducerModule.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/PostProcess/PostProcessService.h>
#include <Oxygen/Vortex/RenderContext.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/Resources/GeometryResidency.h>
#include <Oxygen/Vortex/Resources/MaterialResidency.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/ScenePrep/PreparedScene.h>
#include <Oxygen/Vortex/ScenePrep/SceneDraws.h>
#include <Oxygen/Vortex/ScenePrep/ViewDraws.h>
#include <Oxygen/Vortex/SceneRenderer/SceneTextures.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/InitViews/InitViewsModule.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/InitViews/MaterialMotion.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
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
    const RenderContext& ctx) -> void
  {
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

  //! What moves the draws of a scene, at the index of their rows.
  struct DrawMotion {
    std::vector<VelocityDrawMetadata> rows;
    //! Those whose motion differs from the one of their vertices, by pipeline.
    std::vector<DrawWithState> motion_vector_draws;
  };

  auto HasGeometry(const scene::Scene& scene, const scene::NodeHandle& node,
    const data::AssetKey& geometry) -> bool
  {
    using scene::detail::RenderableComponent;
    const auto found = scene.TryGetNodeImpl(node);
    if (found == nullptr || !found->HasComponent<RenderableComponent>()) {
      return false;
    }
    const auto& now = found->GetComponent<RenderableComponent>().GetGeometry();
    return now != nullptr && now->GetAssetKey() == geometry;
  }

  auto MotionOfRows(const MaterialMotion& motion, const scene::Scene& scene,
    const sceneprep::PreparedScene& prepared) -> DrawMotion
  {
    if (motion.parts.empty()) {
      return {};
    }
    const auto& draws = prepared.Draws();
    auto moving = DrawMotion {};
    moving.rows.resize(draws.Rows().RowCount());
    for (const auto& part : motion.parts) {
      const auto& key = part.key;
      const auto shape = prepared.FindShape(key.node_handle);
      if (shape == kInvalidShapeIndex
        || !HasGeometry(scene, key.node_handle, key.geometry_asset_key)) {
        continue;
      }
      for (const auto draw : draws.DrawsOf(shape, key.lod_index)) {
        const auto& row = draws.Rows().At(draw);
        if (row.part.submesh != key.submesh_index) {
          continue;
        }
        moving.rows.at(draw.get()) = part.publications;
        if (part.has_motion_vector_offset
          && !row.passes.IsSet(PassMaskBit::kTransparent)) {
          moving.motion_vector_draws.push_back({
            .draw_index = draw.get(),
            .state = PipelineStateOf(row.passes),
          });
        }
      }
    }
    std::ranges::stable_sort(
      moving.motion_vector_draws, {}, [](const DrawWithState& draw) -> auto {
        return sceneprep::BinOf(draw.state);
      });
    return moving;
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

    content_ = {
      .meshes = renderer_.GetGeometryResidency(),
      .materials = renderer_.GetMaterialResidency(),
    };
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

    row_write_pass_ = renderer_.GetRowWritePass();
  }
}

InitViewsModule::~InitViewsModule() = default;

auto InitViewsModule::OnFrameStart(const frame::Slot slot) -> void
{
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
  if (scene == nullptr) {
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
    velocity_draw_metadata_buffer_.get(), ctx);
  const auto prepared_scene = KeepScene(ctx);
  if (prepared_scene != nullptr) {
    prepared_scene->Prepare(ctx.frame_sequence);
  }
  const auto runtime_motion_producer
    = renderer_.GetRuntimeMotionProducerModule();
  const auto runtime_motion_snapshot = runtime_motion_producer != nullptr
    ? runtime_motion_producer->GetPublishedSnapshot(
        observer_ptr { scene.get() })
    : nullptr;
  const auto motion = CollectMaterialMotion(
    runtime_motion_snapshot, renderer_.GetDeformationHistoryCache());

  for (const auto& view_entry : ctx.frame_views) {
    if (!view_entry.is_scene_view || view_entry.resolved_view == nullptr) {
      continue;
    }

    auto [it, _] = prepared_views_.try_emplace(view_entry.view_id);
    auto& storage = it->second;

    storage.prepared_frame = {};
    if (prepared_scene != nullptr) {
      PrepareView(*prepared_scene, view_entry);
    }
    if (next_preparation_revision_
      == std::numeric_limits<std::uint64_t>::max()) {
      throw std::overflow_error("Scene preparation revisions exhausted");
    }
    storage.prepared_frame.preparation_revision = next_preparation_revision_++;
    storage.prepared_frame.exposure
      = ResolvePreparedFrameExposure(*scene, view_entry, post_process_);
    storage.published = true;
  }
  std::erase_if(prepared_views_,
    [](const auto& entry) -> bool { return !entry.second.published; });

  if (prepared_scene != nullptr) {
    UploadRows(*prepared_scene);
    PublishDraws(*prepared_scene);
    PublishMotion(motion, *prepared_scene);
  }
}

auto InitViewsModule::PrepareView(sceneprep::PreparedScene& scene,
  const RenderContext::ViewExecutionEntry& entry) -> void
{
  const auto keeps_state
    = entry.view_state_handle != CompositionView::kInvalidViewStateHandle;
  const auto& camera = *entry.resolved_view;
  auto& view = scene.StartView(entry.view_id, keeps_state);
  view.lods.Choose(scene.GetLodInputs(),
    {
      .position = camera.CameraPosition(),
      .focal_length = camera.FocalLengthPixels(),
    });
  scene.PrepareDraws(view, sceneprep::ViewDepth { camera }, content_);
}

auto InitViewsModule::UploadRows(sceneprep::PreparedScene& scene) -> void
{
  // All views have asked for their meshes by now.
  content_.meshes->EnsureFrameResources();
  const auto& materials = content_.materials;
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

auto InitViewsModule::PublishDraws(sceneprep::PreparedScene& scene) -> void
{
  const auto& draws = scene.Draws();
  const auto opaque = draws.Bins().Runs();
  for (auto& [view, storage] : prepared_views_) {
    const auto& shown = scene.View(view);
    storage.draw_runs = opaque;
    storage.draw_runs.append_range(shown.draws.Runs(draws.Rows()));

    auto& frame = storage.prepared_frame;
    frame.scene.reset(&scene);
    frame.view.reset(&shown);
    frame.draw_runs = storage.draw_runs;
    frame.opaque_runs = frame.draw_runs.first(opaque.size());
    frame.transparent_runs = frame.draw_runs.subspan(opaque.size());
    frame.shadow_casters = scene.ShadowCastersOf(view);
    frame.transparent_triangle_count = shown.draws.TriangleCount(draws.Rows());
    frame.draw_row_count = static_cast<std::uint32_t>(draws.Rows().RowCount());
    frame.bindless_draw_rows_slot = draws.Rows().OnGpu().GetSrv();
    frame.bindless_shown_lods_slot = shown.lods_on_gpu.OnGpu().GetSrv();
  }
}

auto InitViewsModule::PublishMotion(const MaterialMotion& motion,
  const sceneprep::PreparedScene& prepared) -> void
{
  if (motion.parts.empty()) {
    return;
  }
  const auto current_offsets
    = PublishTransientPayload(current_material_wpo_buffer_.get(),
      std::span { motion.current_offsets }, "current material WPO");
  const auto previous_offsets
    = PublishTransientPayload(previous_material_wpo_buffer_.get(),
      std::span { motion.previous_offsets }, "previous material WPO");
  const auto current_motion_vectors
    = PublishTransientPayload(current_motion_vector_status_buffer_.get(),
      std::span { motion.current_motion_vectors },
      "current motion-vector status");
  const auto previous_motion_vectors
    = PublishTransientPayload(previous_motion_vector_status_buffer_.get(),
      std::span { motion.previous_motion_vectors },
      "previous motion-vector status");

  const auto scene = prepared.GetScene();
  CHECK_F(scene != nullptr, "a scene that has ended is drawn");
  const auto of_rows = MotionOfRows(motion, *scene, prepared);
  const auto rows
    = PublishTransientPayload(velocity_draw_metadata_buffer_.get(),
      std::span { of_rows.rows }, "motion of the draws");
  for (auto& [_, storage] : prepared_views_) {
    storage.motion_vector_draws = of_rows.motion_vector_draws;
    auto& frame = storage.prepared_frame;
    frame.motion_vector_draws = storage.motion_vector_draws;
    frame.bindless_current_material_wpo_slot = current_offsets;
    frame.bindless_previous_material_wpo_slot = previous_offsets;
    frame.bindless_current_motion_vector_status_slot = current_motion_vectors;
    frame.bindless_previous_motion_vector_status_slot = previous_motion_vectors;
    frame.bindless_draw_motion_slot = rows;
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
