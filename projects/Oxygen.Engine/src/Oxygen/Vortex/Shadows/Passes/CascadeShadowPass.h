//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowDepthPass.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowFrameData.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex {

class Renderer;

namespace shadows {

  namespace internal {
    class CascadeShadowSetup;
    class ConventionalShadowTargetAllocator;
  } // namespace internal

  //! Draws the shadow maps of directional lights, which are of one view.
  class CascadeShadowPass {
  public:
    struct ViewShadowPassState {
      ShadowFrameData frame_data {};
      std::shared_ptr<graphics::Texture> shadow_surface;
      std::uint32_t shadow_caster_draw_count { 0U };
      std::uint32_t rendered_cascade_count { 0U };
      std::uint32_t submitted_draw_count { 0U };
    };

    //! \param allocator Has the textures of the maps.
    OXGN_VRTX_API CascadeShadowPass(Renderer& renderer,
      observer_ptr<internal::ConventionalShadowTargetAllocator> allocator);
    OXGN_VRTX_API ~CascadeShadowPass();

    CascadeShadowPass(const CascadeShadowPass&) = delete;
    auto operator=(const CascadeShadowPass&) -> CascadeShadowPass& = delete;
    CascadeShadowPass(CascadeShadowPass&&) = delete;
    auto operator=(CascadeShadowPass&&) -> CascadeShadowPass& = delete;

    OXGN_VRTX_API auto OnFrameStart(
      frame::SequenceNumber sequence, frame::Slot slot) -> void;
    OXGN_VRTX_API auto RetainDirectionalSources(
      std::span<const FrameDirectionalLightSelection> lights) -> void;
    //! Acquires a light's directional surface and builds its loose cascades.
    [[nodiscard]] OXGN_VRTX_API auto PrepareDirectionalView(
      const PreparedViewShadowInput& view_input,
      const FrameDirectionalLightSelection& directional_light,
      LightSelectionIndex selection_index) -> ViewShadowPassState;
    //! Records the depths of a prepared light, from its GPU-fitted cascades
    //! when `fitted` is set, on `view_recorder` when set.
    OXGN_VRTX_API auto RecordDirectionalView(
      const PreparedViewShadowInput& view_input,
      const FrameDirectionalLightSelection& directional_light,
      ViewShadowPassState& state,
      const std::optional<ShadowDepthPass::FittedCascadeSource>& fitted,
      observer_ptr<graphics::CommandRecorder> view_recorder) -> void;

  private:
    std::unique_ptr<internal::CascadeShadowSetup> cascade_setup_;
    observer_ptr<internal::ConventionalShadowTargetAllocator> allocator_;
    std::unique_ptr<ShadowDepthPass> depth_pass_;
  };

} // namespace shadows
} // namespace oxygen::vortex
