//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cmath>
#include <cstdint>

#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Control/EventLog.h>
#include <Oxygen/Player/PlaySession.h>
#include <Oxygen/Player/Protocol/EventPublisher.h>
#include <Oxygen/Player/Protocol/PlayerProtocol.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Vortex/Diagnostics/GpuWorkSummary.h>

namespace oxygen::player {

EventPublisher::EventPublisher(const observer_ptr<control::EventLog> log)
  : log_(log)
{
  CHECK_NOTNULL_F(log_.get());
}

auto EventPublisher::OnSessionStarted(const PlaySession& session) -> void
{
  log_->Publish(kLifecycleTopic,
    LifecycleData(LifecycleState::kSessionStarted, session.ScenePath()));
}

auto EventPublisher::OnSessionDecided(const PlaySession& session) -> void
{
  log_->Publish(kLifecycleTopic, OutcomeData(session));
}

auto EventPublisher::OnSessionPaused(const PlaySession& session) -> void
{
  log_->Publish(kLifecycleTopic,
    LifecycleData(LifecycleState::kPaused, session.ScenePath()));
}

auto EventPublisher::OnSessionResumed(const PlaySession& session) -> void
{
  log_->Publish(kLifecycleTopic,
    LifecycleData(LifecycleState::kResumed, session.ScenePath()));
}

auto EventPublisher::OnSessionEnded(const PlaySession& session) -> void
{
  log_->Publish(kLifecycleTopic,
    LifecycleData(LifecycleState::kSessionEnded, session.ScenePath()));
}

auto EventPublisher::OnStopping() -> void
{
  log_->Publish(kLifecycleTopic, LifecycleData(LifecycleState::kStopping));
}

auto EventPublisher::OnScriptDiagnostic(
  const scripting::ScriptDiagnostic& diagnostic) -> void
{
  log_->Publish(kDiagnosticTopic, DiagnosticData(diagnostic));
}

auto EventPublisher::OnFrameRate(const float frames_per_second) -> void
{
  if (!log_->HasInterest(kStatsTopic)) {
    last_fps_.reset();
    return;
  }
  const auto fps = static_cast<std::uint32_t>(std::lround(frames_per_second));
  if (last_fps_ != fps) {
    last_fps_ = fps;
    log_->Publish(kStatsTopic, StatsData(fps));
  }
}

auto EventPublisher::WantsGpuWork() const -> bool
{
  return log_->HasInterest(kGpuWorkTopic);
}

auto EventPublisher::OnGpuWork(const vortex::GpuWorkSummary& summary) -> void
{
  log_->Publish(kGpuWorkTopic, GpuWorkData(summary));
}

} // namespace oxygen::player
