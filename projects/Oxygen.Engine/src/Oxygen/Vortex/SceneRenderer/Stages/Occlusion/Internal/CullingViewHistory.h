//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Vortex/Internal/StructuredGpuBuffer.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/DrawCullPass.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/HistorySlotAllocator.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::graphics {
class CommandRecorder;
} // namespace oxygen::graphics

namespace oxygen::vortex::upload {
class TransientStructuredBuffer;
} // namespace oxygen::vortex::upload

namespace oxygen::vortex::occlusion::internal {

//! The visibility history of one culling view, camera or shadow.
/*!
 It is on the GPU, one `uint` per slot, and `Prepare` lets it grow without
 losing what it has. It is valid for the next frame only when that frame's
 phase 2 wrote it and its recording was submitted (`SetWrittenOnSubmission`).
*/
class CullingViewHistory {
public:
  OXGN_VRTX_API explicit CullingViewHistory(std::string debug_name);
  OXGN_VRTX_API ~CullingViewHistory();

  OXYGEN_MAKE_NON_COPYABLE(CullingViewHistory)
  OXYGEN_DEFAULT_MOVABLE(CullingViewHistory)

  //! Binds this frame's history for draws that keep their index, below
  //! `index_count`; nothing when there is no memory, and the view then culls by
  //! frustum only.
  /*!
   `reset` discards the history: phase 1 then draws every draw in the
   frustum.
  */
  OXGN_VRTX_API auto Prepare(graphics::CommandRecorder& recorder,
    const std::shared_ptr<Graphics>& gfx, std::uint32_t index_count, bool reset)
    -> std::optional<DrawCullHistory>;

  //! The same for entries of the draw metadata, which have another index in
  //! each frame: each gets the slot that it had.
  /*!
   `reset` discards the history: phase 1 then draws every draw in the
   frustum. `slot_words` is the caller's per-frame upload buffer, already
   started for this frame.
  */
  OXGN_VRTX_API auto Prepare(graphics::CommandRecorder& recorder,
    const std::shared_ptr<Graphics>& gfx,
    upload::TransientStructuredBuffer& slot_words,
    std::span<const PreparedSceneFrame::DrawSource> draws,
    std::uint32_t draw_count, bool reset) -> std::optional<DrawCullHistory>;

  //! The history is valid next frame only if `recorder`, whose phase 2
  //! wrote it, is submitted.
  OXGN_VRTX_API auto SetWrittenOnSubmission(
    graphics::CommandRecorder& recorder, bool written) -> void;
  //! This frame wrote no history.
  auto ClearWritten() noexcept -> void { *written_ = false; }

private:
  auto EnsureCapacity(graphics::CommandRecorder& recorder,
    const std::shared_ptr<Graphics>& gfx, std::uint32_t capacity) -> bool;

  std::string debug_name_;
  HistorySlotAllocator slots_;
  //! Replaced, with its contents copied, when the slot capacity grows.
  std::unique_ptr<vortex::internal::StructuredGpuBuffer> history_;
  std::vector<std::uint32_t> slot_words_;
  //! Shared with pending submission callbacks, which may outlive a move.
  std::shared_ptr<bool> written_ { std::make_shared<bool>(false) };
};

} // namespace oxygen::vortex::occlusion::internal
