//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Player/IPlayerListener.h>

namespace oxygen::control {
class EventLog;
} // namespace oxygen::control

namespace oxygen::player {

//! Publishes how the player goes as events for remote clients.
class EventPublisher final : public IPlayerListener {
public:
  //! `log` must outlive the publisher.
  explicit EventPublisher(observer_ptr<control::EventLog> log);
  ~EventPublisher() override = default;

  OXYGEN_MAKE_NON_COPYABLE(EventPublisher)
  OXYGEN_MAKE_NON_MOVABLE(EventPublisher)

  auto OnSessionStarted(const PlaySession& session) -> void override;
  auto OnSessionDecided(const PlaySession& session) -> void override;
  auto OnSessionPaused(const PlaySession& session) -> void override;
  auto OnSessionResumed(const PlaySession& session) -> void override;
  auto OnSessionEnded(const PlaySession& session) -> void override;
  auto OnStopping() -> void override;
  auto OnScriptDiagnostic(const scripting::ScriptDiagnostic& diagnostic)
    -> void override;
  //! Publishes whole frames per second when they change, and only while a
  //! client listens.
  auto OnFrameRate(float frames_per_second) -> void override;
  [[nodiscard]] auto WantsGpuWork() const -> bool override;
  auto OnGpuWork(const vortex::GpuWorkSummary& summary) -> void override;

private:
  observer_ptr<control::EventLog> log_;
  std::optional<std::uint32_t> last_fps_;
};

} // namespace oxygen::player
