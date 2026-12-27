//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Vortex/Internal/MeshRasterState.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Types/DrawVisibility.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::graphics {
class Buffer;
class CommandRecorder;
} // namespace oxygen::graphics

namespace oxygen::vortex {
class Renderer;
} // namespace oxygen::vortex

namespace oxygen::vortex::occlusion::internal {

//! The draws that a list may have.
struct IndirectDrawSource {
  //! Those that `frame` has in `runs`, at the LODs that its view shows.
  /*!
   \param needed_passes Draws with none of them are left out. Empty leaves out
   none.
  */
  [[nodiscard]] static auto Of(const PreparedSceneFrame& frame,
    const std::span<const DrawRun> runs, const PassMask needed_passes = {})
    -> IndirectDrawSource
  {
    return {
      .runs = runs,
      .draw_rows = frame.bindless_draw_rows_slot,
      .shown_lods = frame.bindless_shown_lods_slot,
      .needed_passes = needed_passes,
    };
  }

  //! In the order in which they are drawn. None is empty.
  std::span<const DrawRun> runs;
  ShaderVisibleIndex draw_rows { kInvalidShaderVisibleIndex };
  //! The LOD that is shown of each shape. When it is invalid, all count.
  ShaderVisibleIndex shown_lods { kInvalidShaderVisibleIndex };
  PassMask needed_passes;
};

//! The commands of one run.
struct IndirectDrawSegment {
  vortex::internal::MeshRasterState raster_state {};
  std::uint32_t first_command { 0U };
  //! The most commands that it can have: the draws of the run.
  std::uint32_t room { 0U };
};

//! The GPU-compacted commands of one list, valid until the end of the frame.
//! `counts` holds one `uint` for each segment: how many commands it has.
struct IndirectDrawList {
  observer_ptr<const graphics::Buffer> arguments;
  observer_ptr<const graphics::Buffer> counts;
  std::vector<IndirectDrawSegment> segments;

  [[nodiscard]] auto IsEmpty() const noexcept -> bool
  {
    return arguments == nullptr || counts == nullptr || segments.empty();
  }
};

//! One indirect draw command: a D3D12_DRAW_ARGUMENTS record.
/*!
 Lists use the plain DRAW command signature. The draw index travels in
 `start_instance_location`, which mesh shaders read as
 `SV_StartInstanceLocation`; no command changes root arguments.
*/
struct IndirectDrawCommand {
  std::uint32_t vertex_count_per_instance { 0U };
  std::uint32_t instance_count { 0U };
  std::uint32_t start_vertex_location { 0U };
  std::uint32_t start_instance_location { 0U };
};
// The stride of the DRAW command signature: sizeof(D3D12_DRAW_ARGUMENTS).
static_assert(sizeof(IndirectDrawCommand) == 16U);

//! Has the GPU make the commands for runs of draws.
/*!
 `Build` keeps the draws whose visibility bits match, in their order. `Draw`
 binds the pipeline of each run through the caller and issues one
 `ExecuteIndirect` with the GPU count. So a pass costs the CPU the same however
 many draws a run has.

 Each `Build` in a frame gets its own buffers, so lists stay valid until the
 end of the frame. Buffers are reused in later frames.
*/
class IndirectListBuilder {
public:
  //! Binds the pipeline and root arguments for the raster state of a run.
  using BindPipeline
    = std::function<void(const vortex::internal::MeshRasterState&)>;

  OXGN_VRTX_API IndirectListBuilder(
    Renderer& renderer, std::string_view debug_name);
  OXGN_VRTX_API ~IndirectListBuilder();

  OXYGEN_MAKE_NON_COPYABLE(IndirectListBuilder)
  OXYGEN_MAKE_NON_MOVABLE(IndirectListBuilder)

  //! Puts draws in upload memory until the end of the frame, and cuts them into
  //! runs wherever the state changes. None when there is no memory.
  OXGN_VRTX_API auto Upload(frame::SequenceNumber frame_sequence,
    frame::Slot frame_slot, std::span<const DrawWithState> draws)
    -> std::vector<DrawRun>;

  //! Records the compaction of the draws; an empty list when it cannot.
  /*!
   Must be recorded outside a render pass: it binds compute pipelines. A draw is
   kept when the predicate keeps its visibility bits. Without valid `visibility`
   nothing was culled, and all draws that `draws` describes are kept.
  */
  OXGN_VRTX_API auto Build(graphics::CommandRecorder& recorder,
    frame::SequenceNumber frame_sequence, frame::Slot frame_slot,
    const IndirectDrawSource& draws, const DrawVisibilityProducts& visibility,
    DrawVisibilityPredicate predicate) -> IndirectDrawList;

  //! Issues every segment of `list`, binding each segment's pipeline first.
  OXGN_VRTX_API static auto Draw(graphics::CommandRecorder& recorder,
    const IndirectDrawList& list, const BindPipeline& bind_pipeline) -> void;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace oxygen::vortex::occlusion::internal
