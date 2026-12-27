//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <exception>
#include <expected>
#include <memory>
#include <optional>
#include <utility>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Graphics/Common/AllocationBudget.h>
#include <Oxygen/Profiling/CpuProfileScope.h>
#include <Oxygen/Profiling/ProfileScope.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Vortex/Lighting/Internal/ForwardLightPublisher.h>
#include <Oxygen/Vortex/Lighting/Internal/LightGridBuilder.h>
#include <Oxygen/Vortex/Lighting/Internal/SceneLocalLights.h>
#include <Oxygen/Vortex/Lighting/LightingService.h>
#include <Oxygen/Vortex/Lighting/Passes/DeferredLightPass.h>
#include <Oxygen/Vortex/Lighting/Types/DeferredShadowInputs.h>
#include <Oxygen/Vortex/Lighting/Types/FrameLightingInputs.h>
#include <Oxygen/Vortex/Lighting/Types/LightGridResources.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/Lighting/Types/LocalLightTables.h>
#include <Oxygen/Vortex/RenderContext.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/SceneRenderer/SceneTextures.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowFrameData.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightingFrameBindings.h>
#include <Oxygen/Vortex/Types/LocalLight.h>

namespace oxygen::vortex {

LightingService::LightingService(Renderer& renderer)
  : renderer_(renderer)
  , allocation_budget_(renderer.GetLightingAllocationBudget())
  , light_grid_builder_(
      std::make_unique<lighting::internal::LightGridBuilder>())
  , publisher_(
      std::make_unique<lighting::internal::ForwardLightPublisher>(renderer))
  , deferred_pass_(std::make_unique<lighting::DeferredLightPass>(renderer))
{
}

LightingService::~LightingService() = default;

auto LightingService::OnFrameStart(
  const frame::SequenceNumber sequence, const frame::Slot slot) -> void
{
  current_sequence_ = sequence;
  current_slot_ = slot;
  last_grid_build_state_ = {
    .frame_sequence = sequence,
    .frame_slot = slot,
  };
  last_deferred_lighting_state_ = {};
  prepared_lighting_.reset();
  std::erase_if(scene_local_lights_, [](const auto& entry) -> bool {
    return entry.second->GetScene() == nullptr;
  });
  for (const auto& [_, lights] : scene_local_lights_) {
    lights->OnFrameStart(slot);
  }
  light_grid_builder_->OnFrameStart(sequence, slot);
  publisher_->OnFrameStart(sequence, slot);
  deferred_pass_->OnFrameStart(sequence, slot);
}

auto LightingService::InspectCompletedGrid(ViewId view_id) const
  -> std::optional<CompletedLightGridBuild>
{
  return publisher_->InspectCompletedGrid(view_id);
}

auto LightingService::InspectGridResources(ViewId view_id) const
  -> LightGridResources
{
  return publisher_->InspectGridResources(view_id);
}

auto LightingService::AttachResources(
  const ViewId view_id, graphics::CommandRecorder& recorder) const -> bool
{
  return publisher_->AttachResources(view_id, recorder);
}

auto LightingService::PrepareLocalLights(const scene::Scene& scene)
  -> LocalLights
{
  static const auto kProfile = profiling::CpuProfileScopeDesc {
    .label = "Vortex.Lighting.PrepareLocalLights",
    .category = profiling::ProfileCategory::kPass,
  };
  const auto profile = profiling::CpuProfileScope(kProfile);
  auto& kept = scene_local_lights_[scene.GetLifetimeId().get()];
  if (kept == nullptr) {
    kept = std::make_unique<lighting::internal::SceneLocalLights>(
      observer_ptr { renderer_.GetGraphics().get() }, scene.weak_from_this());
    kept->OnFrameStart(current_slot_);
  }
  kept->Prepare();
  return kept->Lights();
}

auto LightingService::SendLocalLights(const std::uint64_t scene_generation)
  -> std::expected<LocalLightTables, LightingPreparationFailure>
{
  const auto found = scene_local_lights_.find(scene_generation);
  if (found == scene_local_lights_.end()) {
    return LocalLightTables {};
  }
  auto& lights = *found->second;
  if (auto failure = lights.FindFailure()) {
    return std::unexpected(std::move(*failure));
  }
  const auto row_write_pass = renderer_.GetRowWritePass();
  if (row_write_pass == nullptr || !lights.SendChanges(*row_write_pass)) {
    return std::unexpected(LightingPreparationFailure {
      .error = LightingPreparationError::kAllocationFailed,
      .family = LightingSelectionFamily::kLocal,
    });
  }
  return lights.Tables();
}

auto LightingService::GetLocalLightStats() const -> resources::ResidencyStats
{
  auto all = resources::ResidencyStats {};
  for (const auto& [_, lights] : scene_local_lights_) {
    all += lights->GetStats();
  }
  return all;
}

auto LightingService::BuildLightGrid(const FrameLightingInputs& inputs)
  -> std::expected<void, LightingPreparationFailure>
{
  try {
    prepared_lighting_.reset();
    publisher_->InvalidateViews();
    last_grid_build_state_
      = { .frame_sequence = current_sequence_, .frame_slot = current_slot_ };
    const auto lights = SendLocalLights(inputs.frame_light_set != nullptr
        ? inputs.frame_light_set->scene_generation
        : 0U);
    if (!lights) {
      return std::unexpected(lights.error());
    }
    auto built = light_grid_builder_->Build(inputs, *lights);
    if (!built) {
      return std::unexpected(built.error());
    }
    const auto before = allocation_budget_->Snapshot().rejected_requests;
    const auto publication = publisher_->Publish(*built);
    if (!publication) {
      const auto snapshot = allocation_budget_->Snapshot();
      if (snapshot.rejected_requests != before) {
        return std::unexpected(LightingPreparationFailure {
          .error = LightingPreparationError::kBudgetExceeded,
          .requested_bytes = snapshot.last_requested,
          .available_bytes = snapshot.last_available,
        });
      }
      return std::unexpected(publication.error());
    }
    prepared_lighting_
      = std::make_unique<lighting::internal::BuiltLightGridFrame>(
        std::move(*built));

    const auto& stats = light_grid_builder_->GetLastBuildStats();
    last_grid_build_state_ = {
      .frame_sequence = stats.frame_sequence,
      .frame_slot = stats.frame_slot,
      .build_count = stats.build_count,
      .published_view_count = stats.published_view_count,
      .directional_light_count = stats.directional_light_count,
      .local_light_count = stats.local_light_count,
      .selection_epoch = stats.selection_epoch,
    };
    return {};
  } catch (const graphics::AllocationBudgetExceeded&) {
    const auto snapshot = allocation_budget_->Snapshot();
    return std::unexpected(LightingPreparationFailure {
      .error = LightingPreparationError::kBudgetExceeded,
      .requested_bytes = snapshot.last_requested,
      .available_bytes = snapshot.last_available,
    });
  } catch (const std::exception&) {
    return std::unexpected(LightingPreparationFailure {
      .error = LightingPreparationError::kAllocationFailed,
    });
  }
}

auto LightingService::PublishShadowReferences(
  const ViewId view_id, const ShadowFrameData& shadows)
  -> std::expected<void, LightingPreparationFailure>
{
  // Cache the owning label; steady-state scope entry needs no label allocation.
  static const auto kProfile = profiling::CpuProfileScopeDesc {
    .label = "Vortex.Lighting.PublishShadowReferences",
    .category = profiling::ProfileCategory::kPass,
  };
  const auto profile = profiling::CpuProfileScope(kProfile);
  return publisher_->PublishShadowReferences(view_id, shadows);
}

auto LightingService::RenderDeferredLighting(RenderContext& ctx,
  graphics::CommandRecorder& recorder, const SceneTextures& scene_textures,
  const FrameLightSelection& frame_light_set,
  const DeferredShadowInputs& shadows) -> bool
{
  if (!prepared_lighting_
    || prepared_lighting_->selection_epoch != frame_light_set.selection_epoch
    || !AttachResources(ctx.current_view.view_id, recorder)) {
    last_deferred_lighting_state_ = {};
    return false;
  }
  try {
    auto lit = deferred_pass_->Record(
      ctx, recorder, scene_textures, *prepared_lighting_, shadows);
    if (!lit) {
      last_deferred_lighting_state_ = {};
      return false;
    }
    last_deferred_lighting_state_ = std::move(*lit);
  } catch (const std::exception&) {
    last_deferred_lighting_state_ = {};
    return false;
  }
  return true;
}

auto LightingService::InspectForwardLightBindings(const ViewId view_id) const
  -> observer_ptr<const LightingFrameBindings>
{
  return publisher_->InspectBindings(view_id);
}

auto LightingService::ResolveLightingFrameSlot(const ViewId view_id) const
  -> ShaderVisibleIndex
{
  return publisher_->ResolveBindingSlot(view_id);
}

} // namespace oxygen::vortex
