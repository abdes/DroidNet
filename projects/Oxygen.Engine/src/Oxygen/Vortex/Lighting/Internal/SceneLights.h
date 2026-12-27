//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Vortex/Lighting/Internal/ActiveLights.h>
#include <Oxygen/Vortex/Lighting/Internal/LightRows.h>
#include <Oxygen/Vortex/Lighting/Internal/PreparedLights.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/Lighting/Types/LocalLightTables.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/Types/ChangedRows.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::vortex::lighting::internal {

//! All that is kept of the point and spot lights of one scene from frame to
//! frame, for all of its views.
/*!
 It has the data, and runs the stages over it. The stages decide, and are in
 `LightStages.h`.

 ### In each frame in which the scene is drawn

 1. `Prepare`, before anybody asks for its lights. It finds what changed, and
    nothing when nothing did.
 2. `SendChanges`, before a view is lit.

 The scene does not say when it ends. It is not kept alive by this either.
*/
class SceneLights {
public:
  OXGN_VRTX_API SceneLights(
    observer_ptr<Graphics> gfx, std::weak_ptr<const scene::Scene> scene);
  OXGN_VRTX_API ~SceneLights();

  OXYGEN_MAKE_NON_COPYABLE(SceneLights)
  OXYGEN_MAKE_NON_MOVABLE(SceneLights)

  //! Once in each frame, when the GPU is done with the last one of this slot.
  OXGN_VRTX_API auto OnFrameStart(frame::Slot slot) -> void;

  //! Null when it has ended.
  [[nodiscard]] auto GetScene() const -> std::shared_ptr<const scene::Scene>
  {
    return scene_.lock();
  }

  /*!
   \pre The scene is there, and was updated.
  */
  OXGN_VRTX_API auto Prepare(frame::SequenceNumber frame) -> void;

  //! The lights as they are now, to read on the CPU.
  [[nodiscard]] auto Lights() const noexcept -> LocalLights
  {
    return {
      .rows = rows_.OnCpu(),
      .active = active_.All(),
      .revision = prepared_.Revision(),
    };
  }
  [[nodiscard]] auto Rows() const noexcept -> const LightRows& { return rows_; }
  [[nodiscard]] auto Active() const noexcept -> const ActiveLights&
  {
    return active_;
  }
  //! The lights that are new, different or gone in this frame.
  [[nodiscard]] auto ChangedLights() const noexcept
    -> const ChangedRows<LightIndex>&
  {
    return changed_;
  }
  //! Names a light that shines and that nobody can compute with, if any.
  OXGN_VRTX_NDAPI auto FindFailure() const
    -> std::optional<LightingPreparationFailure>;

  //! Sends the rows and the entries of the list that changed since the last
  //! time, and nothing else.
  /*!
   \return False when they could not be sent. No view must be lit then, and the
   next call sends the same ones again.
  */
  OXGN_VRTX_NDAPI auto SendChanges(RowWritePass& row_write_pass) -> bool;

  //! As the GPU has them after `SendChanges`.
  OXGN_VRTX_NDAPI auto Tables() const -> LocalLightTables;

  OXGN_VRTX_NDAPI auto GetStats() const -> resources::ResidencyStats;

private:
  //! The numbers that the scene has for all lights of a kind together.
  struct SceneRevisions {
    scene::LightRevision points;
    scene::LightRevision spots;

    auto operator==(const SceneRevisions&) const -> bool = default;
  };

  std::weak_ptr<const scene::Scene> scene_;

  PreparedLights prepared_;
  LightRows rows_;
  ActiveLights active_;
  ChangedRows<LightIndex> changed_;

  //! None when the lights have to be compared, whatever the scene says.
  std::optional<SceneRevisions> seen_;
  std::optional<frame::SequenceNumber> frame_;
  //! Whether what changed could not be sent. Then `changed_` goes on.
  bool was_lost_ { false };
  std::uint64_t sent_bytes_ { 0U };
};

} // namespace oxygen::vortex::lighting::internal
