//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstdint>
#include <exception>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Config/RendererConfig.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Graphics/Common/AllocationBudget.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/ResourceRegistry.h>
#include <Oxygen/Profiling/CpuProfileScope.h>
#include <Oxygen/Profiling/ProfileScope.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Vortex/Internal/PerViewStructuredPublisher.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/Shadows/Internal/ConventionalShadowTargetAllocator.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowMaps.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowStages.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowTables.h>
#include <Oxygen/Vortex/Shadows/Internal/SceneLocalShadows.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowEligibility.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowReferenceBuilder.h>
#include <Oxygen/Vortex/Shadows/Internal/SharedShadowMap.h>
#include <Oxygen/Vortex/Shadows/Passes/CascadeShadowPass.h>
#include <Oxygen/Vortex/Shadows/Passes/ContactShadowCasterDepthPass.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowDepthPass.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowReceiverFitPass.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowSidesPass.h>
#include <Oxygen/Vortex/Shadows/ShadowService.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Shadows/Types/LocalShadows.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowContentLease.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowFrameData.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowSharingDiagnostics.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightingFrameBindings.h>
#include <Oxygen/Vortex/Upload/TransientStructuredBuffer.h>

namespace oxygen::vortex {

namespace {

  //! Samples of the map of a point light, for each pixel.
  auto PointPcfSampleCount(const ShadowQualityTier tier) -> std::uint32_t
  {
    constexpr auto kLow = 1U;
    constexpr auto kMedium = 5U;
    constexpr auto kHigh = 29U;
    switch (tier) {
    case ShadowQualityTier::kLow:
      return kLow;
    case ShadowQualityTier::kMedium:
      return kMedium;
    case ShadowQualityTier::kHigh:
    case ShadowQualityTier::kUltra:
      break;
    }
    return kHigh;
  }

} // namespace

ShadowService::ShadowService(Renderer& renderer)
  : renderer_(renderer)
  , allocator_(
      std::make_unique<shadows::internal::ConventionalShadowTargetAllocator>(
        renderer, [this] -> bool { return MakeRoom(); }))
  , sides_pass_(std::make_unique<shadows::ShadowSidesPass>(renderer))
  , cascade_shadow_pass_(std::make_unique<shadows::CascadeShadowPass>(
      renderer, observer_ptr { allocator_.get() }))
  , contact_depth_pass_(
      std::make_unique<shadows::ContactShadowCasterDepthPass>(renderer))
  , receiver_fit_pass_(
      std::make_unique<shadows::ShadowReceiverFitPass>(renderer))
{
}

ShadowService::~ShadowService() { CloseFramePublications(); }
auto ShadowService::CloseFramePublications() noexcept -> void
{
  for (auto& [view, publication] : published_views_) {
    if (publication.read_set) {
      publication.read_set->Close();
    }
  }
}

auto ShadowService::ClosePublication(const ViewId view) -> void
{
  if (const auto last = published_views_.find(view);
    last != published_views_.end()) {
    last->second.read_set->Close();
    published_views_.erase(last);
  }
}

auto ShadowService::EnsurePublishResources() -> bool
{
  if (bindings_publisher_ != nullptr) {
    return true;
  }

  auto gfx = renderer_.GetGraphics();
  if (gfx == nullptr) {
    return false;
  }

  bindings_publisher_ = std::make_unique<
    internal::PerViewStructuredPublisher<ShadowFrameBindings>>(
    observer_ptr { gfx.get() }, renderer_.GetLightingStagingProvider(),
    observer_ptr { &renderer_.GetInlineTransfersCoordinator() },
    "ShadowFrameBindings");
  const auto make_buffer =
    [&](const std::uint32_t stride,
      const char* label) -> std::unique_ptr<upload::TransientStructuredBuffer> {
    return std::make_unique<upload::TransientStructuredBuffer>(
      observer_ptr { gfx.get() }, renderer_.GetLightingStagingProvider(),
      stride, observer_ptr { &renderer_.GetInlineTransfersCoordinator() },
      label);
  };
  directional_record_buffer_ = make_buffer(
    sizeof(DirectionalShadowRecord), "ShadowService.DirectionalRecords");
  cascade_record_buffer_
    = make_buffer(sizeof(ShadowCascadeBinding), "ShadowService.CascadeRecords");
  directional_reference_buffer_ = make_buffer(
    sizeof(LightShadowReference), "ShadowService.DirectionalReferences");
  return true;
}

auto ShadowService::OnFrameStart(
  const frame::SequenceNumber sequence, const frame::Slot slot) -> void
{
  current_sequence_ = sequence;
  current_slot_ = slot;
  CloseFramePublications();
  published_views_.clear();
  failed_views_.clear();
  last_render_state_ = {
    .frame_sequence = sequence,
    .frame_slot = slot,
  };
  std::erase_if(scenes_,
    [](const auto& entry) -> bool { return !entry.second->HasScene(); });
  local_settings_ = renderer_.GetLocalShadowSettings();
  refinement_sides_left_ = local_settings_.refined_sides_per_frame;
  allocator_->OnFrameStart(sequence, slot);
  // Now, so that their memory is there before a map that views read needs it.
  if (!local_settings_.has_still_maps || !allocator_->HasRoomForStillMaps()) {
    DropStillMaps();
  }
  sides_pass_->OnFrameStart(sequence, slot);
  cascade_shadow_pass_->OnFrameStart(sequence, slot);
  contact_depth_pass_->OnFrameStart(sequence, slot);
  receiver_fit_pass_->OnFrameStart(sequence, slot);
  if (EnsurePublishResources()) {
    bindings_publisher_->OnFrameStart(sequence, slot);
    directional_record_buffer_->OnFrameStart(sequence, slot);
    cascade_record_buffer_->OnFrameStart(sequence, slot);
    directional_reference_buffer_->OnFrameStart(sequence, slot);
  }
}

auto ShadowService::PublishShadowBindings(const ViewId view_id,
  ShadowFrameData& data, const ShaderVisibleIndex fitted_cascades)
  -> ShaderVisibleIndex
{
  if (!EnsurePublishResources()) {
    return kInvalidShaderVisibleIndex;
  }
  const auto write
    = []<typename T>(upload::TransientStructuredBuffer& buffer,
        const std::vector<T>& records, ShaderVisibleIndex& descriptor,
        std::uint32_t& count) -> bool {
    if (records.size() > std::numeric_limits<std::uint32_t>::max()) {
      return false;
    }
    count = static_cast<std::uint32_t>(records.size());
    descriptor = kInvalidShaderVisibleIndex;
    if (records.empty()) {
      return true;
    }
    auto allocation = buffer.Allocate(count);
    if (!allocation || !allocation->srv.IsValid()
      || !allocation->TryWriteRange(std::span(records))) {
      return false;
    }
    descriptor = allocation->srv;
    return true;
  };
  auto& bindings = data.bindings;
  std::uint32_t reference_count = 0U;
  const auto write_cascades = [&]() -> bool {
    if (!fitted_cascades.IsValid()) {
      return write(*cascade_record_buffer_, data.cascades,
        bindings.cascade_records_srv, bindings.cascade_record_count);
    }
    bindings.cascade_records_srv = fitted_cascades;
    bindings.cascade_record_count
      = static_cast<std::uint32_t>(data.cascades.size());
    return true;
  };
  if (!write(*directional_record_buffer_, data.directional_records,
        bindings.directional_records_srv, bindings.directional_record_count)
    || !write_cascades()
    || !write(*directional_reference_buffer_,
      data.directional_shadow_references, data.directional_shadow_map_srv,
      reference_count)) {
    LOG_F(ERROR, "Shadow record publication failed for view {}", view_id.get());
    return kInvalidShaderVisibleIndex;
  }
  bindings.sampling_flags = kShadowSamplingReversedZPcf;
  return internal::SlotOrInvalid(
    bindings_publisher_->Publish(view_id, bindings), view_id,
    "shadow frame bindings");
}

auto ShadowService::PrepareLocalShadows(const SceneLocalShadowInputs& inputs)
  -> void
{
  static const auto kProfile = profiling::CpuProfileScopeDesc {
    .label = "Vortex.Shadows.PrepareLocalShadows",
    .category = profiling::ProfileCategory::kPass,
  };
  const auto profile = profiling::CpuProfileScope(kProfile);

  // So that their maps can be drawn again in the same place.
  for (const auto& view : inputs.views) {
    ClosePublication(view.view_id);
  }
  auto& kept = scenes_[inputs.scene->GetLifetimeId().get()];
  if (kept == nullptr) {
    kept = std::make_unique<SceneLocalShadows>(
      observer_ptr { renderer_.GetGraphics().get() },
      inputs.scene->weak_from_this());
  }
  kept->Prepare(
    inputs, current_sequence_, local_settings_, refinement_sides_left_);
}

auto ShadowService::FindLocalShadows(const FrameShadowInputs& inputs) const
  -> observer_ptr<SceneLocalShadows>
{
  const auto found = inputs.frame_light_set != nullptr
    ? scenes_.find(inputs.frame_light_set->scene_generation)
    : scenes_.end();
  return observer_ptr<SceneLocalShadows> {
    found != scenes_.end() ? found->second.get() : nullptr,
  };
}

auto ShadowService::MakeRoom() -> bool
{
  auto has_more_room = false;
  for (const auto& [_, scene] : scenes_) {
    has_more_room = scene->MakeRoom(current_sequence_) || has_more_room;
  }
  return DropStillMaps() || has_more_room;
}

auto ShadowService::DropStillMaps() -> bool
{
  auto had_any = false;
  for (const auto& [_, scene] : scenes_) {
    had_any = scene->DropStillMaps() || had_any;
  }
  return had_any;
}

auto ShadowService::DrawLocalShadows(SceneLocalShadows& scene,
  const PreparedViewShadowInput& input, PublishedView& view)
  -> shadows::internal::DrawnLocalShadows
{
  const auto drawn = scene.Draw(input,
    {
      .allocator = observer_ptr { allocator_.get() },
      .sides_pass = observer_ptr { sides_pass_.get() },
      .row_write_pass = renderer_.GetRowWritePass(),
      .point_pcf_samples = PointPcfSampleCount(local_settings_.tier),
      .has_still_maps = local_settings_.has_still_maps,
    });

  const auto add_map = [](const shadows::internal::ShadowSlotCore& slot,
                         LocalShadowSummary& summary, auto& surfaces) -> void {
    if (summary.count++ == 0U) {
      summary.first_surface = slot.backing->srv;
    }
    if (!std::ranges::contains(surfaces, slot.backing->texture)) {
      surfaces.push_back(slot.backing->texture);
    }
  };
  for (const auto& shadow : scene.FindView(input.view_id)->lights) {
    if (shadow.coverage != kShadowCoverageComplete) {
      continue;
    }
    view.local_maps.push_back(shadow.map->drawn);
    const auto& slot = *shadow.map->drawn->version->slot;
    if (slot.backing->cube) {
      add_map(slot, view.data.point_maps, view.point_surfaces);
    } else {
      add_map(slot, view.data.spot_maps, view.spot_surfaces);
    }
  }

  const auto& tables = *scene.FindTables(input.view_id);
  const auto light_count = static_cast<std::uint32_t>(tables.Entries().size());
  view.data.local_reference_count = light_count;
  view.data.local_shadow_map_srv = tables.References();
  auto& bindings = view.data.bindings;
  bindings.projected_local_records_srv = tables.SpotRecords();
  bindings.projected_local_record_count
    = tables.SpotRecords().IsValid() ? light_count : 0U;
  bindings.cube_local_records_srv = tables.PointRecords();
  bindings.cube_local_record_count
    = tables.PointRecords().IsValid() ? light_count : 0U;
  return drawn;
}

auto ShadowService::InspectLocalSharing() const -> ShadowSharingDiagnostics
{
  auto result = allocator_->InspectLocalSharing();
  for (const auto& [_, scene] : scenes_) {
    result.aliases += scene->MapUseCount();
  }
  return result;
}

auto ShadowService::InspectLocalShadows(const ViewId view_id) const
  -> LocalShadows
{
  if (published_views_.contains(view_id)) {
    for (const auto& [_, scene] : scenes_) {
      if (const auto tables = scene->FindTables(view_id)) {
        return DescribeRecords(tables->Entries(), scene->Shadowed());
      }
    }
  }
  return {};
}

auto ShadowService::RenderShadowDepths(const FrameShadowInputs& inputs) -> void
{
  // Cache the owning label; steady-state scope entry needs no label allocation.
  static const auto kProfile = profiling::CpuProfileScopeDesc {
    .label = "Vortex.Shadows.RecordDepths",
    .category = profiling::ProfileCategory::kPass,
  };
  const auto profile = profiling::CpuProfileScope(kProfile);
  last_render_state_.attached_map_uses = 0;
  last_render_state_.attached_backing_uses = 0;
  last_render_state_.published_view_count = 0U;
  last_render_state_.directional_view_count = 0U;
  last_render_state_.spot_view_count = 0U;
  last_render_state_.point_view_count = 0U;
  last_render_state_.rendered_cascade_count = 0U;
  last_render_state_.rendered_spot_shadow_count = 0U;
  last_render_state_.rendered_point_shadow_count = 0U;
  last_render_state_.local_side_count = 0U;
  last_render_state_.copied_local_side_count = 0U;
  last_render_state_.still_side_count = 0U;
  last_render_state_.submitted_draw_count = 0U;
  last_render_state_.shadow_caster_draw_count = 0U;
  last_render_state_.selection_epoch = inputs.frame_light_set != nullptr
    ? inputs.frame_light_set->selection_epoch
    : 0U;

  const auto directional_lights = inputs.frame_light_set != nullptr
    ? std::span<const FrameDirectionalLightSelection>(
        inputs.frame_light_set->directional_lights)
    : std::span<const FrameDirectionalLightSelection> {};
  cascade_shadow_pass_->RetainDirectionalSources(directional_lights);
  const auto scene = FindLocalShadows(inputs);
  for (const auto& view_input : inputs.active_views) {
    failed_views_.erase(view_input.view_id);
    ClosePublication(view_input.view_id);
    try {
      auto published = PublishedView {};
      auto& view_data = published.data;
      auto& directional_surfaces = published.directional_surfaces;
      auto rendered_cascade_count = 0U;
      auto local_lights = shadows::internal::DrawnLocalShadows {};
      auto submitted_draw_count = 0U;
      auto shadow_caster_draw_count = 0U;

      // Every light's loose cascades first: the receiver fit narrows all of
      // the view's cascades at once, before any of them draws.
      struct PreparedDirectional {
        observer_ptr<const FrameDirectionalLightSelection> light;
        shadows::CascadeShadowPass::ViewShadowPassState state;
        std::uint32_t first_cascade { 0U };
      };
      auto prepared_directionals = std::vector<PreparedDirectional> {};
      for (const auto& [index, light] :
        std::views::enumerate(directional_lights)) {
        if (light.cascade_count == 0U
          || !shadows::internal::HasDirectionalShadowInfluence(light)) {
          continue;
        }
        const auto selection_index
          = LightSelectionIndex { static_cast<std::uint32_t>(index) };
        auto view_state = cascade_shadow_pass_->PrepareDirectionalView(
          view_input, light, selection_index);
        const auto first_cascade = ShadowCascadeIndex {
          static_cast<std::uint32_t>(view_data.cascades.size())
        };
        for (auto& family : view_state.frame_data.directional_records) {
          family.selection_index = selection_index;
          family.first_cascade = first_cascade;
          view_data.directional_records.push_back(family);
        }
        view_data.cascades.insert(view_data.cascades.end(),
          view_state.frame_data.cascades.begin(),
          view_state.frame_data.cascades.end());
        prepared_directionals.push_back({
          .light = observer_ptr { &light },
          .state = std::move(view_state),
          .first_cascade = first_cascade.get(),
        });
      }
      const auto fitted = inputs.view_recorder != nullptr
          && inputs.receivers.has_value()
          && inputs.receivers->view_id == view_input.view_id
          && view_input.prepared_scene != nullptr
        ? receiver_fit_pass_->Record(*inputs.view_recorder, view_input.view_id,
            *view_input.prepared_scene, *inputs.receivers,
            std::span(view_data.cascades))
        : std::nullopt;
      if (!fitted) {
        receiver_fit_pass_->RemoveView(view_input.view_id);
      }
      for (auto& [light, view_state, first_cascade] : prepared_directionals) {
        cascade_shadow_pass_->RecordDirectionalView(view_input, *light,
          view_state,
          fitted
            ? std::optional { shadows::ShadowDepthPass::FittedCascadeSource {
                .records_srv = fitted->records_srv,
                .receiver_mask_srv = fitted->receiver_mask_srv,
                .first_cascade = first_cascade,
              } }
            : std::nullopt,
          inputs.receivers.has_value()
              && inputs.receivers->view_id == view_input.view_id
            ? inputs.view_recorder
            : nullptr);
        directional_surfaces.push_back(std::move(view_state.shadow_surface));
        rendered_cascade_count += view_state.rendered_cascade_count;
        submitted_draw_count += view_state.submitted_draw_count;
        shadow_caster_draw_count = (std::max)(shadow_caster_draw_count,
          view_state.shadow_caster_draw_count);
      }

      if (scene != nullptr && scene->FindView(view_input.view_id) != nullptr) {
        local_lights = DrawLocalShadows(*scene, view_input, published);
        submitted_draw_count += local_lights.caster_count
          * (local_lights.side_count + local_lights.still_side_count);
        shadow_caster_draw_count
          = (std::max)(shadow_caster_draw_count, local_lights.caster_count);
      }

      const auto split_identity
        = [](const std::uint64_t value) -> std::array<std::uint32_t, 2> {
        constexpr auto kHighWordShift = 32U;
        return {
          static_cast<std::uint32_t>(value),
          static_cast<std::uint32_t>(value >> kHighWordShift),
        };
      };
      view_data.bindings.frame_sequence
        = split_identity(current_sequence_.get());
      if (inputs.frame_light_set != nullptr) {
        view_data.bindings.scene_generation
          = split_identity(inputs.frame_light_set->scene_generation);
        view_data.bindings.selection_revision
          = split_identity(inputs.frame_light_set->selection_epoch);
      }
      if (view_input.lighting_bindings != nullptr) {
        view_data.bindings.view_generation
          = view_input.lighting_bindings->view_generation;
        view_data.bindings.view_status_srv
          = view_input.lighting_bindings->build_status_srv;
      }
      if (view_input.resolved_view != nullptr) {
        const auto viewport = view_input.resolved_view->Viewport();
        view_data.bindings.contact_content_origin_px
          = { viewport.top_left_x, viewport.top_left_y };
        view_data.bindings.contact_content_extent_px
          = { viewport.width, viewport.height };
      }
      if (inputs.frame_light_set != nullptr) {
        const auto references
          = shadows::internal::BuildDirectionalShadowReferences(
            *inputs.frame_light_set, view_data);
        if (!references) {
          auto failure = references.error();
          failure.view_id = view_input.view_id;
          failed_views_.insert_or_assign(view_input.view_id, failure);
          continue;
        }
      }
      const bool needs_contact = renderer_.GetContactShadowsEnabled()
        && inputs.frame_light_set != nullptr
        && shadows::internal::NeedsContactShadows(*inputs.frame_light_set,
          inputs.local_lights, view_input.resolved_view.get());
      if (needs_contact) {
        published.contact_surface
          = contact_depth_pass_->Record(view_input, view_data.bindings);
        if (!published.contact_surface) {
          failed_views_.insert_or_assign(view_input.view_id,
            LightingPreparationFailure {
              .error = LightingPreparationError::kMissingShadow,
              .view_id = view_input.view_id,
            });
          continue;
        }
      } else {
        contact_depth_pass_->RemoveView(view_input.view_id);
      }
      const auto before
        = renderer_.GetLightingAllocationBudget()->Snapshot().rejected_requests;
      const auto slot = PublishShadowBindings(view_input.view_id, view_data,
        fitted ? fitted->records_srv : kInvalidShaderVisibleIndex);
      if (!slot.IsValid()) {
        const auto snapshot
          = renderer_.GetLightingAllocationBudget()->Snapshot();
        const auto budget_failed = snapshot.rejected_requests != before;
        failed_views_.insert_or_assign(view_input.view_id,
          LightingPreparationFailure {
            .error = budget_failed
              ? LightingPreparationError::kBudgetExceeded
              : LightingPreparationError::kAllocationFailed,
            .view_id = view_input.view_id,
            .requested_bytes
            = budget_failed ? snapshot.last_requested : SizeBytes { 0U },
            .available_bytes
            = budget_failed ? snapshot.last_available : SizeBytes { 0U },
          });
        continue;
      }

      last_render_state_.published_view_count += 1U;
      last_render_state_.rendered_cascade_count += rendered_cascade_count;
      last_render_state_.rendered_spot_shadow_count += local_lights.spot_maps;
      last_render_state_.rendered_point_shadow_count += local_lights.point_maps;
      last_render_state_.local_side_count += local_lights.side_count;
      last_render_state_.copied_local_side_count
        += local_lights.copied_side_count;
      last_render_state_.still_side_count += local_lights.still_side_count;
      last_render_state_.submitted_draw_count += submitted_draw_count;
      last_render_state_.shadow_caster_draw_count += shadow_caster_draw_count;
      if (view_data.bindings.directional_record_count > 0U) {
        last_render_state_.directional_view_count += 1U;
      }
      if (view_data.spot_maps.count > 0U) {
        last_render_state_.spot_view_count += 1U;
      }
      if (view_data.point_maps.count > 0U) {
        last_render_state_.point_view_count += 1U;
      }
      const auto revision = view_input.prepared_scene
        ? view_input.prepared_scene->preparation_revision
        : 0;
      published.slot = slot;
      published.read_set = std::make_shared<ShadowFrameReadSet>(
        current_sequence_, revision, slot, published.local_maps);
      published_views_.insert_or_assign(
        view_input.view_id, std::move(published));
    } catch (const graphics::AllocationBudgetExceeded&) {
      const auto snapshot = renderer_.GetLightingAllocationBudget()->Snapshot();
      failed_views_.insert_or_assign(view_input.view_id,
        LightingPreparationFailure {
          .error = LightingPreparationError::kBudgetExceeded,
          .view_id = view_input.view_id,
          .requested_bytes = snapshot.last_requested,
          .available_bytes = snapshot.last_available,
        });
    } catch (const std::exception& error) {
      LOG_F(ERROR, "Shadow preparation/rendering failed for view {}: {}",
        view_input.view_id.get(), error.what());
      failed_views_.insert_or_assign(view_input.view_id,
        LightingPreparationFailure {
          .error = LightingPreparationError::kAllocationFailed,
          .view_id = view_input.view_id,
        });
    }
  }
}

auto ShadowService::InspectPreparationFailure(ViewId view_id) const
  -> observer_ptr<const LightingPreparationFailure>
{
  const auto it = failed_views_.find(view_id);
  return it == failed_views_.end() ? nullptr : make_observer(&it->second);
}

auto ShadowService::InspectShadowData(const ViewId view_id) const
  -> observer_ptr<const ShadowFrameData>
{
  const auto it = published_views_.find(view_id);
  return it != published_views_.end() ? make_observer(&it->second.data)
                                      : nullptr;
}

auto ShadowService::InspectDirectionalShadowSurfaces(const ViewId view_id) const
  -> std::span<const std::shared_ptr<graphics::Texture>>
{
  const auto it = published_views_.find(view_id);
  return it != published_views_.end()
    ? std::span<const std::shared_ptr<graphics::Texture>>(
        it->second.directional_surfaces)
    : std::span<const std::shared_ptr<graphics::Texture>> {};
}

auto ShadowService::InspectSpotShadowSurfaces(const ViewId view_id) const
  -> std::span<const std::shared_ptr<graphics::Texture>>
{
  const auto it = published_views_.find(view_id);
  return it != published_views_.end()
    ? std::span<const std::shared_ptr<graphics::Texture>>(
        it->second.spot_surfaces)
    : std::span<const std::shared_ptr<graphics::Texture>> {};
}

auto ShadowService::InspectPointShadowSurfaces(const ViewId view_id) const
  -> std::span<const std::shared_ptr<graphics::Texture>>
{
  const auto it = published_views_.find(view_id);
  return it != published_views_.end()
    ? std::span<const std::shared_ptr<graphics::Texture>>(
        it->second.point_surfaces)
    : std::span<const std::shared_ptr<graphics::Texture>> {};
}

auto ShadowService::RemoveViewState(const ViewId view_id) -> void
{
  receiver_fit_pass_->RemoveView(view_id);
  contact_depth_pass_->RemoveView(view_id);
  for (const auto& [_, scene] : scenes_) {
    scene->ForgetView(view_id);
  }
}

auto ShadowService::InspectReceiverFit(const ViewId view_id) const
  -> std::optional<shadows::ShadowReceiverFitPass::Inspection>
{
  return receiver_fit_pass_->Inspect(view_id);
}

auto ShadowService::ResolveShadowFrameSlot(const ViewId view_id) const
  -> ShaderVisibleIndex
{
  const auto it = published_views_.find(view_id);
  return it != published_views_.end()
    ? it->second.slot
    : ShaderVisibleIndex { kInvalidShaderVisibleIndex };
}

auto ShadowService::InspectContactShadowSurface(const ViewId view_id) const
  -> std::shared_ptr<const graphics::Texture>
{
  const auto it = published_views_.find(view_id);
  return it != published_views_.end() ? it->second.contact_surface : nullptr;
}

auto ShadowService::InspectReadSet(ViewId view) const
  -> std::shared_ptr<const ShadowFrameReadSet>
{
  const auto found = published_views_.find(view);
  return found == published_views_.end() ? nullptr : found->second.read_set;
}
auto ShadowService::AttachLocalReads(ViewId view, frame::SequenceNumber frame,
  std::uint64_t preparation_revision, graphics::CommandRecorder& recorder)
  -> void
{
  const auto read_set = InspectReadSet(view);
  if (!read_set) {
    throw std::logic_error("Local shadow publication is unavailable");
  }
  const auto attached = read_set->Attach(frame, preparation_revision, recorder,
    renderer_.GetGraphics()->GetResourceRegistry());
  if (!attached) {
    throw std::logic_error("Local shadow read set is not ready for attachment");
  }
  last_render_state_.attached_map_uses
    += static_cast<uint32_t>(attached->map_uses);
  last_render_state_.attached_backing_uses
    += static_cast<uint32_t>(attached->backing_uses);
}
auto ShadowService::RetainLocalContent(
  ViewId view, scene::NodeHandle light) const -> ShadowContentLease
{
  const auto found = published_views_.find(view);
  if (found == published_views_.end()) {
    return {};
  }
  for (const auto& [_, scene] : scenes_) {
    const auto kept = scene->FindView(view);
    if (kept == nullptr) {
      continue;
    }
    for (const auto& [shadow, known] :
      std::views::zip(kept->lights, scene->Shadowed().lights)) {
      if (known.source_node != light
        || shadow.coverage != kShadowCoverageComplete) {
        continue;
      }
      const auto& map = shadow.map->drawn;
      auto lease
        = renderer_.GetGraphics()->GetResourceRegistry().AcquireManaged(
          map->version->slot->backing->registration.Identity());
      if (!lease) {
        return {};
      }
      return { map, std::move(*lease) };
    }
  }
  return {};
}

} // namespace oxygen::vortex
