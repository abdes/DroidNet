//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/ScenePrep/ShownLods.h>
#include <Oxygen/Vortex/ScenePrep/ShownLodsOnGpu.h>

namespace oxygen::vortex::sceneprep {

ShownLodsOnGpu::ShownLodsOnGpu(const observer_ptr<Graphics> gfx)
  : on_gpu_(gfx, "ScenePrep.ShownLods")
{
}

ShownLodsOnGpu::~ShownLodsOnGpu() = default;

auto ShownLodsOnGpu::AddBatches(const ShownLods& lods,
  RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool
{
  const auto shown = lods.All();
  now_.assign((shown.size() + sizeof(LodWord) - 1U) / sizeof(LodWord), {});
  if (!shown.empty()) {
    std::memcpy(now_.data(), shown.data(), shown.size());
  }
  auto unsent = std::vector<LodWordIndex> {};
  for (auto i = std::size_t { 0U }; i < now_.size(); ++i) {
    if (i >= sent_.size() || sent_.at(i) != now_.at(i)) {
      unsent.emplace_back(static_cast<std::uint32_t>(i));
    }
  }
  if (unsent.empty()) {
    return true;
  }
  const auto batch = row_write_pass.MakeBatch(on_gpu_, unsent,
    [this](const LodWordIndex word) -> LodWord { return now_.at(word.get()); });
  if (!batch) {
    return false;
  }
  batches.push_back(*batch);
  return true;
}

auto ShownLodsOnGpu::OnSent() -> void { sent_ = now_; }

} // namespace oxygen::vortex::sceneprep
