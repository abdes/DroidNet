
#include <algorithm>
#include <cstdint>
#include <ranges>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/ScenePrep/DrawRows.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>

namespace oxygen::vortex::sceneprep {

DrawRows::DrawRows(const observer_ptr<Graphics> gfx)
  : on_gpu_(gfx, "ScenePrep.DrawRows")
{
}

DrawRows::~DrawRows() = default;

auto DrawRows::OnFrameStart(const frame::Slot slot) -> void
{
  indices_.OnBeginFrame(slot);
}

auto DrawRows::Add(const DrawPart& part, const DrawRow& row) -> DrawHandle
{
  const auto handle = indices_.Allocate();
  if (on_cpu_.size() < indices_.IndexCount()) {
    on_cpu_.resize(indices_.IndexCount());
  }
  on_cpu_.at(handle.index.get()).part = part;
  Write(handle.index, row);
  return handle;
}

auto DrawRows::Write(const DrawIndex draw, const DrawRow& row) -> void
{
  auto& on_cpu = on_cpu_.at(draw.get());
  on_cpu.passes = row.passes;
  on_cpu.vertex_count
    = row.is_indexed != 0U ? row.index_count : row.vertex_count;
  unsent_.insert_or_assign(draw, row);
}

auto DrawRows::Release(const DrawHandle draw) -> void
{
  const auto released = indices_.Release(draw);
  CHECK_F(released, "the draw at row {} is gone already", draw.index.get());
  on_cpu_.at(draw.index.get()) = {};
  unsent_.erase(draw.index);
}

auto DrawRows::AddBatches(
  RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool
{
  if (unsent_.empty()) {
    return true;
  }
  auto draws
    = unsent_ | std::views::keys | std::ranges::to<std::vector<DrawIndex>>();
  std::ranges::sort(draws);
  const auto batch = row_write_pass.MakeBatch(on_gpu_, draws,
    [this](const DrawIndex draw) -> DrawRow { return unsent_.at(draw); });
  if (!batch) {
    return false;
  }
  batches.push_back(*batch);
  return true;
}

auto DrawRows::OnSent() -> void { unsent_.clear(); }

auto DrawRows::AddedCount() const noexcept -> std::uint64_t
{
  return indices_.GetTelemetrySnapshot().allocate_calls;
}

auto DrawRows::ReleasedCount() const noexcept -> std::uint64_t
{
  return indices_.GetTelemetrySnapshot().release_calls;
}

} // namespace oxygen::vortex::sceneprep
