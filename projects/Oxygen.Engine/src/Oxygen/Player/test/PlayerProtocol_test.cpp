//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <exception>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <nlohmann/json-schema.hpp>
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Content/DependencyRequirementError.h>
#include <Oxygen/Content/SourceKeyConflictError.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/SceneIds.h>
#include <Oxygen/Data/SourceKey.h>
#include <Oxygen/Data/StableId.h>
#include <Oxygen/Player/Protocol/PlayerProtocol.h>
#include <Oxygen/Player/SceneFailure.h>
#include <Oxygen/Player/test/PlayerProtocol_schema.h>
#include <Oxygen/SceneInstantiation/SceneInstantiation.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Diagnostics/GpuWorkSummary.h>

namespace {

using nlohmann::json;
using oxygen::player::DiagnosticData;
using oxygen::player::GpuWorkData;
using oxygen::player::kStatsTopic;
using oxygen::player::LifecycleData;
using oxygen::player::LifecycleState;
using oxygen::player::MountFailure;
using oxygen::player::SceneFailedData;
using oxygen::player::SceneFailure;
using oxygen::player::SceneLoadedData;
using oxygen::player::StatsData;

//! Expects `data` to be what the schema says about `topic`, and returns it.
auto CheckEvent(const std::string_view topic, json data) -> json
{
  auto validator = nlohmann::json_schema::json_validator {};
  validator.set_root_schema(
    json::parse(oxygen::player::testing::kPlayerProtocolSchema));
  const auto event = json { { "topic", topic }, { "data", data } };
  try {
    static_cast<void>(validator.validate(event));
  } catch (const std::exception& violation) {
    ADD_FAILURE() << event.dump() << "\n" << violation.what();
  }
  return data;
}

auto Outcome(const SceneFailure& failure) -> json
{
  return CheckEvent("lifecycle", SceneFailedData("/Scenes/A.oscene", failure));
}

NOLINT_TEST(PlayerProtocolTest, ASessionStartsPausesAndEnds)
{
  const auto states = std::vector<std::pair<LifecycleState, std::string_view>> {
    { LifecycleState::kSessionStarted, "session_started" },
    { LifecycleState::kPaused, "paused" },
    { LifecycleState::kResumed, "resumed" },
    { LifecycleState::kSessionEnded, "session_ended" },
  };
  for (const auto& [state, name] : states) {
    const auto event
      = CheckEvent("lifecycle", LifecycleData(state, "/Scenes/A.oscene"));

    EXPECT_EQ(event["state"].get<std::string>(), name);
    EXPECT_EQ(event["scene"], "/Scenes/A.oscene");
  }
}

//! The end of the program is about no session.
NOLINT_TEST(PlayerProtocolTest, TheEndOfTheProgramNamesNoScene)
{
  const auto event
    = CheckEvent("lifecycle", LifecycleData(LifecycleState::kStopping));

  EXPECT_EQ(event["state"], "stopping");
  EXPECT_FALSE(event.contains("scene"));
}

NOLINT_TEST(PlayerProtocolTest, ASceneThatPlaysNamesItsCamera)
{
  const auto event
    = CheckEvent("lifecycle", SceneLoadedData("/Scenes/A.oscene", "Quay", {}));

  EXPECT_EQ(event["state"], "scene_loaded");
  EXPECT_EQ(event["scene"], "/Scenes/A.oscene");
  EXPECT_EQ(event["camera"], "Quay");
  EXPECT_FALSE(event.contains("issues"));
}

//! An issue says where in the scene it is, when it is about a node.
NOLINT_TEST(PlayerProtocolTest, IssuesAreListedWithTheirPlace)
{
  namespace issue_codes = oxygen::instantiation::issue_codes;
  const auto scene
    = oxygen::data::AssetKey::FromVirtualPath("/Scenes/A.oscene");
  const auto bulb = oxygen::data::NodeId::FromStableIdentity("/test/Bulb");
  const auto issues
    = std::vector<oxygen::instantiation::SceneInstantiationIssue> {
        {
          .code = std::string(issue_codes::kChangeUnresolved),
          .scene = scene,
          .node_index = 3U,
          .node_path = { bulb },
          .message = "unresolved change",
        },
        {
          .code = std::string(issue_codes::kStartingCameraMissing),
          .scene = scene,
          .node_index = std::nullopt,
          .node_path = {},
          .message = "no starting camera",
        },
      };

  const auto played = CheckEvent(
    "lifecycle", SceneLoadedData("/Scenes/A.oscene", "Quay", issues));
  const auto failed = Outcome({ .message = "no camera", .issues = issues });

  EXPECT_EQ(played["issues"], failed["issues"]);
  ASSERT_EQ(failed["issues"].size(), 2U);
  EXPECT_EQ(failed["issues"][0]["code"].get<std::string>(),
    issue_codes::kChangeUnresolved);
  EXPECT_EQ(failed["issues"][0]["node_index"], 3);
  EXPECT_EQ(failed["issues"][0]["node_path"][0], oxygen::data::to_string(bulb));
  EXPECT_FALSE(failed["issues"][1].contains("node_index"));
  EXPECT_FALSE(failed["issues"][1].contains("node_path"));
}

NOLINT_TEST(PlayerProtocolTest, AFailureSaysWhyInWords)
{
  const auto event = Outcome({ .message = "there is no such scene" });

  EXPECT_EQ(event["state"], "scene_failed");
  EXPECT_EQ(event["message"], "there is no such scene");
  EXPECT_FALSE(event.contains("code"));
  EXPECT_FALSE(event.contains("refusal"));
}

NOLINT_TEST(PlayerProtocolTest, AModelIsRefusedWithACode)
{
  const auto event = Outcome({
    .reason = SceneFailure::Reason::kModelScene,
    .message = "the scene is a model",
  });

  EXPECT_EQ(event["code"], "player.model_scene");
}

//! A pak whose requirements fail names each one in the refusal.
NOLINT_TEST(PlayerProtocolTest, UnmetRequirementsAreListedInTheRefusal)
{
  const auto material
    = oxygen::data::AssetKey::FromVirtualPath("/Engine/Default.omat");
  const auto texture
    = oxygen::data::TextureKeyFromVirtualPath("/Engine/Meter.otex");
  const auto error = std::make_exception_ptr(
    oxygen::content::DependencyRequirementError("Content.pak",
      {
        {
          .mount = "Engine",
          .requirement = { .kind = oxygen::data::KeyReferenceKind::kAsset,
            .key = material,
            .type = oxygen::data::AssetType::kMaterial, },
          .failure = oxygen::content::RequirementFailure::kTypeMismatch,
          .found_type = oxygen::data::AssetType::kGeometry,
          .found_mount = {},
        },
        {
          .mount = "Engine",
          .requirement = { .kind = oxygen::data::KeyReferenceKind::kTexture,
            .key = texture,
            .type = oxygen::data::AssetType::kUnknown, },
          .failure = oxygen::content::RequirementFailure::kMissing,
          .found_type = std::nullopt,
          .found_mount = {},
        },
      }));

  const auto event = Outcome(MountFailure(error));

  EXPECT_EQ(event["code"], "player.launch.dependency_missing");
  EXPECT_EQ(event["refusal"]["source"], "Content.pak");
  const auto& requirements = event["refusal"]["requirements"];
  ASSERT_EQ(requirements.size(), 2U);
  EXPECT_EQ(requirements[0]["kind"], "asset");
  EXPECT_EQ(requirements[0]["key"], oxygen::data::to_string(material));
  EXPECT_EQ(requirements[0]["failure"], "type_mismatch");
  EXPECT_EQ(requirements[0]["found_type"],
    oxygen::data::to_string(oxygen::data::AssetType::kGeometry));
  EXPECT_EQ(requirements[1]["kind"], "texture");
  EXPECT_EQ(requirements[1]["failure"], "missing");
  EXPECT_FALSE(requirements[1].contains("type"));
}

//! A source whose SourceKey is taken names both sources in the refusal.
NOLINT_TEST(PlayerProtocolTest, SourceKeyConflictNamesBothSources)
{
  const auto error
    = std::make_exception_ptr(oxygen::content::SourceKeyConflictError(
      oxygen::data::SourceKey {}, "B.pak", "A.pak"));

  const auto event = Outcome(MountFailure(error));

  EXPECT_EQ(event["code"], "player.launch.source_key_conflict");
  EXPECT_EQ(event["refusal"]["source"], "B.pak");
  EXPECT_EQ(event["refusal"]["existing_source"], "A.pak");
}

//! Every other mount failure has its own code and no refusal.
NOLINT_TEST(PlayerProtocolTest, EveryMountFailureHasACode)
{
  using oxygen::data::CookedDefect;
  using oxygen::data::CookedFormatError;
  const auto cases
    = std::vector<std::pair<std::exception_ptr, std::string_view>> {
        {
          std::make_exception_ptr(
            CookedFormatError(CookedDefect::kAbsent, "gone")),
          "player.launch.content_missing",
        },
        {
          std::make_exception_ptr(
            CookedFormatError(CookedDefect::kDigestMismatch, "corrupt")),
          "player.launch.content_refused",
        },
        {
          std::make_exception_ptr(std::system_error(
            std::make_error_code(std::errc::permission_denied), "denied")),
          "player.launch.content_unreadable",
        },
        {
          std::make_exception_ptr(std::runtime_error("other")),
          "player.launch.mount_failed",
        },
      };

  for (const auto& [error, code] : cases) {
    const auto event = Outcome(MountFailure(error));
    EXPECT_EQ(event["code"].get<std::string>(), code);
    EXPECT_FALSE(event.contains("refusal"));
  }
}

//! A program that only knows the answer to "play" can check it, also when the
//! scene has failed. The message is not in it: the error has it.
NOLINT_TEST(PlayerProtocolTest, TheSchemaOfTheAnswerToPlayStandsAlone)
{
  auto validator = nlohmann::json_schema::json_validator {};
  validator.set_root_schema(oxygen::player::PlayAnswerSchema());
  const auto conflict = MountFailure(
    std::make_exception_ptr(oxygen::content::SourceKeyConflictError(
      oxygen::data::SourceKey {}, "B.pak", "A.pak")));
  auto failed = SceneFailedData("/Scenes/A.oscene", conflict);

  NOLINT_EXPECT_THROW(
    static_cast<void>(validator.validate(failed)), std::exception);
  failed.erase("message");
  NOLINT_EXPECT_NO_THROW(static_cast<void>(validator.validate(failed)));
  NOLINT_EXPECT_NO_THROW(static_cast<void>(
    validator.validate(SceneLoadedData("/Scenes/A.oscene", "Quay", {}))));
  NOLINT_EXPECT_THROW(static_cast<void>(validator.validate(
                        LifecycleData(LifecycleState::kStopping))),
    std::exception);
}

NOLINT_TEST(PlayerProtocolTest, DiagnosticEventsCarryTheDiagnosticJson)
{
  const auto diagnostic = oxygen::scripting::ScriptDiagnostic {
    .severity = oxygen::scripting::DiagnosticSeverity::kError,
    .code = oxygen::scripting::DiagnosticCode::kCompileError,
    .message = "unexpected symbol",
    .labels = {},
    .notes = {},
    .help = std::nullopt,
    .slot = oxygen::scripting::SlotContext { .node = "Cube",
      .slot_index = 0U,
      .hook = "compile", },
  };

  const auto data = CheckEvent("diagnostic", DiagnosticData(diagnostic));

  EXPECT_EQ(data["message"], "unexpected symbol");
}

NOLINT_TEST(PlayerProtocolTest, StatsEventsCarryWholeFramesPerSecond)
{
  const auto out = CheckEvent(kStatsTopic, StatsData(60U));

  EXPECT_EQ(out["fps"], 60);
}

NOLINT_TEST(PlayerProtocolTest, GpuWorkEventsMirrorTheSummary)
{
  using oxygen::vortex::GpuWorkBucket;
  auto summary = oxygen::vortex::GpuWorkSummary {};
  summary.revision = 7U;
  summary.window_ms = 500.0F;
  summary.valid_frames = oxygen::frame::Count { 30U };
  summary.frame_gpu = { .avg_ms = 6.0F, .max_ms = 8.0F };
  summary.views.push_back({
    .view_id = 2U,
    .name = "MainView",
    .time = { .avg_ms = 5.0F, .max_ms = 7.0F },
    .groups = { {
      .bucket = GpuWorkBucket::kBasePass,
      .time = { .avg_ms = 2.0F, .max_ms = 3.0F },
      .items = { { .id = "base_pass.opaque",
        .name = "Opaque",
        .time = { .avg_ms = 2.0F, .max_ms = 3.0F }, }, },
    }, },
  });
  summary.frame_work.push_back({
    .bucket = GpuWorkBucket::kBackground,
    .time = { .avg_ms = 1.0F, .max_ms = 1.0F },
    .items = {},
  });
  summary.frame_gpu_history_ms = { 5.0F, 6.0F };

  const auto out = CheckEvent("gpu_work", GpuWorkData(summary));

  EXPECT_EQ(
    out["schema_version"], oxygen::vortex::GpuWorkSummary::kSchemaVersion);
  EXPECT_EQ(out["revision"], 7);
  EXPECT_EQ(out["views"][0]["groups"][0]["bucket"], "base_pass");
  EXPECT_EQ(out["frame_work"][0]["bucket"], "background");
  EXPECT_EQ(out["frame_gpu_history_ms"].size(), 2U);
}

} // namespace
