//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/Generated.OcclusionContracts.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/ListedRuns.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/Upload/TransientStructuredBuffer.h>

namespace oxygen::vortex::occlusion::internal {

auto DrawCountOf(const std::span<const DrawRun> runs) -> std::uint32_t
{
  return std::ranges::fold_left(runs, 0U,
    [](const std::uint32_t count, const DrawRun& run) -> std::uint32_t {
      return count + run.count;
    });
}

auto PublishRuns(upload::TransientStructuredBuffer& buffer,
  const std::span<const DrawRun> runs) -> ShaderVisibleIndex
{
  auto listed = std::vector<ListedRun> {};
  listed.reserve(runs.size());
  auto first_draw = 0U;
  for (const auto& run : runs) {
    CHECK_F(run.count != 0U, "a run has no draws");
    listed.push_back({
      .list_srv = run.list,
      .first_in_list = run.first,
      .draw_count = run.count,
      .first_draw = first_draw,
    });
    first_draw += run.count;
  }
  const auto allocation
    = buffer.Allocate(static_cast<std::uint32_t>(listed.size()));
  if (!allocation.has_value()
    || !allocation->TryWriteRange(std::span<const ListedRun> { listed })) {
    return kInvalidShaderVisibleIndex;
  }
  return allocation->srv;
}

} // namespace oxygen::vortex::occlusion::internal
