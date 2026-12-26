//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Base/Logging.h>
// #include <Oxygen/Vortex/Resources/DrawMetadataEmitter.h>
#include <numeric>

#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Vortex/ScenePrep/RenderItemData.h>
#include <Oxygen/Vortex/ScenePrep/ScenePrepState.h>

namespace oxygen::vortex::sceneprep {

//! Send the meshes that the draws asked for.
inline auto GeometryUploadFinalizer(const ScenePrepState& state) -> void
{
  if (state.GetGeometryResidency()) {
    state.GetGeometryResidency()->EnsureFrameResources();
  }
}

//! Ensure transform manager resources are ready for this frame.
/*!
 Calls EnsureFrameResources() on the transform manager stored in ScenePrepState.
 This corresponds to the call made in Renderer::PreExecute.

 @param state ScenePrep working state containing transform_mgr
 */
inline auto TransformUploadFinalizer(const ScenePrepState& state) -> void
{
  if (state.GetTransformUploader()) {
    state.GetTransformUploader()->EnsureFrameResources();
  }
}

//! Ensure the materials are sent for this frame.
/*!
 Calls EnsureFrameResources() on the material residency that ScenePrepState has.
 This corresponds to the call made in Renderer::PreExecute.

 @param state ScenePrep working state that has the material residency
 */
inline auto MaterialUploadFinalizer(const ScenePrepState& state) -> void
{
  if (state.GetMaterialResidency()) {
    state.GetMaterialResidency()->EnsureFrameResources();
  }
}

//! Process draw metadata for a render item through the DrawMetadataEmitter.
/*!
 Calls EmitDrawMetadata() on the draw metadata emitter stored in ScenePrepState.
 This corresponds to the per-item processing pattern in the new finalization
 pipeline.

 @param state ScenePrep working state containing draw_metadata_emitter
 @param item RenderItemData to process
 */
inline auto DrawMetadataEmitFinalizer(
  const ScenePrepState& state, const RenderItemData& item) -> void
{
  if (state.GetDrawMetadataEmitter()) {
    state.GetDrawMetadataEmitter()->EmitDrawMetadata(item);
  }
}

//! Sort and partition draw metadata for efficient rendering.
/*!
 Calls SortAndPartition() on the draw metadata emitter stored in ScenePrepState.
 This corresponds to the BuildSortingAndPartitions call in Renderer.

 @param state ScenePrep working state containing draw_metadata_emitter
 */
inline auto DrawMetadataSortAndPartitionFinalizer(const ScenePrepState& state)
  -> void
{
  if (state.GetDrawMetadataEmitter()) {
    state.GetDrawMetadataEmitter()->SortAndPartition();
  }
}

//! Upload draw metadata to GPU for bindless access.
/*!
 Calls EnsureFrameResources() on the draw metadata emitter stored in
 ScenePrepState. This ensures GPU resources are created and data is uploaded for
 bindless access. The EnsureFrameResources() method internally calls
 UploadDrawMetadata() when needed.

 @param state ScenePrep working state containing draw_metadata_emitter
 */
inline auto DrawMetadataUploadFinalizer(const ScenePrepState& state) -> void
{
  if (state.GetDrawMetadataEmitter()) {
    state.GetDrawMetadataEmitter()->EnsureFrameResources();
  }
}

} // namespace oxygen::vortex::sceneprep
