//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <optional>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Vortex/Lighting/Internal/LightEvaluationRecords.h>
#include <Oxygen/Vortex/Lighting/Types/DeferredLightingState.h>
#include <Oxygen/Vortex/Lighting/Types/DeferredShadowInputs.h>
#include <Oxygen/Vortex/Upload/TransientStructuredBuffer.h>

namespace oxygen::graphics {
class CommandRecorder;
}

namespace oxygen::vortex {

struct RenderContext;
class SceneTextures;
class Renderer;

namespace lighting {

  //! Lights all opaque surfaces of a view in one dispatch.
  class DeferredLightPass {
  public:
    explicit DeferredLightPass(Renderer& renderer);
    ~DeferredLightPass();

    OXYGEN_MAKE_NON_COPYABLE(DeferredLightPass)
    OXYGEN_MAKE_NON_MOVABLE(DeferredLightPass)
    auto OnFrameStart(frame::SequenceNumber sequence, frame::Slot slot) -> void;

    //! Adds the direct light of `lights` to the scene color.
    /*!
     Each opaque pixel gets the light of all directional lights and of all
     lights of its cell, once. Pixels without a surface are not touched.

     \return What was done, which is nothing when no light is there or the view
     mode leaves all of them out; empty when the pass could not be recorded.
     \throws std::logic_error if the recorder does not hold a shadow map that
     the pass reads.
    */
    [[nodiscard]] auto Record(RenderContext& ctx,
      graphics::CommandRecorder& recorder, const SceneTextures& scene_textures,
      const internal::LightEvaluationRecords& lights,
      const DeferredShadowInputs& shadows)
      -> std::optional<DeferredLightingState>;

  private:
    Renderer& renderer_;
    std::optional<upload::TransientStructuredBuffer> constants_;
  };

} // namespace lighting

} // namespace oxygen::vortex
