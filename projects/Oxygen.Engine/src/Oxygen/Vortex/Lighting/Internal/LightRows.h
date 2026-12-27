//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Nexus/IndexPool.h>
#include <Oxygen/Vortex/Lighting/Types/ForwardLocalLightRecord.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/Upload/PersistentStructuredBuffer.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::vortex::lighting::internal {

using LightHandle = nexus::IndexPool<LocalLightIndex>::Handle;

//! The point and spot lights of one scene, for all views.
/*!
 Shaders read the records. The CPU has the lights as they were authored, for the
 shadows. `LightResolveStage` is the only writer.
*/
class LightRows {
public:
  using Buffer = upload::PersistentStructuredBuffer<ForwardLocalLightRecord,
    LocalLightIndex>;

  OXGN_VRTX_API explicit LightRows(observer_ptr<Graphics> gfx);
  OXGN_VRTX_API ~LightRows();

  OXYGEN_MAKE_NON_COPYABLE(LightRows)
  OXYGEN_MAKE_NON_MOVABLE(LightRows)

  //! Once in each frame, when the GPU is done with the last one of this slot.
  OXGN_VRTX_API auto OnFrameStart(frame::Slot slot) -> void;

  //! Gives a light a row, which it keeps until `Release`.
  OXGN_VRTX_NDAPI auto Add() -> LightHandle;
  //! \param record None for a light that nobody can compute with. The GPU then
  //! keeps the one from before, which nobody may read.
  OXGN_VRTX_API auto Write(LocalLightIndex index, const LocalLight& light,
    const std::optional<ForwardLocalLightRecord>& record) -> void;
  //! Another light can have the index when no frame uses it any more.
  OXGN_VRTX_API auto Release(LightHandle light) -> void;

  //! At the `LocalLightIndex`. Some are of no light.
  [[nodiscard]] auto OnCpu() const noexcept -> std::span<const LocalLight>
  {
    return on_cpu_;
  }
  [[nodiscard]] auto OnGpu() const noexcept -> const Buffer& { return on_gpu_; }

  //! Adds a batch with the records that the GPU does not have yet, if any.
  /*!
   \return False when there is no memory for them.
  */
  OXGN_VRTX_NDAPI auto AddBatches(
    RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool;
  //! The GPU has all records now.
  OXGN_VRTX_API auto OnSent() -> void;

  [[nodiscard]] auto UnsentCount() const noexcept -> std::size_t
  {
    return unsent_.size();
  }
  //! Lights that got a row, and those that gave it back, from the start.
  OXGN_VRTX_NDAPI auto AddedCount() const noexcept -> std::uint64_t;
  OXGN_VRTX_NDAPI auto ReleasedCount() const noexcept -> std::uint64_t;

private:
  nexus::IndexPool<LocalLightIndex> indices_;
  std::vector<LocalLight> on_cpu_;
  std::unordered_map<LocalLightIndex, ForwardLocalLightRecord> unsent_;
  Buffer on_gpu_;
};

} // namespace oxygen::vortex::lighting::internal
