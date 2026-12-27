//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowReceiverView.h>
#include <Oxygen/Vortex/Types/ChangedShapes.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LocalLight.h>

namespace oxygen::graphics {
class CommandRecorder;
} // namespace oxygen::graphics

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::vortex {

struct CompositionView;
struct LightingFrameBindings;

struct PreparedViewShadowInput {
  ViewId view_id { kInvalidViewId };
  observer_ptr<const LightingFrameBindings> lighting_bindings { nullptr };
  observer_ptr<const PreparedSceneFrame> prepared_scene;
  observer_ptr<const ResolvedView> resolved_view;
  //! The view's published DrawFrameBindings. Shadow and contact-shadow depth
  //! read draws, transforms, materials and world-position offsets through it,
  //! never through the camera view constants.
  ShaderVisibleIndex draw_frame_slot { kInvalidShaderVisibleIndex };
  observer_ptr<const CompositionView> composition_view;
};

//! What a view asks of the shadows of its scene.
struct SceneLocalShadowView {
  ViewId view_id { kInvalidViewId };
  observer_ptr<const ResolvedView> camera;
  std::span<const std::uint8_t> lods; //!< That it shows, at the `ShapeIndex`.
};

//! What the shadows of a scene depend on, for all views that are drawn next.
/*!
 It points to data of the renderer, and is only read while it is handed over.
*/
struct SceneLocalShadowInputs {
  observer_ptr<const scene::Scene> scene;
  LocalLights lights;
  std::span<const sceneprep::ShapeOnCpu> shapes; //!< At the `ShapeIndex`.
  //! None when the renderer draws no shapes.
  observer_ptr<const ChangedShapes> changed_shapes;
  std::span<const SceneLocalShadowView> views;
};

struct FrameShadowInputs {
  const FrameLightSelection* frame_light_set { nullptr };
  LocalLights local_lights {};
  std::span<const PreparedViewShadowInput> active_views;
  //! The rendered view's command list. Its directional cascades then record
  //! on it, after its depth prepass, instead of on their own list.
  observer_ptr<graphics::CommandRecorder> view_recorder { nullptr };
  //! The rendered view's receivers. With `view_recorder`, its directional
  //! cascades fit to them on the GPU; without, they keep the CPU's loose
  //! cascades.
  std::optional<shadows::ShadowReceiverView> receivers;

  [[nodiscard]] auto HasFrameLightSelection() const noexcept -> bool
  {
    return frame_light_set != nullptr;
  }
};

} // namespace oxygen::vortex
