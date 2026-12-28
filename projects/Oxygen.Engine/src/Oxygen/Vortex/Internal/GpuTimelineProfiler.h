//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen {
class Graphics;
}

namespace oxygen::graphics {
class CommandQueue;
class CommandRecorder;
class TimestampQueryProvider;
} // namespace oxygen::graphics

namespace oxygen::vortex::internal {

//! The version each frame of a timeline export states.
inline constexpr uint32_t kGpuTimelineFrameSchemaVersion = 2;
//! The version a multi-frame timeline report states.
inline constexpr uint32_t kGpuTimelineReportSchemaVersion = 3;

struct GpuTimelineDiagnostic {
  std::string code;
  std::string message;
  frame::SequenceNumber frame_sequence { 0 };
  uint32_t used_query_slots { 0 };
  uint32_t max_query_slots { 0 };
};

//! A timed scope. Its parent is the innermost scope open on the same command
//! recorder, else the frame span: only those contain it on the GPU.
struct GpuTimelineScope {
  uint32_t scope_id { 0 };
  uint32_t parent_scope_id { 0 };
  //! The innermost `Vortex.View` scope open, on any recorder, when this scope
  //! began; `0xFFFFFFFF` when none. Work a view records on its own command
  //! lists belongs to it without being nested in it.
  uint32_t view_scope_id { 0xFFFFFFFFU };
  std::vector<uint32_t> child_scope_ids;
  uint64_t name_hash { 0 };
  std::string display_name;
  //! The scope's `view` variable; zero when absent or not a number.
  uint64_t instance_id { 0 };
  //! The scope's `name` variable.
  std::string instance_name;
  uint32_t begin_query_slot { 0 };
  uint32_t end_query_slot { 0 };
  float start_ms { 0.0F };
  float end_ms { 0.0F };
  float duration_ms { 0.0F };
  uint16_t depth { 0 };
  uint16_t stream_id { 0 };
  uint8_t flags { 0 };
  bool valid { false };
};

struct GpuTimelineFrame {
  frame::SequenceNumber frame_sequence { 0 };
  uint64_t timestamp_frequency_hz { 0 };
  bool profiling_enabled { false };
  bool overflowed { false };
  uint32_t used_query_slots { 0 };
  std::vector<GpuTimelineScope> scopes;
  std::vector<GpuTimelineDiagnostic> diagnostics;
};

class GpuTimelineSink {
public:
  OXGN_VRTX_API virtual ~GpuTimelineSink() = default;

  [[nodiscard]] virtual auto ConsumeFrame(const GpuTimelineFrame& frame) -> bool
    = 0;
};

class GpuTimelineProfiler final : public graphics::IGpuProfileCollector {
public:
  OXGN_VRTX_API explicit GpuTimelineProfiler(
    observer_ptr<Graphics> graphics, bool record_frame_span = false);
  OXGN_VRTX_API ~GpuTimelineProfiler() override;

  OXYGEN_MAKE_NON_COPYABLE(GpuTimelineProfiler)
  OXYGEN_MAKE_NON_MOVABLE(GpuTimelineProfiler)

  OXGN_VRTX_API auto SetEnabled(bool enabled) -> void;
  [[nodiscard]] auto IsEnabled() const noexcept -> bool { return enabled_; }
  //! Failed recording/submission: skip query resolve and retire the range at
  //! the normal frame-tail fence. This path performs no allocation.
  OXGN_VRTX_API auto InvalidateCurrentFrame() noexcept -> void;
  OXGN_VRTX_API auto SetMaxScopesPerFrame(uint32_t max_scopes) -> void;
  OXGN_VRTX_API auto SetRetainLatestFrame(bool retain_latest_frame) -> void;

  OXGN_VRTX_API auto OnFrameStart(frame::SequenceNumber frame_sequence) -> void;
  OXGN_VRTX_API auto OnFrameRecordTailResolve() -> void;

  OXGN_VRTX_API auto BeginScope(graphics::CommandRecorder& recorder,
    const graphics::GpuProfileScopeInfo& info,
    graphics::GpuProfileCollectorState& state) -> void override;

  OXGN_VRTX_API auto EndScope(graphics::CommandRecorder& recorder,
    graphics::GpuProfileCollectorState& state) -> void override;

  OXGN_VRTX_API auto AddSink(std::shared_ptr<GpuTimelineSink> sink) -> void;
  OXGN_VRTX_API auto RequestOneShotExport(const std::filesystem::path& path)
    -> void;
  [[nodiscard]] OXGN_VRTX_API auto RequestRecording(
    const std::filesystem::path& path, uint32_t frame_count) -> bool;

  [[nodiscard]] OXGN_VRTX_API auto GetLastPublishedFrame() const
    -> std::optional<GpuTimelineFrame>;

private:
  struct GpuScopeRecord {
    uint64_t scope_name_hash { 0 };
    const char* display_name { nullptr };
    uint64_t instance_id { 0 };
    std::string instance_name;
    //! Identifies the recorder while the scope is open; never dereferenced.
    const graphics::CommandRecorder* recorder { nullptr };
    uint32_t parent_scope_id { 0 };
    uint32_t view_scope_id { 0 };
    uint32_t begin_query_slot { 0 };
    uint32_t end_query_slot { 0 };
    uint16_t depth { 0 };
    uint16_t stream_id { 0 };
    uint8_t flags { 0 };
  };

  struct GpuFrameCapture {
    frame::SequenceNumber frame_sequence { 0 };
    uint64_t resolve_fence_value { 0 };
    uint64_t timestamp_frequency_hz { 0 };
    uint32_t query_offset { 0 };
    uint32_t used_query_slots { 0 };
    bool profiling_enabled { false };
    bool overflowed { false };
    bool resolve_submitted { false };
    std::vector<GpuScopeRecord> scopes;
    std::vector<GpuTimelineDiagnostic> diagnostics;
  };

  static constexpr uint32_t kInvalidScopeId = 0xFFFFFFFFU;
  static constexpr uint8_t kGpuScopeFlagComplete = 1U << 0U;
  static constexpr uint8_t kGpuScopeFlagValid = 1U << 1U;
  static constexpr uint32_t kCaptureSlots = frame::kFramesInFlight.get() + 1U;

  auto ConsumePreviousFrame() -> void;
  auto ResetForFrame(frame::SequenceNumber frame_sequence) -> void;
  auto CloseIncompleteScopes() -> void;
  auto BuildTimelineFrame(const GpuFrameCapture& capture,
    const std::span<const uint64_t>& ticks) const -> GpuTimelineFrame;
  auto PublishFrame(const GpuTimelineFrame& frame) -> void;
  auto InternName(std::string_view name) -> const char*;
  auto ResolveGraphicsQueue() const -> observer_ptr<graphics::CommandQueue>;
  auto ResolveTimestampProvider() const
    -> observer_ptr<graphics::TimestampQueryProvider>;
  auto AddDiagnostic(std::string code, std::string message) -> void;

  observer_ptr<Graphics> graphics_ { nullptr };
  bool enabled_ { false };
  //! Set while the profiler acquires its own timestamp lists.
  bool own_recording_ { false };
  std::thread::id frame_thread_ {};
  bool retain_latest_frame_ { false };
  uint32_t max_scopes_per_frame_ { 4096U };
  uint32_t query_stride_ { 0U };
  std::vector<uint32_t> scope_stack_;
  GpuFrameCapture frame_capture_ {};
  std::unique_ptr<graphics::GpuProfileCollectorState> frame_scope_state_;
  std::deque<GpuFrameCapture> pending_frames_;
  std::vector<GpuFrameCapture> reusable_captures_;
  std::unordered_map<std::string, uint64_t> interned_names_;
  std::vector<std::shared_ptr<GpuTimelineSink>> sinks_;
  std::weak_ptr<GpuTimelineSink> recording_sink_;
  mutable std::mutex published_frame_mutex_;
  std::optional<GpuTimelineFrame> last_published_frame_;
};

} // namespace oxygen::vortex::internal
