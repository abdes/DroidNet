//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <unordered_set>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Config/RendererConfig.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/Shadows/Internal/CascadeShadowSetup.h>
#include <Oxygen/Vortex/Shadows/Internal/ConventionalShadowTargetAllocator.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowProjection.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowQuality.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowRequest.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowEligibility.h>
#include <Oxygen/Vortex/Shadows/Internal/SharedShadowMap.h>
#include <Oxygen/Vortex/Shadows/Passes/CascadeShadowPass.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowDepthPass.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowSidesPass.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowSharingDiagnostics.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/ShadowCasterSource.h>

namespace oxygen::vortex::shadows {

namespace {

  //! PCF taps per point-shadow lookup at each quality tier.
  constexpr std::uint32_t kLowPointPcfSamples = 1U;
  constexpr std::uint32_t kMediumPointPcfSamples = 5U;
  constexpr std::uint32_t kHighPointPcfSamples = 29U;

  auto PointPcfSampleCount(const ShadowQualityTier tier) -> std::uint32_t
  {
    switch (tier) {
    case ShadowQualityTier::kLow:
      return kLowPointPcfSamples;
    case ShadowQualityTier::kMedium:
      return kMediumPointPcfSamples;
    case ShadowQualityTier::kHigh:
    case ShadowQualityTier::kUltra:
      return kHighPointPcfSamples;
    }
    return kHighPointPcfSamples;
  }

  //! Sides that are drawn in one frame only for another resolution: two point
  //! lights, or twelve spots. When the camera moves fast, all others wait.
  constexpr std::uint32_t kRefinementSidesPerFrame = 12U;

  //! How often `from` would have to double or halve to be `to`.
  auto ResolutionSteps(const std::uint32_t from, const std::uint32_t to)
    -> std::uint32_t
  {
    const auto [low, high] = std::minmax(from, to);
    return static_cast<std::uint32_t>(
      std::bit_width(high) - std::bit_width(low));
  }

  auto SideCount(const internal::LocalShadowRequest& request) -> std::uint32_t
  {
    return request.IsCube() ? kCubeLocalShadowFaceCount : 1U;
  }

} // namespace

CascadeShadowPass::CascadeShadowPass(Renderer& renderer)
  : renderer_(renderer)
  , cascade_setup_(std::make_unique<internal::CascadeShadowSetup>())
  , allocator_(
      std::make_unique<internal::ConventionalShadowTargetAllocator>(renderer))
  , depth_pass_(std::make_unique<ShadowDepthPass>(renderer))
  , sides_pass_(std::make_unique<ShadowSidesPass>(renderer))
{
}

CascadeShadowPass::~CascadeShadowPass() = default;

auto CascadeShadowPass::InspectLocalSharing() const -> ShadowSharingDiagnostics
{
  auto result = allocator_->InspectLocalSharing();
  for (const auto& [id, prepared] : prepared_locals_) {
    result.prepared_request_bytes
      += prepared.requests.capacity() * sizeof(internal::LocalShadowRequest);
    for (const auto& request : prepared.requests) {
      result.prepared_request_bytes
        += (request.content.casters.capacity()
             * sizeof(std::shared_ptr<const ShadowCasterRecord>))
        + (request.caster_hash_scratch.capacity() * sizeof(std::uint64_t));
    }
  }
  return result;
}

auto CascadeShadowPass::OnFrameStart(
  const frame::SequenceNumber sequence, const frame::Slot slot) -> void
{
  std::erase_if(prepared_locals_, [&](const auto& entry) -> auto {
    return entry.second.frame != current_sequence_;
  });
  allocator_->OnFrameStart(sequence, slot);
  depth_pass_->OnFrameStart(sequence, slot);
  sides_pass_->OnFrameStart(sequence, slot);
  refinement_sides_left_ = kRefinementSidesPerFrame;
  std::erase_if(quality_history_, [this](const auto& entry) -> auto {
    return entry.second.last_used != current_sequence_;
  });
  current_sequence_ = sequence;
}

auto CascadeShadowPass::RefineWaitingMaps(
  const std::span<const PreparedViewShadowInput> views,
  const std::span<const FrameLocalLightSelection> lights) -> void
{
  struct Candidate {
    observer_ptr<const PreparedViewShadowInput> view;
    observer_ptr<PreparedLocalView> prepared;
    WaitingRequest waiting;
  };
  auto candidates = std::vector<Candidate> {};
  for (const auto& view : views) {
    const auto found = prepared_locals_.find(view.view_id);
    if (found == prepared_locals_.end()) {
      continue;
    }
    for (const auto& waiting : found->second.waiting) {
      candidates.push_back({
        .view = observer_ptr { &view },
        .prepared = observer_ptr { &found->second },
        .waiting = waiting,
      });
    }
  }
  // The most wrong resolution first, then the one that waits longest.
  std::ranges::stable_sort(
    candidates, [](const Candidate& a, const Candidate& b) -> bool {
      return a.waiting.steps != b.waiting.steps
        ? a.waiting.steps > b.waiting.steps
        : a.waiting.since < b.waiting.since;
    });
  for (const auto& [view, prepared, waiting] : candidates) {
    auto& request = prepared->requests.at(waiting.request);
    const auto sides = SideCount(request);
    if (sides > refinement_sides_left_) {
      continue;
    }
    refinement_sides_left_ -= sides;
    const auto& light = lights[waiting.selection.get()];
    internal::PrepareLocalShadowRequest(*view, light, waiting.selection,
      waiting.quality.resolution, waiting.quality.strength, request);
    quality_history_.at(view->view_id).lights.at(light.source_node)
      = { .resolution = waiting.quality.resolution };
    std::erase_if(prepared->waiting, [&](const auto& other) -> bool {
      return other.request == waiting.request;
    });
  }
}

auto CascadeShadowPass::ReconcileLocalFamily(
  const std::span<const PreparedViewShadowInput> views,
  const std::span<const FrameLocalLightSelection> lights) -> void
{
  RefineWaitingMaps(views, lights);
  family_requests_.clear();
  for (const auto& view : views) {
    if (const auto found = prepared_locals_.find(view.view_id);
      found != prepared_locals_.end()) {
      for (const auto& request : found->second.requests) {
        family_requests_.push_back(&request);
      }
    }
  }
  allocator_->PrepareLocalFamily(family_requests_);
}

auto CascadeShadowPass::PrepareLocalRequests(
  std::span<const PreparedViewShadowInput> views,
  const FrameLightSelection* selection) -> void
{
  const auto lights = selection
    ? std::span<const FrameLocalLightSelection>(selection->local_lights)
    : std::span<const FrameLocalLightSelection> {};
  const auto epoch = selection ? selection->selection_epoch : 0;
  for (const auto& view : views) {
    auto& prepared = prepared_locals_[view.view_id];
    const auto revision
      = view.prepared_scene ? view.prepared_scene->preparation_revision : 0;
    if (revision != 0 && epoch != 0 && prepared.frame == current_sequence_
      && prepared.preparation_revision == revision
      && prepared.selection_epoch == epoch
      && prepared.scene_generation == view.scene_generation) {
      continue;
    }
    auto& history = PrepareQualityHistory(view, lights);
    prepared.waiting.clear();
    size_t count = 0;
    for (const auto& [index, light] : std::views::enumerate(lights)) {
      if (!internal::HasLocalShadowInfluence(light, view.resolved_view.get())) {
        continue;
      }
      const auto light_index
        = LightSelectionIndex { static_cast<std::uint32_t>(index) };
      const auto ceiling
        = allocator_->ResolveLocalResolution(light.shadow_resolution_hint);
      const auto old = history.lights.find(light.source_node);
      const auto previous
        = old != history.lights.end() ? old->second : LocalQuality {};
      const auto quality = internal::EvaluateLocalShadowQuality(
        light, view.resolved_view.get(), ceiling, previous.resolution);
      if (count == prepared.requests.size()) {
        prepared.requests.emplace_back();
      }
      const auto position = count++;
      auto& request = prepared.requests.at(position);
      auto current = LocalQuality { .resolution = quality.resolution };
      if (quality.resolution == 0) {
        request.selection = light_index;
        request.content.resolution = 0;
        request.content.casters.clear();
        request.content.reusable = false;
        request.content.contract = internal::UsesCubeLocalShadow(light)
          ? internal::LocalShadowDepthContract::kCubeRasterReversedV1
          : internal::LocalShadowDepthContract::kProjectedLinearReversedV1;
      } else {
        internal::PrepareLocalShadowRequest(view, light, light_index,
          quality.resolution, quality.strength, request);
        // The map that the view reads now is right, only finer or coarser than
        // it should be. A lower limit counts at once, and a map that another
        // view already has costs nothing.
        const auto can_wait = previous.resolution != 0
          && previous.resolution != quality.resolution
          && previous.resolution <= ceiling;
        if (can_wait && !allocator_->FindLocalMap(request.content)) {
          internal::PrepareLocalShadowRequest(view, light, light_index,
            previous.resolution, quality.strength, request);
          if (allocator_->FindLocalMap(request.content)) {
            const auto since
              = previous.waiting_since.value_or(current_sequence_);
            current = {
              .resolution = previous.resolution,
              .waiting_since = since,
            };
            prepared.waiting.push_back({
              .selection = light_index,
              .request = position,
              .quality = quality,
              .steps = ResolutionSteps(previous.resolution, quality.resolution),
              .since = since,
            });
          } else {
            internal::PrepareLocalShadowRequest(view, light, light_index,
              quality.resolution, quality.strength, request);
          }
        }
      }
      if (light.source_node.IsValid()) {
        history.lights.insert_or_assign(light.source_node, current);
      }
    }
    prepared.requests.resize(count);
    prepared.frame = current_sequence_;
    prepared.preparation_revision = revision;
    prepared.selection_epoch = epoch;
    prepared.scene_generation = view.scene_generation;
  }
}

auto CascadeShadowPass::PrepareQualityHistory(
  const PreparedViewShadowInput& view,
  const std::span<const FrameLocalLightSelection> lights) -> ViewQuality&
{
  auto& history = quality_history_[view.view_id];
  if (history.scene_generation != view.scene_generation) {
    history = {};
    history.scene_generation = view.scene_generation;
  }
  history.last_used = current_sequence_;
  auto active = std::unordered_set<scene::NodeHandle> {};
  for (const auto& light : lights) {
    active.insert(light.source_node);
  }
  std::erase_if(history.lights,
    [&](const auto& entry) -> auto { return !active.contains(entry.first); });
  return history;
}

auto CascadeShadowPass::RetainLocalSources(const PreparedViewShadowInput& view,
  const std::span<const FrameLocalLightSelection> lights) -> void
{
  allocator_->RetainLocalSources(view.view_id, view.scene_generation, lights);
}

auto CascadeShadowPass::RetainDirectionalSources(
  const std::span<const FrameDirectionalLightSelection> lights) -> void
{
  auto selected = std::vector<LightSelectionIndex> {};
  for (const auto& [index, light] : std::views::enumerate(lights)) {
    if (internal::HasDirectionalShadowInfluence(light)
      && light.cascade_count != 0U) {
      selected.emplace_back(static_cast<std::uint32_t>(index));
    }
  }
  allocator_->RetainDirectionalSurfaces(selected);
}

auto CascadeShadowPass::PrepareDirectionalView(
  const PreparedViewShadowInput& view_input,
  const FrameDirectionalLightSelection& directional_light,
  const LightSelectionIndex selection_index) -> ViewShadowPassState
{
  auto state = ViewShadowPassState {};
  const auto allocation = allocator_->AcquireDirectionalSurface(
    view_input.view_id, selection_index, directional_light.cascade_count,
    directional_light.shadow_resolution_hint);
  state.frame_data = cascade_setup_->BuildDirectionalFrameData(
    view_input, directional_light, allocation);
  state.shadow_surface = allocation.surface;
  return state;
}

auto CascadeShadowPass::RecordDirectionalView(
  const PreparedViewShadowInput& view_input,
  const FrameDirectionalLightSelection& directional_light,
  ViewShadowPassState& state,
  const std::optional<ShadowDepthPass::FittedCascadeSource>& fitted,
  const observer_ptr<graphics::CommandRecorder> view_recorder) -> void
{
  if (state.shadow_surface == nullptr) {
    return;
  }
  const auto render_state = depth_pass_->Record(view_input,
    state.shadow_surface, state.frame_data, directional_light.direction,
    directional_light.source_node, fitted, view_recorder);
  state.shadow_caster_draw_count = render_state.shadow_caster_draw_count;
  if (!render_state.recording_succeeded) {
    throw std::runtime_error("Directional shadow submission failed");
  }
  state.rendered_cascade_count = render_state.rendered_cascade_count;
  state.submitted_draw_count = render_state.submitted_draw_count;
}

auto CascadeShadowPass::RenderLocalView(
  const PreparedViewShadowInput& view_input) -> ViewLocalShadowState
{
  struct Acquired {
    observer_ptr<const internal::LocalShadowRequest> request;
    internal::ConventionalShadowTargetAllocator::LocalAcquisition map;
  };
  auto state = ViewLocalShadowState {};
  auto acquired = std::vector<Acquired> {};
  auto outdated = std::vector<std::shared_ptr<internal::ShadowMapVersion>> {};
  for (const auto& request : prepared_locals_.at(view_input.view_id).requests) {
    if (request.content.resolution == 0) {
      state.quality_omissions.push_back(request.selection);
      continue;
    }
    acquired.push_back({
      .request = observer_ptr { &request },
      .map = allocator_->AcquireLocalMap(view_input.view_id, request),
    });
    const auto& map = acquired.back().map;
    if (!map.reused) {
      outdated.push_back(map.owner->version);
      ++(request.IsCube() ? state.rendered_cube_count
                          : state.rendered_projected_count);
    }
  }
  const auto drawn = sides_pass_->Record(view_input, outdated);
  if (!drawn) {
    throw std::runtime_error("The shadow maps of lamps were not submitted");
  }
  state.shadow_caster_draw_count = drawn->caster_count;
  state.submitted_draw_count = drawn->caster_count * drawn->side_count;

  const auto add_surface
    = [](std::vector<std::shared_ptr<graphics::Texture>>& surfaces,
        const std::shared_ptr<graphics::Texture>& surface) -> void {
    if (!std::ranges::contains(surfaces, surface)) {
      surfaces.push_back(surface);
    }
  };
  for (auto& [request, map] : acquired) {
    map.Commit();
    state.local_maps.push_back(map.owner);
    const auto& slot = *map.owner->version->slot;
    if (request->IsCube()) {
      auto record = std::get<CubeLocalShadowRecord>(request->projection);
      record.surface_srv = slot.backing->srv;
      record.first_array_layer
        = ShadowArrayLayer { slot.offset * kCubeLocalShadowFaceCount };
      record.selection_index = request->selection;
      record.shadow_strength = request->strength;
      record.pcf_sample_count
        = PointPcfSampleCount(renderer_.GetShadowQualityTier());
      state.cube_records.push_back(record);
      add_surface(state.cube_surfaces, slot.backing->texture);
    } else {
      auto record = std::get<ProjectedLocalShadowRecord>(request->projection);
      record.surface_srv = slot.backing->srv;
      record.array_layer = ShadowArrayLayer { slot.offset };
      record.selection_index = request->selection;
      record.shadow_strength = request->strength;
      state.projected_records.push_back(record);
      add_surface(state.projected_surfaces, slot.backing->texture);
    }
  }
  return state;
}
} // namespace oxygen::vortex::shadows
