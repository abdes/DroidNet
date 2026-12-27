//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/NamedType.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Upload/PersistentStructuredBuffer.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::vortex::sceneprep {

class ShownLods;

//! The LODs of four shapes that follow each other. The GPU writes no less.
using LodWord = std::array<std::uint8_t, 4U>;
using LodWordIndex
  = NamedType<std::uint32_t, struct LodWordIndexTag, Comparable>;

//! The LODs that a view shows, for the shader that leaves out all others.
class ShownLodsOnGpu {
public:
  using Buffer = upload::PersistentStructuredBuffer<LodWord, LodWordIndex>;

  OXGN_VRTX_API explicit ShownLodsOnGpu(observer_ptr<Graphics> gfx);
  OXGN_VRTX_API ~ShownLodsOnGpu();

  OXYGEN_MAKE_NON_COPYABLE(ShownLodsOnGpu)
  OXYGEN_MAKE_NON_MOVABLE(ShownLodsOnGpu)

  //! Has one byte for each shape.
  [[nodiscard]] auto OnGpu() const noexcept -> const Buffer& { return on_gpu_; }

  //! Adds a batch with the words that differ from those on the GPU, if any.
  /*!
   \return False when there is no memory for them.
  */
  OXGN_VRTX_NDAPI auto AddBatches(const ShownLods& lods,
    RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool;
  //! The GPU has what the last `AddBatches` gave it.
  OXGN_VRTX_API auto OnSent() -> void;

private:
  std::vector<LodWord> sent_;
  std::vector<LodWord> now_; //!< Of the last `AddBatches`.
  Buffer on_gpu_;
};

} // namespace oxygen::vortex::sceneprep
