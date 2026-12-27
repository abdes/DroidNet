//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Vortex/Shadows/Internal/CascadeShadowSetup.h>
#include <Oxygen/Vortex/Shadows/Internal/ConventionalShadowTargetAllocator.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowEligibility.h>
#include <Oxygen/Vortex/Shadows/Passes/CascadeShadowPass.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowDepthPass.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>

namespace oxygen::vortex::shadows {

CascadeShadowPass::CascadeShadowPass(Renderer& renderer,
  const observer_ptr<internal::ConventionalShadowTargetAllocator> allocator)
  : cascade_setup_(std::make_unique<internal::CascadeShadowSetup>())
  , allocator_(allocator)
  , depth_pass_(std::make_unique<ShadowDepthPass>(renderer))
{
}

CascadeShadowPass::~CascadeShadowPass() = default;

auto CascadeShadowPass::OnFrameStart(
  const frame::SequenceNumber sequence, const frame::Slot slot) -> void
{
  depth_pass_->OnFrameStart(sequence, slot);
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

} // namespace oxygen::vortex::shadows
