//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Base/Macros.h>

namespace oxygen::scripting {
struct ScriptDiagnostic;
} // namespace oxygen::scripting

namespace oxygen::vortex {
struct GpuWorkSummary;
} // namespace oxygen::vortex

namespace oxygen::player {

class PlaySession;

//! Follows the player from outside.
/*!
 For each session, in this order: it has started; it is decided, unless it ends
 before that; it has ended. When the program ends, it only says that it stops.
*/
class IPlayerListener {
public:
  IPlayerListener() = default;
  virtual ~IPlayerListener() = default;

  OXYGEN_MAKE_NON_COPYABLE(IPlayerListener)
  OXYGEN_MAKE_NON_MOVABLE(IPlayerListener)

  virtual auto OnSessionStarted(const PlaySession& session) -> void = 0;
  //! The session plays or has failed.
  virtual auto OnSessionDecided(const PlaySession& session) -> void = 0;
  virtual auto OnSessionPaused(const PlaySession& session) -> void = 0;
  virtual auto OnSessionResumed(const PlaySession& session) -> void = 0;
  virtual auto OnSessionEnded(const PlaySession& session) -> void = 0;
  //! The program ends.
  virtual auto OnStopping() -> void = 0;

  //! A script has a mistake. Called from any thread.
  virtual auto OnScriptDiagnostic(const scripting::ScriptDiagnostic& diagnostic)
    -> void = 0;

  //! Called in each frame.
  virtual auto OnFrameRate(float frames_per_second) -> void = 0;

  //! Whether to measure the GPU work, which costs something.
  [[nodiscard]] virtual auto WantsGpuWork() const -> bool = 0;
  //! Called for each new summary, while it is wanted.
  virtual auto OnGpuWork(const vortex::GpuWorkSummary& summary) -> void = 0;
};

} // namespace oxygen::player
