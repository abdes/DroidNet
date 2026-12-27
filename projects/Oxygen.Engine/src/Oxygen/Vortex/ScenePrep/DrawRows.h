
#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Nexus/IndexPool.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/Upload/PersistentStructuredBuffer.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::vortex::sceneprep {

using DrawHandle = nexus::IndexPool<DrawIndex>::Handle;

//! What a draw draws.
struct DrawPart {
  ShapeIndex shape { kInvalidShapeIndex };
  data::LodIndex lod;
  data::SubmeshIndex submesh;
  data::MeshViewIndex view;

  auto operator==(const DrawPart&) const -> bool = default;
};

//! The little of a `DrawRow` that somebody reads on the CPU.
struct DrawOnCpu {
  DrawPart part;
  PassMask passes;
  std::uint32_t vertex_count { 0U }; //!< With indices, how many of them.
};

//! The rows of the draws of one scene, for all views.
/*!
 A row is on the CPU only until the GPU has it.
*/
class DrawRows {
public:
  using Buffer = upload::PersistentStructuredBuffer<DrawRow, DrawIndex>;

  OXGN_VRTX_API explicit DrawRows(observer_ptr<Graphics> gfx);
  OXGN_VRTX_API ~DrawRows();

  OXYGEN_MAKE_NON_COPYABLE(DrawRows)
  OXYGEN_MAKE_NON_MOVABLE(DrawRows)

  //! Once in each frame, when the GPU is done with the last one of this slot.
  OXGN_VRTX_API auto OnFrameStart(frame::Slot slot) -> void;

  //! Gives a draw a row, which it keeps until `Release`.
  OXGN_VRTX_NDAPI auto Add(const DrawPart& part, const DrawRow& row)
    -> DrawHandle;
  //! The draw looks different from now on.
  OXGN_VRTX_API auto Write(DrawIndex draw, const DrawRow& row) -> void;
  //! Another draw can have the index when no frame uses it any more.
  OXGN_VRTX_API auto Release(DrawHandle draw) -> void;

  [[nodiscard]] auto At(const DrawIndex draw) const -> const DrawOnCpu&
  {
    return on_cpu_.at(draw.get());
  }

  [[nodiscard]] auto OnGpu() const noexcept -> const Buffer& { return on_gpu_; }

  //! Adds a batch with the rows that the GPU does not have yet, if any.
  /*!
   \return False when there is no memory for them.
  */
  OXGN_VRTX_NDAPI auto AddBatches(
    RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool;
  //! The GPU has all rows now.
  OXGN_VRTX_API auto OnSent() -> void;

  [[nodiscard]] auto UnsentCount() const noexcept -> std::size_t
  {
    return unsent_.size();
  }
  //! Draws that got a row, and those that gave it back, from the start.
  OXGN_VRTX_NDAPI auto AddedCount() const noexcept -> std::uint64_t;
  OXGN_VRTX_NDAPI auto ReleasedCount() const noexcept -> std::uint64_t;
  //! Rows that there are, whether in use or not.
  [[nodiscard]] auto RowCount() const noexcept -> std::size_t
  {
    return on_cpu_.size();
  }

private:
  nexus::IndexPool<DrawIndex> indices_;
  std::vector<DrawOnCpu> on_cpu_; //!< At the `DrawIndex`.
  std::unordered_map<DrawIndex, DrawRow> unsent_;
  Buffer on_gpu_;
};

} // namespace oxygen::vortex::sceneprep
