//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Vortex/Lighting/Internal/PreparedLights.h>
#include <Oxygen/Vortex/Types/ChangedRows.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::scene {
class Scene;
class SceneNodeImpl;
} // namespace oxygen::scene

//! The stages that prepare the point and spot lights of a scene, in this order.
/*!
 A stage reads what it gets as a constant, writes what it gets to write or
 returns it, and keeps nothing for itself.
*/
namespace oxygen::vortex::lighting::internal {

class ActiveLights;
class LightRows;

//! A light that is not as it was when it was prepared, or that never was.
struct OutdatedLight {
  scene::NodeHandle handle;
  observer_ptr<const scene::SceneNodeImpl> node;
  LocalLightKind kind { LocalLightKind::kPoint };
  scene::LightRevision revision;
};

struct OutdatedLights {
  std::vector<OutdatedLight> different;
  std::vector<PreparedLight> gone;
  //! Whether there are lights that wait for the next update of their scene.
  bool some_wait { false };
};

//! Finds the lights whose rows have to be made.
/*!
 It compares the revisions of all lights with those from which they were
 prepared. A light that was added or moved after the update of the scene has no
 place in the world yet, and waits for the next one.
*/
OXGN_VRTX_NDAPI auto LightPreFilter(
  const scene::Scene& scene, const PreparedLights& prepared) -> OutdatedLights;

//! Makes the rows of these lights, and puts those that shine into the list.
/*!
 \param changed Gets the lights that are new, different or gone.
*/
OXGN_VRTX_API auto LightResolveStage(const scene::Scene& scene,
  const OutdatedLights& outdated, PreparedLights& prepared, LightRows& rows,
  ActiveLights& active, ChangedRows<LightIndex>& changed) -> void;

} // namespace oxygen::vortex::lighting::internal
