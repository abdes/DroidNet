//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/Pipelines/ScriptingSidecarImportPipeline.cpp
// (validation of overrides against script declarations, asset and node
// parameters, and the scene references they contribute).

#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ScriptImportTestSupport.h"
#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Cooker/Import/ImportCodes.h>
#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/Import/ImportReport.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/PakFormat.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::content::import::test {

namespace {

  using data::pak::scripting::ScriptParamType;

  class ScriptingSidecarDeclarationsTest : public ScriptingImportTestBase {
  protected:
    //! Cooks the test scene and a script declaring `params_body`.
    [[nodiscard]] auto CookWithDeclaration(
      const std::filesystem::path& cooked_root,
      const std::string_view params_body) -> SceneAndScript
    {
      const auto source = std::string("local Script = oxygen.script {\n"
                                      "  params = {\n")
        + std::string(params_body) + "\n  },\n}\nreturn Script\n";
      return CookSceneWithScript({
        .cooked_root = cooked_root,
        .script_text = source,
        .script_file_name = "declared.luau",
      });
    }

    //! Applies a one-binding sidecar whose params are `params_json`.
    [[nodiscard]] auto ApplySidecar(const std::filesystem::path& cooked_root,
      const AssetRef& scene, const AssetRef& script,
      const std::string_view params_json) -> ImportReport
    {
      const auto sidecar = cooked_root / "input" / "declared.json";
      WriteText(sidecar,
        MakeSidecarPayload(SidecarBindingSpec {
          .node_index = 0,
          .slot_id = std::string(kMainSlotId),
          .script_virtual_path
          = SpellReference(scene.virtual_path, script.virtual_path),
          .execution_order = std::nullopt,
          .params = nlohmann::json::parse(params_json),
        }));
      return Submit(MakeSidecarRequest({
        .source_path = sidecar,
        .cooked_root = cooked_root,
        .scene_virtual_path = scene.virtual_path,
      }));
    }

    [[nodiscard]] static auto FindDiagnostic(const ImportReport& report,
      const std::string_view code) -> std::optional<ImportDiagnostic>
    {
      const auto it
        = std::ranges::find(report.diagnostics, code, &ImportDiagnostic::code);
      if (it == report.diagnostics.end()) {
        return std::nullopt;
      }
      return *it;
    }

    [[nodiscard]] static auto HasAssetReference(
      const data::AssetReferences& references, const data::AssetKey& key,
      const AssetType type) -> bool
    {
      return std::ranges::any_of(references.Keys(),
        [&key, type](const data::KeyReference& reference) -> bool {
          return reference.kind == data::KeyReferenceKind::kAsset
            && reference.key == key && reference.expected_type == type;
        });
    }

    [[nodiscard]] auto SceneReferences(const std::filesystem::path& cooked_root,
      const data::AssetKey& scene) -> data::AssetReferences
    {
      const auto inspection = LoadInspection(cooked_root);
      const auto* const entry = inspection.FindAsset(scene);
      EXPECT_NE(entry, nullptr);
      return entry == nullptr ? data::AssetReferences {} : entry->references;
    }
  };

  //! An override of a parameter the script does not declare fails at its key.
  NOLINT_TEST_F(ScriptingSidecarDeclarationsTest, UndeclaredOverrideIsRejected)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "sidecar_undeclared";
    const auto cooked
      = CookWithDeclaration(cooked_root, "    speed = oxygen.param.float {},");
    ASSERT_HAS_VALUE(cooked.scene);
    ASSERT_HAS_VALUE(cooked.script);

    const auto report = ApplySidecar(cooked_root, *cooked.scene, *cooked.script,
      R"([ { "key": "spead", "type": "float", "value": 1.0 } ])");

    EXPECT_FALSE(report.success);
    const auto diagnostic
      = FindDiagnostic(report, import_codes::kScriptSidecarParamUndeclared);
    ASSERT_HAS_VALUE(diagnostic);
    EXPECT_EQ(diagnostic->json_pointer, "/bindings/0/params/0/key");
  }

  //! A state belongs to one script of a node: two that declare the same one
  //! cannot be on it, and can be on two nodes.
  NOLINT_TEST_F(ScriptingSidecarDeclarationsTest, StateBelongsToOneScript)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "sidecar_state";
    const auto cooked = CookSceneWithScript({
      .cooked_root = cooked_root,
      .script_text = "local Script = oxygen.script {\n"
                     "  state = { health = oxygen.param.float {} },\n"
                     "}\nreturn Script\n",
      .script_file_name = "declared.luau",
    });
    ASSERT_HAS_VALUE(cooked.scene);
    ASSERT_HAS_VALUE(cooked.script);
    const auto binding = [&](const std::string_view slot) -> auto {
      return SidecarBindingSpec {
        .node_index = 0,
        .slot_id = std::string(slot),
        .script_virtual_path = SpellReference(
          cooked.scene->virtual_path, cooked.script->virtual_path),
        .execution_order = std::nullopt,
        .params = nullptr,
      };
    };
    const auto sidecar = cooked_root / "input" / "state.json";
    WriteText(sidecar,
      MakeSidecarPayload(
        std::vector { binding(kMainSlotId), binding(kAuxSlotId) }));

    const auto report = Submit(MakeSidecarRequest({
      .source_path = sidecar,
      .cooked_root = cooked_root,
      .scene_virtual_path = cooked.scene->virtual_path,
    }));

    EXPECT_FALSE(report.success);
    const auto diagnostic = FindDiagnostic(report, "script.S0605");
    ASSERT_HAS_VALUE(diagnostic);
    EXPECT_NE(diagnostic->message.find("health"), std::string::npos);
  }

  //! An override whose type differs from the declaration fails at its type.
  NOLINT_TEST_F(ScriptingSidecarDeclarationsTest, TypeMismatchIsRejected)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "sidecar_type_mismatch";
    const auto cooked
      = CookWithDeclaration(cooked_root, "    speed = oxygen.param.float {},");
    ASSERT_HAS_VALUE(cooked.scene);
    ASSERT_HAS_VALUE(cooked.script);

    const auto report = ApplySidecar(cooked_root, *cooked.scene, *cooked.script,
      R"([ { "key": "speed", "type": "int32", "value": 3 } ])");

    EXPECT_FALSE(report.success);
    const auto diagnostic
      = FindDiagnostic(report, import_codes::kScriptSidecarParamTypeMismatch);
    ASSERT_HAS_VALUE(diagnostic);
    EXPECT_EQ(diagnostic->json_pointer, "/bindings/0/params/0/type");
  }

  //! A binding whose script's declarations cannot be read fails at the
  //! binding, rather than checking its values against no declarations.
  NOLINT_TEST_F(
    ScriptingSidecarDeclarationsTest, UnreadableDeclarationsAreRejected)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "sidecar_declarations_unreadable";
    const auto cooked
      = CookWithDeclaration(cooked_root, "    speed = oxygen.param.float {},");
    ASSERT_HAS_VALUE(cooked.scene);
    ASSERT_HAS_VALUE(cooked.script);
    TruncateScriptParameters(cooked_root, cooked.script->key);

    const auto report = ApplySidecar(cooked_root, *cooked.scene, *cooked.script,
      R"([ { "key": "speed", "type": "float", "value": 1.0 } ])");

    EXPECT_FALSE(report.success);
    const auto diagnostic = FindDiagnostic(
      report, import_codes::kScriptSidecarScriptDeclarationsUnreadable);
    ASSERT_HAS_VALUE(diagnostic);
    EXPECT_EQ(diagnostic->json_pointer, "/bindings/0/script_virtual_path");
  }

  //! A float value beyond the range of a float fails at its value.
  NOLINT_TEST_F(ScriptingSidecarDeclarationsTest, FloatOutOfRangeIsRejected)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "sidecar_float_out_of_range";
    const auto cooked = CookWithDeclaration(cooked_root,
      "    speed = oxygen.param.float {},\n"
      "    heading = oxygen.param.vec3 {},");
    ASSERT_HAS_VALUE(cooked.scene);
    ASSERT_HAS_VALUE(cooked.script);

    const auto scalar = ApplySidecar(cooked_root, *cooked.scene, *cooked.script,
      R"([ { "key": "speed", "type": "float", "value": 1e39 } ])");
    const auto vector = ApplySidecar(cooked_root, *cooked.scene, *cooked.script,
      R"([ { "key": "heading", "type": "vec3", "value": [ 0, -1e39, 0 ] } ])");

    EXPECT_FALSE(scalar.success);
    EXPECT_TRUE(HasDiagnosticCode(
      scalar.diagnostics, import_codes::kScriptSidecarParamInvalid));
    EXPECT_FALSE(vector.success);
    EXPECT_TRUE(HasDiagnosticCode(
      vector.diagnostics, import_codes::kScriptSidecarParamInvalid));
  }

  //! A node override cooks its scene node index; an index outside the scene
  //! fails at its value.
  NOLINT_TEST_F(ScriptingSidecarDeclarationsTest, NodeOverridesAreBounded)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "sidecar_node_param";
    const auto cooked
      = CookWithDeclaration(cooked_root, "    target = oxygen.param.node {},");
    ASSERT_HAS_VALUE(cooked.scene);
    ASSERT_HAS_VALUE(cooked.script);

    const auto rejected = ApplySidecar(cooked_root, *cooked.scene,
      *cooked.script,
      R"([ { "key": "target", "type": "node", "value": { "node": 1000000 } } ])");
    const auto accepted
      = ApplySidecar(cooked_root, *cooked.scene, *cooked.script,
        R"([ { "key": "target", "type": "node", "value": { "node": 0 } } ])");

    EXPECT_FALSE(rejected.success);
    const auto diagnostic = FindDiagnostic(
      rejected, import_codes::kScriptSidecarParamNodeOutOfRange);
    ASSERT_HAS_VALUE(diagnostic);
    EXPECT_EQ(diagnostic->json_pointer, "/bindings/0/params/0/value");

    ASSERT_TRUE(accepted.success);
    const auto state = ReadSceneScriptState(cooked_root, *cooked.scene);
    ASSERT_EQ(state.params.size(), 1U);
    EXPECT_EQ(state.params.front().type, ScriptParamType::kNode);
    EXPECT_EQ(state.params.front().value.as_node.node_index, 0U);
  }

  //! A node override with a path needs its node to be an instance root.
  NOLINT_TEST_F(ScriptingSidecarDeclarationsTest, NodePathRequiresInstanceRoot)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "sidecar_node_param_path";
    const auto cooked
      = CookWithDeclaration(cooked_root, "    target = oxygen.param.node {},");
    ASSERT_HAS_VALUE(cooked.scene);
    ASSERT_HAS_VALUE(cooked.script);

    const auto report = ApplySidecar(cooked_root, *cooked.scene, *cooked.script,
      R"([ { "key": "target", "type": "node", "value": {
        "node": 0, "path": [ "00000000-0000-4000-8000-0000000000c1" ] } } ])");

    EXPECT_FALSE(report.success);
    EXPECT_TRUE(HasDiagnosticCode(
      report.diagnostics, import_codes::kScriptSidecarInstanceRootInvalid));
  }

  //! An asset override cooks the asset key and kind and joins the scene's
  //! references; removing it removes the reference again.
  NOLINT_TEST_F(
    ScriptingSidecarDeclarationsTest, AssetOverridesJoinSceneReferences)
  {
    // Arrange
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "sidecar_asset_param";
    const auto cooked = CookWithDeclaration(
      cooked_root, "    orb = oxygen.param.asset { kind = \"material\" },");
    ASSERT_HAS_VALUE(cooked.scene);
    ASSERT_HAS_VALUE(cooked.script);
    const auto base_references
      = SceneReferences(cooked_root, cooked.scene->key);
    auto material = std::optional<AssetRef> {};
    for (const auto& entry : cooked.inspection.Assets()) {
      if (entry.type == AssetType::kMaterial
        && !HasAssetReference(
          base_references, entry.key, AssetType::kMaterial)) {
        material = AssetRef {
          .key = entry.key,
          .virtual_path = entry.virtual_path,
          .descriptor_relpath = DescriptorRelPath(cooked.inspection, entry.key),
          .references = entry.references,
          .type = AssetType::kMaterial,
        };
        break;
      }
    }
    ASSERT_HAS_VALUE(material) << "Expected a material the scene does not use";

    // Act
    const auto with_asset
      = ApplySidecar(cooked_root, *cooked.scene, *cooked.script,
        R"([ { "key": "orb", "type": "asset", "value": ")"
          + SpellReference(cooked.scene->virtual_path, material->virtual_path)
          + R"(" } ])");
    ASSERT_TRUE(with_asset.success);
    const auto state = ReadSceneScriptState(cooked_root, *cooked.scene);
    const auto references_with_asset
      = SceneReferences(cooked_root, cooked.scene->key);
    const auto without_asset
      = ApplySidecar(cooked_root, *cooked.scene, *cooked.script, "[]");

    // Assert
    ASSERT_EQ(state.params.size(), 1U);
    EXPECT_EQ(state.params.front().type, ScriptParamType::kAsset);
    EXPECT_EQ(state.params.front().value.as_asset.key, material->key);
    EXPECT_EQ(
      state.params.front().value.as_asset.asset_type, AssetType::kMaterial);
    EXPECT_TRUE(HasAssetReference(
      references_with_asset, material->key, AssetType::kMaterial));

    ASSERT_TRUE(without_asset.success);
    EXPECT_FALSE(
      HasAssetReference(SceneReferences(cooked_root, cooked.scene->key),
        material->key, AssetType::kMaterial));
  }

  //! An asset of another kind, or one that does not exist, fails at its value.
  NOLINT_TEST_F(ScriptingSidecarDeclarationsTest, InvalidAssetOverridesFail)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "sidecar_asset_kind";
    const auto cooked = CookWithDeclaration(
      cooked_root, "    orb = oxygen.param.asset { kind = \"material\" },");
    ASSERT_HAS_VALUE(cooked.scene);
    ASSERT_HAS_VALUE(cooked.script);
    const auto geometry
      = FindFirstAssetByType(cooked.inspection, AssetType::kGeometry);
    ASSERT_HAS_VALUE(geometry);

    const auto wrong_kind
      = ApplySidecar(cooked_root, *cooked.scene, *cooked.script,
        R"([ { "key": "orb", "type": "asset", "value": ")"
          + SpellReference(cooked.scene->virtual_path, geometry->virtual_path)
          + R"(" } ])");
    const auto missing = ApplySidecar(cooked_root, *cooked.scene,
      *cooked.script,
      R"([ { "key": "orb", "type": "asset", "value": "../Materials/none.omat" } ])");

    EXPECT_FALSE(wrong_kind.success);
    const auto kind_diagnostic = FindDiagnostic(
      wrong_kind, import_codes::kScriptSidecarParamAssetKindMismatch);
    ASSERT_HAS_VALUE(kind_diagnostic);
    EXPECT_EQ(kind_diagnostic->json_pointer, "/bindings/0/params/0/value");
    EXPECT_FALSE(missing.success);
    EXPECT_TRUE(
      FindDiagnostic(missing, import_codes::kScriptSidecarParamAssetUnresolved)
        .has_value());
  }

} // namespace

} // namespace oxygen::content::import::test
