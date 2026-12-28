//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Content/DependencyRequirementError.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/SourceKey.h>
#include <Oxygen/Data/StableId.h>
#include <Oxygen/Player/Internal/PlayerProtocol_schema.h>
#include <Oxygen/Player/PlaySession.h>
#include <Oxygen/Player/Protocol/PlayerProtocol.h>
#include <Oxygen/Player/SceneFailure.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/SceneInstantiation/SceneInstantiation.h>
#include <Oxygen/Scripting/Analysis/DiagnosticJson.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Vortex/Diagnostics/GpuWorkSummary.h>

namespace oxygen::player {

namespace {

  using nlohmann::json;

  auto ToJson(const vortex::GpuWorkStat& stat) -> json
  {
    return json { { "avg_ms", stat.avg_ms }, { "max_ms", stat.max_ms } };
  }

  auto ToJson(const vortex::GpuWorkGroup& group) -> json
  {
    auto items = json::array();
    for (const auto& item : group.items) {
      items.push_back(json {
        { "id", item.id },
        { "name", item.name },
        { "time", ToJson(item.time) },
      });
    }
    return json {
      { "bucket", vortex::GetGpuWorkBucketInfo(group.bucket).id },
      { "time", ToJson(group.time) },
      { "items", std::move(items) },
    };
  }

  auto ToJson(const std::span<const vortex::GpuWorkGroup> groups) -> json
  {
    auto result = json::array();
    for (const auto& group : groups) {
      result.push_back(ToJson(group));
    }
    return result;
  }

  auto ToJson(const content::FailedRequirement& failed) -> json
  {
    const auto& requirement = failed.requirement;
    const auto is_texture
      = requirement.kind == data::KeyReferenceKind::kTexture;
    auto entry = json {
      { "mount", failed.mount },
      { "kind", is_texture ? "texture" : "asset" },
      { "key", data::to_string(requirement.key) },
      { "failure", content::to_string(failed.failure) },
    };
    if (!is_texture) {
      entry["type"] = data::to_string(requirement.type);
    }
    if (failed.found_type.has_value()) {
      entry["found_type"] = data::to_string(*failed.found_type);
    }
    if (!failed.found_mount.empty()) {
      entry["found_mount"] = failed.found_mount;
    }
    return entry;
  }

  auto ToJson(const UnmetRequirements& unmet) -> json
  {
    auto requirements = json::array();
    for (const auto& failed : unmet.requirements) {
      requirements.push_back(ToJson(failed));
    }
    return json {
      { "source", unmet.pak.generic_string() },
      { "requirements", std::move(requirements) },
    };
  }

  auto ToJson(const SourceKeyConflict& conflict) -> json
  {
    return json {
      { "source", conflict.source },
      { "source_key", data::to_string(conflict.source_key) },
      { "existing_source", conflict.existing_source },
    };
  }

  auto ToJson(const instantiation::SceneInstantiationIssue& issue) -> json
  {
    auto entry = json {
      { "code", issue.code },
      { "scene", data::to_string(issue.scene) },
      { "message", issue.message },
    };
    if (issue.node_index.has_value()) {
      entry["node_index"] = *issue.node_index;
    }
    if (!issue.node_path.empty()) {
      auto path = json::array();
      for (const auto& id : issue.node_path) {
        path.push_back(data::to_string(id));
      }
      entry["node_path"] = std::move(path);
    }
    return entry;
  }

  auto AddIssues(json& outcome,
    const std::span<const instantiation::SceneInstantiationIssue> issues)
    -> void
  {
    if (issues.empty()) {
      return;
    }
    auto list = json::array();
    for (const auto& issue : issues) {
      list.push_back(ToJson(issue));
    }
    outcome["issues"] = std::move(list);
  }

  auto NameOf(const LifecycleState state) -> std::string_view
  {
    switch (state) {
    case LifecycleState::kSessionStarted:
      return "session_started";
    case LifecycleState::kPaused:
      return "paused";
    case LifecycleState::kResumed:
      return "resumed";
    case LifecycleState::kSessionEnded:
      return "session_ended";
    case LifecycleState::kStopping:
      return "stopping";
    }
    return "__NotSupported__";
  }

  //! The code of a reason; empty for one that has none.
  auto CodeOf(const SceneFailure::Reason reason) -> std::string_view
  {
    using Reason = SceneFailure::Reason;
    switch (reason) {
    case Reason::kSceneUnusable:
      return {};
    case Reason::kModelScene:
      return "player.model_scene";
    case Reason::kDependencyMissing:
      return "player.launch.dependency_missing";
    case Reason::kContentMissing:
      return "player.launch.content_missing";
    case Reason::kContentRefused:
      return "player.launch.content_refused";
    case Reason::kSourceKeyConflict:
      return "player.launch.source_key_conflict";
    case Reason::kContentUnreadable:
      return "player.launch.content_unreadable";
    case Reason::kMountFailed:
      return "player.launch.mount_failed";
    }
    return "__NotSupported__";
  }

} // namespace

auto LifecycleData(const LifecycleState state, const std::string_view scene)
  -> json
{
  auto data = json { { "state", NameOf(state) } };
  if (!scene.empty()) {
    data["scene"] = scene;
  }
  return data;
}

auto OutcomeData(const PlaySession& session) -> json
{
  if (const auto& failure = session.Failure()) {
    return SceneFailedData(session.ScenePath(), *failure);
  }
  CHECK_NOTNULL_F(session.Scene().get(), "the session has no outcome");
  const auto camera = session.Scene()->ActiveCamera();
  return SceneLoadedData(session.ScenePath(),
    camera ? camera->GetName() : std::string {}, session.Issues());
}

auto SceneLoadedData(const std::string_view scene,
  const std::string_view camera,
  const std::span<const instantiation::SceneInstantiationIssue> issues) -> json
{
  auto outcome = json {
    { "state", "scene_loaded" },
    { "scene", scene },
    { "camera", camera },
  };
  AddIssues(outcome, issues);
  return outcome;
}

auto SceneFailedData(const std::string_view scene, const SceneFailure& failure)
  -> json
{
  auto outcome = json {
    { "state", "scene_failed" },
    { "scene", scene },
    { "message", failure.message },
  };
  if (const auto code = CodeOf(failure.reason); !code.empty()) {
    outcome["code"] = code;
  }
  if (const auto* unmet = std::get_if<UnmetRequirements>(&failure.details)) {
    outcome["refusal"] = ToJson(*unmet);
  }
  if (const auto* conflict = std::get_if<SourceKeyConflict>(&failure.details)) {
    outcome["refusal"] = ToJson(*conflict);
  }
  AddIssues(outcome, failure.issues);
  return outcome;
}

auto PlayAnswerSchema() -> json
{
  const auto protocol = json::parse(kPlayerProtocolSchema);
  const auto& all = protocol.at("definitions");
  auto used = json::object();
  for (const auto* const name : {
         "scene_loaded",
         "scene_failed",
         "failure_code",
         "refusal",
         "failed_requirement",
         "issue",
       }) {
    used[name] = all.at(name);
  }
  auto& failed = used["scene_failed"];
  failed["properties"].erase("message");
  failed["required"] = { "state", "scene" };
  auto schema = all.at("outcome");
  schema["definitions"] = std::move(used);
  return schema;
}

auto DiagnosticData(const scripting::ScriptDiagnostic& diagnostic) -> json
{
  return json::parse(scripting::ToJson(diagnostic));
}

auto StatsData(const std::uint32_t fps) -> json
{
  return json { { "fps", fps } };
}

auto GpuWorkData(const vortex::GpuWorkSummary& summary) -> json
{
  auto views = json::array();
  for (const auto& view : summary.views) {
    views.push_back(json {
      { "view_id", view.view_id },
      { "name", view.name },
      { "time", ToJson(view.time) },
      { "groups", ToJson(view.groups) },
    });
  }
  return json {
    { "schema_version", vortex::GpuWorkSummary::kSchemaVersion },
    { "revision", summary.revision },
    { "last_frame", summary.last_frame.get() },
    { "window_ms", summary.window_ms },
    { "valid_frames", summary.valid_frames.get() },
    { "invalid_frames", summary.invalid_frames.get() },
    { "frame_gpu", ToJson(summary.frame_gpu) },
    { "idle", ToJson(summary.idle) },
    { "views", std::move(views) },
    { "frame_work", ToJson(summary.frame_work) },
    { "frame_work_time", ToJson(summary.frame_work_time) },
    { "frame_gpu_history_ms", summary.frame_gpu_history_ms },
  };
}

} // namespace oxygen::player
