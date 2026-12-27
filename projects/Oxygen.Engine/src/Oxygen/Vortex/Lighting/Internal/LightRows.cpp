//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstdint>
#include <optional>
#include <ranges>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Vortex/Lighting/Internal/LightRows.h>
#include <Oxygen/Vortex/Lighting/Types/ForwardLocalLightRecord.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>

namespace oxygen::vortex::lighting::internal {

LightRows::LightRows(const observer_ptr<Graphics> gfx)
  : on_gpu_(gfx, "LightingService.LightRows")
{
}

LightRows::~LightRows() = default;

auto LightRows::OnFrameStart(const frame::Slot slot) -> void
{
  indices_.OnBeginFrame(slot);
}

auto LightRows::Add() -> LightHandle
{
  const auto handle = indices_.Allocate();
  if (on_cpu_.size() < indices_.IndexCount()) {
    on_cpu_.resize(indices_.IndexCount());
  }
  return handle;
}

auto LightRows::Write(const LocalLightIndex index, const LocalLight& light,
  const std::optional<ForwardLocalLightRecord>& record) -> void
{
  on_cpu_.at(index.get()) = light;
  if (record) {
    unsent_.insert_or_assign(index, *record);
  } else {
    unsent_.erase(index);
  }
}

auto LightRows::Release(const LightHandle light) -> void
{
  const auto released = indices_.Release(light);
  CHECK_F(released, "the light at row {} is gone already", light.index.get());
  on_cpu_.at(light.index.get()) = {};
  unsent_.erase(light.index);
}

auto LightRows::AddBatches(
  RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool
{
  if (unsent_.empty()) {
    return true;
  }
  auto lights = unsent_ | std::views::keys
    | std::ranges::to<std::vector<LocalLightIndex>>();
  std::ranges::sort(lights);
  const auto batch = row_write_pass.MakeBatch(on_gpu_, lights,
    [this](const LocalLightIndex light) -> ForwardLocalLightRecord {
      return unsent_.at(light);
    });
  if (!batch) {
    return false;
  }
  batches.push_back(*batch);
  return true;
}

auto LightRows::OnSent() -> void { unsent_.clear(); }

auto LightRows::AddedCount() const noexcept -> std::uint64_t
{
  return indices_.GetTelemetrySnapshot().allocate_calls;
}

auto LightRows::ReleasedCount() const noexcept -> std::uint64_t
{
  return indices_.GetTelemetrySnapshot().release_calls;
}

} // namespace oxygen::vortex::lighting::internal
