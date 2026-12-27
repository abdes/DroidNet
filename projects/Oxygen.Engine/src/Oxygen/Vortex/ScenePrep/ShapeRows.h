//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include <glm/vec4.hpp>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Nexus/IndexPool.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Vortex/Types/ChangedShapes.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/Upload/PersistentStructuredBuffer.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::vortex::sceneprep {

using ShapeHandle = nexus::IndexPool<ShapeIndex>::Handle;

//! The little of a `ShapeRow` that somebody reads on the CPU.
struct ShapeOnCpu {
  scene::NodeHandle node;
  glm::vec4 sphere { 0.0F }; //!< Around it in the world.
  //! How far its vertices are outside of the sphere at most, in the world.
  float swing { 0.0F };
  bool casts_shadow { false }; //!< Never while it is hidden.
  //! Whether it ever went to another place, or something moved its vertices. It
  //! stays so, also when it rests.
  bool has_moved { false };
  //! The frame in which its place was last written.
  frame::SequenceNumber moved { frame::kInvalidSequenceNumber };
  //! The frame in which it was last written without a motion.
  frame::SequenceNumber started { frame::kInvalidSequenceNumber };
  //! Whether its last place is another one than its place.
  bool in_motion { false };
};

//! What casts the shadow of a shape. None when it casts none.
[[nodiscard]] inline auto CasterOf(const ShapeOnCpu& shape)
  -> std::optional<ShadowCaster>
{
  if (!shape.casts_shadow) {
    return std::nullopt;
  }
  return ShadowCaster {
    .sphere = shape.sphere + glm::vec4 { 0.0F, 0.0F, 0.0F, shape.swing },
    .has_moved = shape.has_moved,
  };
}

//! The rows of the shapes of one scene: where they are, for all views.
/*!
 The rows themselves are only on the GPU. `TransformResolveStage` is their only
 writer, and all others get them to read.
*/
class ShapeRows {
public:
  using Buffer = upload::PersistentStructuredBuffer<ShapeRow, ShapeIndex>;

  OXGN_VRTX_API explicit ShapeRows(observer_ptr<Graphics> gfx);
  OXGN_VRTX_API ~ShapeRows();

  OXYGEN_MAKE_NON_COPYABLE(ShapeRows)
  OXYGEN_MAKE_NON_MOVABLE(ShapeRows)

  //! Once in each frame, when the GPU is done with the last one of this slot.
  OXGN_VRTX_API auto OnFrameStart(frame::Slot slot) -> void;

  //! Gives a shape a row, which it keeps until `Release`.
  OXGN_VRTX_NDAPI auto Add(const ShapeOnCpu& shape) -> ShapeHandle;
  //! Another shape can have the index when no frame uses it any more.
  OXGN_VRTX_API auto Release(ShapeHandle shape) -> void;

  //! Whether the handle still stands for the shape that it was given for.
  OXGN_VRTX_NDAPI auto IsHandleCurrent(ShapeHandle shape) const noexcept
    -> bool;

  [[nodiscard]] auto At(const ShapeIndex index) -> ShapeOnCpu&
  {
    return on_cpu_.at(index.get());
  }
  [[nodiscard]] auto At(const ShapeIndex index) const -> const ShapeOnCpu&
  {
    return on_cpu_.at(index.get());
  }

  //! At the `ShapeIndex`. Some are of no shape.
  [[nodiscard]] auto OnCpu() const noexcept -> std::span<const ShapeOnCpu>
  {
    return on_cpu_;
  }

  [[nodiscard]] auto OnGpu() noexcept -> Buffer& { return on_gpu_; }
  [[nodiscard]] auto OnGpu() const noexcept -> const Buffer& { return on_gpu_; }

  //! Shapes that got a row, and those that gave it back, from the start.
  OXGN_VRTX_NDAPI auto AddedCount() const noexcept -> std::size_t;
  OXGN_VRTX_NDAPI auto ReleasedCount() const noexcept -> std::size_t;
  //! Rows that there are, whether in use or not.
  [[nodiscard]] auto RowCount() const noexcept -> std::size_t
  {
    return on_cpu_.size();
  }

private:
  nexus::IndexPool<ShapeIndex> indices_;
  std::vector<ShapeOnCpu> on_cpu_; //!< At the `ShapeIndex`.
  Buffer on_gpu_;
};

} // namespace oxygen::vortex::sceneprep
