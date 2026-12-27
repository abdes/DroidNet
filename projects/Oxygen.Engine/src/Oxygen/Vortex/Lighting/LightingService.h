//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <expected>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Vortex/Lighting/Types/DeferredLightingState.h>
#include <Oxygen/Vortex/Lighting/Types/DeferredShadowInputs.h>
#include <Oxygen/Vortex/Lighting/Types/FrameLightingInputs.h>
#include <Oxygen/Vortex/Lighting/Types/LightGridResources.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/Lighting/Types/LocalLightTables.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowFrameData.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightingFrameBindings.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::graphics {
class CommandRecorder;
class AllocationBudget;
}

namespace oxygen::scene {
class Scene;
}

namespace oxygen::vortex {

struct RenderContext;
class Renderer;
class SceneTextures;

namespace lighting {
  class DeferredLightPass;
  namespace internal {
    class ForwardLightPublisher;
    class LightGridBuilder;
    class SceneLocalLights;
    struct BuiltLightGridFrame;
  } // namespace internal
} // namespace lighting

class LightingService {
public:
  struct GridBuildState {
    frame::SequenceNumber frame_sequence { 0U };
    frame::Slot frame_slot { frame::kInvalidSlot };
    std::uint32_t build_count { 0U };
    std::uint32_t published_view_count { 0U };
    std::uint32_t directional_light_count { 0U };
    std::uint32_t local_light_count { 0U };
    std::uint64_t selection_epoch { 0U };
  };

  OXGN_VRTX_API explicit LightingService(Renderer& renderer);
  OXGN_VRTX_API ~LightingService();

  LightingService(const LightingService&) = delete;
  auto operator=(const LightingService&) -> LightingService& = delete;
  LightingService(LightingService&&) = delete;
  auto operator=(LightingService&&) -> LightingService& = delete;

  OXGN_VRTX_API auto OnFrameStart(
    frame::SequenceNumber sequence, frame::Slot slot) -> void;
  //! Pin immutable lighting products and their producer dependencies.
  OXGN_VRTX_NDAPI auto AttachResources(
    ViewId view_id, graphics::CommandRecorder& recorder) const -> bool;
  //! Brings the point and spot lights of a scene up to date.
  /*!
   Nothing is sent yet: `BuildLightGrid` does that.

   \param scene It was updated.
   \return The lights. They are there until this scene is prepared again.
  */
  OXGN_VRTX_NDAPI auto PrepareLocalLights(const scene::Scene& scene)
    -> LocalLights;
  //! \pre `PrepareLocalLights` ran for the scene of the inputs, if there is
  //! one.
  [[nodiscard]] OXGN_VRTX_API auto BuildLightGrid(
    const FrameLightingInputs& inputs)
    -> std::expected<void, LightingPreparationFailure>;
  [[nodiscard]] OXGN_VRTX_API auto PublishShadowReferences(
    ViewId view_id, const ShadowFrameData& shadows)
    -> std::expected<void, LightingPreparationFailure>;
  OXGN_VRTX_API auto RenderDeferredLighting(RenderContext& ctx,
    graphics::CommandRecorder& recorder, const SceneTextures& scene_textures,
    const FrameLightSelection& frame_light_set,
    const DeferredShadowInputs& shadows) -> bool;

  [[nodiscard]] OXGN_VRTX_API auto InspectForwardLightBindings(
    ViewId view_id) const -> observer_ptr<const LightingFrameBindings>;
  [[nodiscard]] OXGN_VRTX_API auto ResolveLightingFrameSlot(
    ViewId view_id) const -> ShaderVisibleIndex;
  [[nodiscard]] OXGN_VRTX_API auto InspectCompletedGrid(ViewId view_id) const
    -> std::optional<CompletedLightGridBuild>;
  [[nodiscard]] OXGN_VRTX_API auto InspectGridResources(ViewId view_id) const
    -> LightGridResources;
  [[nodiscard]] OXGN_VRTX_NDAPI auto GetLastGridBuildState() const noexcept
    -> const GridBuildState&
  {
    return last_grid_build_state_;
  }
  [[nodiscard]] OXGN_VRTX_NDAPI auto
  GetLastDeferredLightingState() const noexcept -> const DeferredLightingState&
  {
    return last_deferred_lighting_state_;
  }
  //! The point and spot lights of all scenes that are drawn.
  OXGN_VRTX_NDAPI auto GetLocalLightStats() const -> resources::ResidencyStats;

private:
  //! Sends what changed of the lights of a scene.
  auto SendLocalLights(std::uint64_t scene_generation)
    -> std::expected<LocalLightTables, LightingPreparationFailure>;

  Renderer& renderer_;
  std::shared_ptr<graphics::AllocationBudget> allocation_budget_;
  frame::SequenceNumber current_sequence_ { 0U };
  frame::Slot current_slot_ { frame::kInvalidSlot };
  GridBuildState last_grid_build_state_ {};
  DeferredLightingState last_deferred_lighting_state_ {};
  //! One for each scene that is drawn, at its lifetime.
  std::unordered_map<std::uint64_t,
    std::unique_ptr<lighting::internal::SceneLocalLights>>
    scene_local_lights_;
  std::unique_ptr<lighting::internal::LightGridBuilder> light_grid_builder_;
  std::unique_ptr<lighting::internal::BuiltLightGridFrame> prepared_lighting_;
  std::unique_ptr<lighting::internal::ForwardLightPublisher> publisher_;
  std::unique_ptr<lighting::DeferredLightPass> deferred_pass_;
};

} // namespace oxygen::vortex
