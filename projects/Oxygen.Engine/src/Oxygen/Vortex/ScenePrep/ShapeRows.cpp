//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>

namespace oxygen::vortex::sceneprep {

ShapeRows::ShapeRows(const observer_ptr<Graphics> gfx)
  : on_gpu_(gfx, "ScenePrep.ShapeRows")
{
}

ShapeRows::~ShapeRows() = default;

auto ShapeRows::OnFrameStart(const frame::Slot slot) -> void
{
  indices_.OnBeginFrame(slot);
}

auto ShapeRows::Add(const ShapeOnCpu& shape) -> ShapeHandle
{
  const auto handle = indices_.Allocate();
  if (on_cpu_.size() < indices_.IndexCount()) {
    on_cpu_.resize(indices_.IndexCount());
  }
  At(handle.index) = shape;
  return handle;
}

auto ShapeRows::Release(const ShapeHandle shape) -> void
{
  const auto released = indices_.Release(shape);
  CHECK_F(released, "the shape at row {} is gone already", shape.index.get());
  At(shape.index) = {};
}

auto ShapeRows::IsHandleCurrent(const ShapeHandle shape) const noexcept -> bool
{
  return indices_.IsHandleCurrent(shape);
}

auto ShapeRows::AddedCount() const noexcept -> std::size_t
{
  return indices_.GetTelemetrySnapshot().allocate_calls;
}

auto ShapeRows::ReleasedCount() const noexcept -> std::size_t
{
  return indices_.GetTelemetrySnapshot().release_calls;
}

} // namespace oxygen::vortex::sceneprep
