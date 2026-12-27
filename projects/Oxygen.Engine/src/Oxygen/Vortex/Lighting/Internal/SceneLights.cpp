//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Vortex/Lighting/Internal/LightStages.h>
#include <Oxygen/Vortex/Lighting/Internal/SceneLights.h>
#include <Oxygen/Vortex/Lighting/Types/ForwardLocalLightRecord.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/Lighting/Types/LocalLightTables.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>

namespace oxygen::vortex::lighting::internal {

SceneLights::SceneLights(
  const observer_ptr<Graphics> gfx, std::weak_ptr<const scene::Scene> scene)
  : scene_(std::move(scene))
  , rows_(gfx)
  , active_(gfx)
{
}

SceneLights::~SceneLights() = default;

auto SceneLights::OnFrameStart(const frame::Slot slot) -> void
{
  rows_.OnFrameStart(slot);
}

auto SceneLights::Prepare(const frame::SequenceNumber frame) -> void
{
  const auto scene = scene_.lock();
  CHECK_F(scene != nullptr, "the lights of a scene that has ended");

  if (std::exchange(frame_, frame) != frame && !was_lost_) {
    changed_.clear();
  }
  const auto now = SceneRevisions {
    .points = scene->GetLightRevision<scene::PointLight>(),
    .spots = scene->GetLightRevision<scene::SpotLight>(),
  };
  if (seen_ == now) {
    return;
  }
  const auto outdated = LightPreFilter(*scene, prepared_);
  LightResolveStage(*scene, outdated, prepared_, rows_, active_, changed_);
  // Those that wait are looked at again, whatever the scene says then.
  seen_ = outdated.some_wait ? std::nullopt : std::optional { now };
}

auto SceneLights::FindFailure() const
  -> std::optional<LightingPreparationFailure>
{
  const auto* const light = prepared_.FindUnusable();
  if (light == nullptr) {
    return std::nullopt;
  }
  const auto scene = scene_.lock();
  const auto node
    = scene != nullptr ? scene->TryGetNodeImpl(light->node) : nullptr;
  return LightingPreparationFailure {
    .error = light->error.value_or(LightingPreparationError::kInvalidInput),
    .family = LightingSelectionFamily::kLocal,
    .light_index = light->row.index,
    .light_name = node != nullptr ? std::string { node->GetName() } : "",
  };
}

auto SceneLights::SendChanges(RowWritePass& row_write_pass) -> bool
{
  auto batches = std::vector<RowBatch> {};
  if (!rows_.AddBatches(row_write_pass, batches)
    || !active_.AddBatches(row_write_pass, batches)
    || !row_write_pass.Write(batches)) {
    LOG_F(ERROR, "The rows of {} lights cannot be sent, and are tried again",
      rows_.UnsentCount());
    was_lost_ = true;
    return false;
  }
  was_lost_ = false;
  sent_bytes_ += (rows_.UnsentCount() * sizeof(ForwardLocalLightRecord))
    + (active_.UnsentCount() * sizeof(LightIndex));
  rows_.OnSent();
  active_.OnSent();
  return true;
}

auto SceneLights::Tables() const -> LocalLightTables
{
  return {
    .records = rows_.OnGpu().GetSrv(),
    .active = active_.OnGpu().GetSrv(),
    .active_count = static_cast<std::uint32_t>(active_.All().size()),
    .row_count = static_cast<std::uint32_t>(rows_.OnCpu().size()),
  };
}

auto SceneLights::GetStats() const -> resources::ResidencyStats
{
  const auto added = rows_.AddedCount();
  const auto released = rows_.ReleasedCount();
  const auto coming = rows_.UnsentCount();
  return {
    .ready = static_cast<std::size_t>(added - released) - coming,
    .coming = coming,
    .bytes = rows_.OnGpu().GetSize() + active_.OnGpu().GetSize(),
    .most = rows_.OnCpu().size(),
    .added = added,
    .evicted = released,
    .sent_bytes = sent_bytes_,
  };
}

} // namespace oxygen::vortex::lighting::internal
