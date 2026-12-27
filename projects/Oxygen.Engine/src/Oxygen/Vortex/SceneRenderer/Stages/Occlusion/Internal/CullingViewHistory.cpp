//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/SubmissionCallback.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Vortex/Internal/StructuredGpuBuffer.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/CullingViewHistory.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/DrawCullPass.h>

namespace oxygen::vortex::occlusion::internal {

namespace {

  constexpr auto kEntryStride
    = static_cast<std::uint32_t>(sizeof(std::uint32_t));
  //! The smallest history, in draws.
  constexpr std::uint32_t kMinHistoryCapacity = 64U;

  auto TrackFromKnownOrCommon(
    graphics::CommandRecorder& recorder, const graphics::Buffer& buffer) -> void
  {
    if (recorder.IsResourceTracked(buffer)
      || recorder.AdoptKnownResourceState(buffer)) {
      return;
    }
    recorder.BeginTrackingResourceState(
      buffer, graphics::ResourceStates::kCommon, true);
  }

} // namespace

CullingViewHistory::CullingViewHistory(std::string debug_name)
  : debug_name_(std::move(debug_name))
{
}

CullingViewHistory::~CullingViewHistory() = default;

auto CullingViewHistory::Prepare(graphics::CommandRecorder& recorder,
  const std::shared_ptr<Graphics>& gfx, const std::uint32_t index_count,
  const bool reset) -> std::optional<DrawCullHistory>
{
  const auto valid = *written_ && !reset;
  *written_ = false;
  if (!EnsureCapacity(recorder, gfx, index_count)) {
    return std::nullopt;
  }
  return DrawCullHistory {
    .history = observer_ptr<const graphics::Buffer> { history_->GetBuffer() },
    .history_uav = history_->GetUav(),
    .valid = valid,
  };
}

auto CullingViewHistory::EnsureCapacity(graphics::CommandRecorder& recorder,
  const std::shared_ptr<Graphics>& gfx, const std::uint32_t capacity) -> bool
{
  if (history_ != nullptr && history_->GetCapacity() >= capacity) {
    return true;
  }
  auto grown = std::make_unique<vortex::internal::StructuredGpuBuffer>(
    debug_name_ + ".History", kEntryStride);
  if (!grown->Ensure(
        gfx, std::bit_ceil((std::max)(capacity, kMinHistoryCapacity)))) {
    return false;
  }
  if (history_ != nullptr) {
    const auto& source = *history_->GetBuffer();
    auto& target = *grown->GetBuffer();
    TrackFromKnownOrCommon(recorder, source);
    TrackFromKnownOrCommon(recorder, target);
    recorder.RequireResourceState(
      source, graphics::ResourceStates::kCopySource);
    recorder.RequireResourceState(target, graphics::ResourceStates::kCopyDest);
    recorder.FlushBarriers();
    recorder.CopyBuffer(target, 0U, source, 0U,
      static_cast<std::size_t>(history_->GetCapacity()) * kEntryStride);
  }
  history_ = std::move(grown);
  return true;
}

auto CullingViewHistory::SetWrittenOnSubmission(
  graphics::CommandRecorder& recorder, const bool written) -> void
{
  *written_ = false;
  if (!written) {
    return;
  }
  recorder.OnSubmission(
    [state = written_](const graphics::SubmissionOutcome outcome) -> void {
      *state = outcome == graphics::SubmissionOutcome::kSubmitted;
    });
}

} // namespace oxygen::vortex::occlusion::internal
