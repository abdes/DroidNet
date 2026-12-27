
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <ranges>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/ScenePrep/DrawRows.h>
#include <Oxygen/Vortex/ScenePrep/ViewDraws.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/DrawRun.h>

namespace oxygen::vortex::sceneprep {

ViewDraws::ViewDraws(const observer_ptr<Graphics> gfx)
  : on_gpu_(gfx, "ScenePrep.TransparentDraws")
{
}

ViewDraws::~ViewDraws() = default;

auto ViewDraws::Put(std::vector<DrawIndex> transparent) -> void
{
  const auto same_until
    = static_cast<std::size_t>(std::distance(transparent_.begin(),
      std::ranges::mismatch(transparent_, transparent).in1));
  sent_until_ = (std::min)(sent_until_, same_until);
  transparent_ = std::move(transparent);
}

auto ViewDraws::Runs(const DrawRows& rows) const -> std::vector<DrawRun>
{
  auto runs = std::vector<DrawRun> {};
  for (auto i = 0U; i < transparent_.size(); ++i) {
    const auto state = PipelineStateOf(rows.At(transparent_.at(i)).passes);
    if (runs.empty() || runs.back().state != state) {
      runs.push_back({
        .list = on_gpu_.GetSrv(),
        .first = i,
        .state = state,
      });
    }
    ++runs.back().count;
  }
  return runs;
}

auto ViewDraws::TriangleCount(const DrawRows& rows) const -> std::uint64_t
{
  constexpr auto kTriangleVertices = 3U;
  return std::ranges::fold_left(transparent_, std::uint64_t { 0U },
    [&rows](const std::uint64_t count, const DrawIndex draw) -> std::uint64_t {
      return count + (rows.At(draw).vertex_count / kTriangleVertices);
    });
}

auto ViewDraws::AddBatches(
  RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool
{
  if (sent_until_ == transparent_.size()) {
    return true;
  }
  const auto unsent = std::views::iota(static_cast<std::uint32_t>(sent_until_),
                        static_cast<std::uint32_t>(transparent_.size()))
    | std::views::transform(
      [](const std::uint32_t slot) -> DrawSlot { return DrawSlot { slot }; })
    | std::ranges::to<std::vector<DrawSlot>>();
  const auto batch = row_write_pass.MakeBatch(
    on_gpu_, unsent, [this](const DrawSlot slot) -> DrawIndex {
      return transparent_.at(slot.get());
    });
  if (!batch) {
    return false;
  }
  batches.push_back(*batch);
  return true;
}

auto ViewDraws::OnSent() -> void { sent_until_ = transparent_.size(); }

} // namespace oxygen::vortex::sceneprep
