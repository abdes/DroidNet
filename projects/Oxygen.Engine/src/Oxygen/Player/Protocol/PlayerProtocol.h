//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Player/SceneFailure.h>
#include <Oxygen/SceneInstantiation/SceneInstantiation.h>

namespace oxygen::scripting {
struct ScriptDiagnostic;
} // namespace oxygen::scripting

namespace oxygen::vortex {
struct GpuWorkSummary;
} // namespace oxygen::vortex

namespace oxygen::player {

class PlaySession;

// What the player says to remote clients, in the form that
// `oxygen.player-protocol.schema.json` gives it. How it travels is not decided
// here.

//! How the player and its sessions go.
inline constexpr std::string_view kLifecycleTopic = "lifecycle";
//! The mistakes in scripts.
inline constexpr std::string_view kDiagnosticTopic = "diagnostic";
//! How fast the game runs.
inline constexpr std::string_view kStatsTopic = "stats";
//! What the graphics card does.
inline constexpr std::string_view kGpuWorkTopic = "gpu_work";

//! The states that a `lifecycle` event says no more about.
enum class LifecycleState : std::uint8_t {
  kSessionStarted,
  kPaused,
  kResumed,
  kSessionEnded,
  //! The program ends.
  kStopping,
};

//! Data of a `lifecycle` event. `scene` is empty when it is about no session.
[[nodiscard]] auto LifecycleData(
  LifecycleState state, std::string_view scene = {}) -> nlohmann::json;

//! What has become of a session that plays or has failed: the data of its
//! `lifecycle` event, and of the answer to "play", whose error has the message.
[[nodiscard]] auto OutcomeData(const PlaySession& session) -> nlohmann::json;

//! The outcome of a scene that plays, seen through this camera.
[[nodiscard]] auto SceneLoadedData(std::string_view scene,
  std::string_view camera,
  std::span<const instantiation::SceneInstantiationIssue> issues)
  -> nlohmann::json;

//! The outcome of a scene that cannot be played.
[[nodiscard]] auto SceneFailedData(
  std::string_view scene, const SceneFailure& failure) -> nlohmann::json;

//! The schema of the answer to "play", whether the scene plays or has failed.
//! It is the outcome without the message, which the error has.
[[nodiscard]] auto PlayAnswerSchema() -> nlohmann::json;

//! Data of a `diagnostic` event: the diagnostic itself.
[[nodiscard]] auto DiagnosticData(const scripting::ScriptDiagnostic& diagnostic)
  -> nlohmann::json;

//! Data of a `stats` event: whole frames per second.
[[nodiscard]] auto StatsData(std::uint32_t fps) -> nlohmann::json;

//! Data of a `gpu_work` event: the summary, field for field, with buckets
//! written as their catalog ids.
[[nodiscard]] auto GpuWorkData(const vortex::GpuWorkSummary& summary)
  -> nlohmann::json;

} // namespace oxygen::player
