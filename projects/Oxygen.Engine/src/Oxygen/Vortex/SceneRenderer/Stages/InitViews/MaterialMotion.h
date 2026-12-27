//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <span>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/SceneSync/RuntimeMotionProducerModule.h>
#include <Oxygen/Vortex/ScenePrep/SceneStages.h>
#include <Oxygen/Vortex/Types/VelocityPublications.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex {

namespace internal {
  class DeformationHistoryCache;
} // namespace internal

//! A part of a shape whose material moves its vertices, or only says that they
//! move.
struct MovingPart {
  scenesync::RuntimeMaterialMotionKey key;
  //! Where the publications of the part are.
  VelocityDrawMetadata publications;
  //! Whether its motion differs from the one of its vertices.
  bool has_motion_vector_offset { false };
};

//! What materials do to vertices in one frame, for all views of a scene.
/*!
 All is empty when no material of the scene does anything, as in most scenes.
*/
struct MaterialMotion {
  std::vector<MovingPart> parts;
  std::vector<MaterialWpoPublication> current_offsets;
  std::vector<MaterialWpoPublication> previous_offsets;
  std::vector<MotionVectorStatusPublication> current_motion_vectors;
  std::vector<MotionVectorStatusPublication> previous_motion_vectors;
};

//! \param snapshot May be null.
//! \param history Tells what each part did in the last frame.
OXGN_VRTX_NDAPI auto CollectMaterialMotion(
  observer_ptr<const scenesync::PublishedRuntimeMotionSnapshot> snapshot,
  internal::DeformationHistoryCache& history) -> MaterialMotion;

//! The shapes whose vertices these materials move, each once.
OXGN_VRTX_NDAPI auto FindDeformedShapes(const MaterialMotion& motion)
  -> std::vector<sceneprep::DeformedShape>;

} // namespace oxygen::vortex
