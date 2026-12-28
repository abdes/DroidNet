//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/ScriptImportRequestBuilder.cpp

#include <filesystem>
#include <string>
#include <type_traits>
#include <vector>

#include <Oxygen/Cooker/Import/ImportCodes.h>
#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/Import/ImportOptions.h>
#include <Oxygen/Cooker/Import/ImportRequest.h>
#include <Oxygen/Cooker/Import/ImportRequestCodes.h>
#include <Oxygen/Cooker/Import/ScriptImportRequestBuilder.h>
#include <Oxygen/Cooker/Import/ScriptImportSettings.h>
#include <Oxygen/Cooker/test/Support/Diagnostics.h>
#include <Oxygen/Core/Meta/Scripting/ScriptCompileMode.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::content::import::ImportDiagnostic;
namespace request_codes = oxygen::content::import::request_codes;
using oxygen::cooker::test::DiagnosticSummary;
using oxygen::cooker::test::HasDiagnostic;

using oxygen::content::import::ScriptAssetImportSettings;
using oxygen::content::import::ScriptingImportKind;
using oxygen::content::import::ScriptingSidecarImportSettings;
using oxygen::content::import::ScriptStorageMode;
using oxygen::content::import::internal::BuildScriptAssetRequest;
using oxygen::content::import::internal::BuildScriptingSidecarRequest;
using oxygen::core::meta::scripting::ScriptCompileMode;

static_assert(std::is_same_v<
  decltype(oxygen::content::import::ImportOptions {}.scripting.compile_mode),
  ScriptCompileMode>);

auto MakeAbsoluteCookedRoot() -> std::string
{
  auto cooked_root
    = std::filesystem::temp_directory_path() / "oxygen_script_import_test";
  return cooked_root.string();
}

auto MakeValidScriptAssetSettings() -> ScriptAssetImportSettings
{
  ScriptAssetImportSettings settings {};
  settings.source_path = "scripts/player_controller.lua";
  settings.cooked_root = MakeAbsoluteCookedRoot();
  settings.job_name = "script-asset";
  settings.compile_scripts = true;
  settings.script_storage = "embedded";
  return settings;
}

auto MakeValidSidecarSettings() -> ScriptingSidecarImportSettings
{
  ScriptingSidecarImportSettings settings {};
  settings.source_path = "scripts/scene_scripting_sidecar.yaml";
  settings.cooked_root = MakeAbsoluteCookedRoot();
  settings.job_name = "scene-sidecar";
  settings.target_scene_virtual_path = "/Cooked/Scenes/TestScene.oscene";
  return settings;
}

auto MakeInlineSidecarSettings() -> ScriptingSidecarImportSettings
{
  auto settings = MakeValidSidecarSettings();
  settings.source_path.clear();
  settings.inline_bindings_json
    = R"({"bindings":[{"node_index":0,"slot_id":"00000000-0000-4000-8000-00000000000a","script_virtual_path":"/Scripts/test.oscript"}]})";
  return settings;
}

NOLINT_TEST(ScriptImportRequestBuilderTest, ScriptStorageModeToStringIsStable)
{
  using oxygen::content::import::to_string;
  EXPECT_EQ(to_string(ScriptStorageMode::kEmbedded), "Embedded");
  EXPECT_EQ(to_string(ScriptStorageMode::kExternal), "External");
}

//! An asset cooks into the mount its identity names.
NOLINT_TEST(ScriptImportRequestBuilderTest, OutputMountRootIsTheAssetsMount)
{
  auto request = oxygen::content::import::ImportRequest {};
  request.asset_virtual_path = "/Content/Models/Ship.glb";

  EXPECT_EQ(request.OutputIdentity(), "/Content/Models/Ship.glb");
  EXPECT_EQ(request.OutputMountRoot(), "/Content");
}

//! A scripting sidecar cooks into the mount of the scene it targets.
NOLINT_TEST(
  ScriptImportRequestBuilderTest, OutputMountRootIsTheSidecarTargetsMount)
{
  auto settings = MakeValidSidecarSettings();
  settings.target_scene_virtual_path = "/Game/Scenes/TestScene.oscene";
  auto errors = std::vector<ImportDiagnostic> {};

  const auto request = BuildScriptingSidecarRequest(settings, errors);

  ASSERT_HAS_VALUE(request) << DiagnosticSummary(errors);
  EXPECT_EQ(request->OutputIdentity(), "/Game/Scenes/TestScene.oscene");
  EXPECT_EQ(request->OutputMountRoot(), "/Game");
}

//! Scripts are compiled to run fast, unless the settings ask for debugging.
NOLINT_TEST(
  ScriptImportRequestBuilderTest, ScriptsAreOptimizedUnlessToldOtherwise)
{
  auto settings = MakeValidScriptAssetSettings();
  std::vector<ImportDiagnostic> errors;

  const auto by_default = BuildScriptAssetRequest(settings, errors);
  settings.compile_mode = "debug";
  const auto debug = BuildScriptAssetRequest(settings, errors);

  ASSERT_HAS_VALUE(by_default) << DiagnosticSummary(errors);
  EXPECT_EQ(
    by_default->options.scripting.compile_mode, ScriptCompileMode::kOptimized);
  ASSERT_HAS_VALUE(debug) << DiagnosticSummary(errors);
  EXPECT_EQ(debug->options.scripting.compile_mode, ScriptCompileMode::kDebug);
}

NOLINT_TEST(ScriptImportRequestBuilderTest, BuildScriptAssetRequestValidInput)
{
  auto settings = MakeValidScriptAssetSettings();
  std::vector<ImportDiagnostic> errors;

  const auto request = BuildScriptAssetRequest(settings, errors);

  ASSERT_HAS_VALUE(request) << "Expected request to be present";
  EXPECT_TRUE(errors.empty());
  EXPECT_EQ(
    request->options.scripting.import_kind, ScriptingImportKind::kScriptAsset);
  EXPECT_TRUE(request->options.scripting.compile_scripts);
  EXPECT_EQ(
    request->options.scripting.compile_mode, ScriptCompileMode::kOptimized);
  EXPECT_EQ(
    request->options.scripting.script_storage, ScriptStorageMode::kEmbedded);
  ASSERT_HAS_VALUE(request->cooked_root)
    << "Expected cooked root to be present";
  EXPECT_TRUE(request->cooked_root->is_absolute());
}

//! Compiled scripts may record their source path for development reload.
NOLINT_TEST(ScriptImportRequestBuilderTest,
  BuildScriptAssetRequestAcceptsCompileWithExternalStorage)
{
  auto settings = MakeValidScriptAssetSettings();
  settings.script_storage = "external";
  const auto authoring_root
    = std::filesystem::temp_directory_path() / "script_authoring";
  settings.source_path = (authoring_root / "scripts" / "main.lua").string();
  std::vector<ImportDiagnostic> errors;

  const auto request = BuildScriptAssetRequest(settings, errors);

  ASSERT_HAS_VALUE(request) << DiagnosticSummary(errors);
  EXPECT_TRUE(request->options.scripting.compile_scripts);
  EXPECT_EQ(
    request->options.scripting.script_storage, ScriptStorageMode::kExternal);
}

NOLINT_TEST(ScriptImportRequestBuilderTest,
  BuildScriptAssetRequestRejectsInvalidCompileMode)
{
  auto settings = MakeValidScriptAssetSettings();
  settings.compile_mode = "shipping";
  std::vector<ImportDiagnostic> errors;

  const auto request = BuildScriptAssetRequest(settings, errors);

  EXPECT_FALSE(request.has_value());
  EXPECT_THAT(errors, HasDiagnostic(request_codes::kOptionInvalid));
}

NOLINT_TEST(ScriptImportRequestBuilderTest,
  BuildScriptingSidecarRequestRejectsMissingTargetSceneVirtualPath)
{
  auto settings = MakeValidSidecarSettings();
  settings.target_scene_virtual_path.clear();
  std::vector<ImportDiagnostic> errors;

  const auto request = BuildScriptingSidecarRequest(settings, errors);

  EXPECT_FALSE(request.has_value());
  EXPECT_THAT(errors, HasDiagnostic(request_codes::kTargetSceneMissing));
}

NOLINT_TEST(ScriptImportRequestBuilderTest,
  BuildScriptingSidecarRequestRejectsNonCanonicalVirtualPath)
{
  auto settings = MakeValidSidecarSettings();
  settings.target_scene_virtual_path = "/Cooked/Scenes/./TestScene.oscene";
  std::vector<ImportDiagnostic> errors;

  const auto request = BuildScriptingSidecarRequest(settings, errors);

  EXPECT_FALSE(request.has_value());
  EXPECT_THAT(errors, HasDiagnostic(request_codes::kTargetSceneNotCanonical));
}

NOLINT_TEST(
  ScriptImportRequestBuilderTest, BuildScriptingSidecarRequestValidInput)
{
  auto settings = MakeValidSidecarSettings();
  std::vector<ImportDiagnostic> errors;

  const auto request = BuildScriptingSidecarRequest(settings, errors);

  ASSERT_HAS_VALUE(request) << "Expected request to be present";
  EXPECT_TRUE(errors.empty());
  EXPECT_EQ(request->options.scripting.import_kind,
    ScriptingImportKind::kScriptingSidecar);
  EXPECT_EQ(request->options.scripting.target_scene_virtual_path,
    settings.target_scene_virtual_path);
  ASSERT_HAS_VALUE(request->cooked_root)
    << "Expected cooked root to be present";
  EXPECT_TRUE(request->cooked_root->is_absolute());
}

NOLINT_TEST(
  ScriptImportRequestBuilderTest, BuildScriptingSidecarRequestValidInlineInput)
{
  auto settings = MakeInlineSidecarSettings();
  std::vector<ImportDiagnostic> errors;

  const auto request = BuildScriptingSidecarRequest(settings, errors);

  ASSERT_HAS_VALUE(request) << "Expected request to be present";
  EXPECT_TRUE(errors.empty());
  EXPECT_EQ(request->options.scripting.import_kind,
    ScriptingImportKind::kScriptingSidecar);
  EXPECT_EQ(request->options.scripting.target_scene_virtual_path,
    settings.target_scene_virtual_path);
  EXPECT_THAT(request->options.scripting.inline_bindings_json,
    ::testing::HasSubstr("\"bindings\""));
  EXPECT_THAT(request->options.scripting.inline_bindings_json,
    ::testing::HasSubstr("script_virtual_path"));
  ASSERT_HAS_VALUE(request->cooked_root)
    << "Expected cooked root to be present";
  EXPECT_TRUE(request->cooked_root->is_absolute());
}

NOLINT_TEST(ScriptImportRequestBuilderTest,
  BuildScriptingSidecarRequestAcceptsInlineBindingsArrayPayload)
{
  auto settings = MakeValidSidecarSettings();
  settings.source_path.clear();
  settings.inline_bindings_json
    = R"([{"node_index":0,"slot_id":"00000000-0000-4000-8000-00000000000a","script_virtual_path":"/Scripts/test.oscript"}])";
  std::vector<ImportDiagnostic> errors;

  const auto request = BuildScriptingSidecarRequest(settings, errors);

  ASSERT_HAS_VALUE(request) << "Expected request to be present";
  EXPECT_TRUE(errors.empty());
  EXPECT_THAT(request->options.scripting.inline_bindings_json,
    ::testing::HasSubstr("\"bindings\""));
}

NOLINT_TEST(ScriptImportRequestBuilderTest,
  BuildScriptingSidecarRequestRejectsBothSourceAndInlineBindings)
{
  auto settings = MakeInlineSidecarSettings();
  settings.source_path = "scripts/scene_scripting_sidecar.yaml";
  std::vector<ImportDiagnostic> errors;

  const auto request = BuildScriptingSidecarRequest(settings, errors);

  EXPECT_FALSE(request.has_value());
  EXPECT_THAT(errors, HasDiagnostic(request_codes::kSourceConflict));
}

NOLINT_TEST(ScriptImportRequestBuilderTest,
  BuildScriptingSidecarRequestRejectsMissingSourceAndInlineBindings)
{
  auto settings = MakeValidSidecarSettings();
  settings.source_path.clear();
  settings.inline_bindings_json.clear();
  std::vector<ImportDiagnostic> errors;

  const auto request = BuildScriptingSidecarRequest(settings, errors);

  EXPECT_FALSE(request.has_value());
  EXPECT_THAT(errors, HasDiagnostic(request_codes::kSourceConflict));
}

NOLINT_TEST(ScriptImportRequestBuilderTest,
  BuildScriptingSidecarRequestRejectsInvalidInlineBindingsJson)
{
  auto settings = MakeValidSidecarSettings();
  settings.source_path.clear();
  settings.inline_bindings_json = "{ invalid }";
  std::vector<ImportDiagnostic> errors;

  const auto request = BuildScriptingSidecarRequest(settings, errors);

  EXPECT_FALSE(request.has_value());
  EXPECT_THAT(errors,
    HasDiagnostic(
      oxygen::content::import::import_codes::kScriptSidecarParseFailed));
}

//! The builder refuses a payload the import would refuse, at the same place.
NOLINT_TEST(ScriptImportRequestBuilderTest,
  BuildScriptingSidecarRequestRejectsInvalidInlineRow)
{
  auto settings = MakeValidSidecarSettings();
  settings.source_path.clear();
  settings.inline_bindings_json
    = R"([{"node_index":0,"slot_id":"nil","script_virtual_path":"/Scripts/test.oscript"}])";
  std::vector<ImportDiagnostic> errors;

  const auto request = BuildScriptingSidecarRequest(settings, errors);

  EXPECT_FALSE(request.has_value());
  EXPECT_THAT(errors,
    HasDiagnostic(
      oxygen::content::import::import_codes::kScriptSidecarSlotIdInvalid));
  ASSERT_EQ(errors.size(), 1U);
  EXPECT_EQ(errors.front().json_pointer, "/bindings/0/slot_id");
}

} // namespace
