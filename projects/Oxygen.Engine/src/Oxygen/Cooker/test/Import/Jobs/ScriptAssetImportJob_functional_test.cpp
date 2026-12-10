//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/Jobs/ScriptAssetImportJob.cpp,
// Import/Internal/Pipelines/ScriptAssetImportPipeline.cpp (the pair of
// script tables)

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "ScriptImportTestSupport.h"

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Cooker/Cooked/CookedContent.h>
#include <Oxygen/Cooker/Cooked/CookerStorage.h>
#include <Oxygen/Cooker/Import/AsyncImportService.h>
#include <Oxygen/Cooker/Import/ImportCodes.h>
#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/Import/ImportOptions.h>
#include <Oxygen/Cooker/Import/ImportProgress.h>
#include <Oxygen/Cooker/Import/ImportReport.h>
#include <Oxygen/Cooker/Import/ImportRequest.h>
#include <Oxygen/Cooker/test/Support/RefusingStorage.h>
#include <Oxygen/Cooker/testing/Descriptors.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/PakFormat.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Serio/ByteReader.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::content::import::test {

namespace {

  auto ReadScriptDescriptor(const std::filesystem::path& descriptor_path)
    -> data::pak::scripting::ScriptAssetDesc
  {
    using data::pak::scripting::ScriptAssetDesc;

    const auto bytes = ReadBytes(descriptor_path);
    return oxygen::serio::CopyAt<ScriptAssetDesc>(std::span { bytes })
      .value_or(ScriptAssetDesc {});
  }

  //! The external source path a cooked script descriptor records.
  auto ReadExternalSourcePath(const std::filesystem::path& descriptor_path)
    -> std::string
  {
    const auto bytes = ReadBytes(descriptor_path);
    return oxygen::cooker::testing::ReadDescriptorString(
      bytes, ReadScriptDescriptor(descriptor_path).external_source_path_offset);
  }

  template <typename T>
  auto ReadPackedRecords(const std::filesystem::path& path) -> std::vector<T>
  {
    static_assert(std::is_trivially_copyable_v<T>);
    auto bytes = ReadBytes(path);
    if (bytes.empty() || (bytes.size() % sizeof(T)) != 0U) {
      return {};
    }

    auto records = std::vector<T> {};
    records.resize(bytes.size() / sizeof(T));
    std::memcpy(records.data(), bytes.data(), bytes.size());
    return records;
  }

  class ScriptAssetImportJobTest : public ScriptingImportTestBase { };

  NOLINT_TEST_F(ScriptAssetImportJobTest,
    SubmitRejectionReturnsNulloptForInvalidAndShutdown)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "script_submit_rejection";

    auto invalid_callback_invoked = std::atomic<bool> { false };
    auto invalid_request = ImportRequest {};
    invalid_request.source_path = cooked_root / "input" / "unsupported.abc";
    invalid_request.cooked_root = cooked_root;

    const auto invalid_submit
      = Service().SubmitImport(std::move(invalid_request),
        [&invalid_callback_invoked](
          const auto /*job_id*/, const ImportReport& /*report*/) -> auto {
          invalid_callback_invoked.store(true, std::memory_order_release);
        });
    EXPECT_FALSE(invalid_submit.has_value());
    EXPECT_FALSE(invalid_callback_invoked.load(std::memory_order_acquire));

    Service().RequestShutdown();

    auto shutdown_callback_invoked = std::atomic<bool> { false };
    const auto shutdown_submit = Service().SubmitImport(
      MakeScriptRequest({
        .source_path = cooked_root / "input" / "shutdown.luau",
        .cooked_root = cooked_root,
        .storage = ScriptStorageMode::kExternal,
      }),
      [&shutdown_callback_invoked](
        const auto /*job_id*/, const ImportReport& /*report*/) -> auto {
        shutdown_callback_invoked.store(true, std::memory_order_release);
      });
    EXPECT_FALSE(shutdown_submit.has_value());
    EXPECT_FALSE(shutdown_callback_invoked.load(std::memory_order_acquire));
  }

  NOLINT_TEST_F(ScriptAssetImportJobTest,
    ScriptAssetCallbacksProvideProgressAndSingleCompletion)
  {
    constexpr auto kScriptSource = std::string_view { "return 17" };
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "script_callbacks_asset";
    const auto source_path = cooked_root / "input" / "callback_asset.luau";
    WriteText(source_path, kScriptSource);

    const auto capture = SubmitAndCaptureCallbacks(Service(),
      MakeScriptRequest({
        .source_path = source_path,
        .cooked_root = cooked_root,
        .storage = ScriptStorageMode::kExternal,
      }));
    ASSERT_HAS_VALUE(capture) << "Expected capture to be present";
    EXPECT_EQ(capture->completion_calls, 1U);
    EXPECT_TRUE(capture->report.success);
    EXPECT_TRUE(ContainsPhase(capture->phases, ImportPhase::kLoading));
    EXPECT_TRUE(ContainsPhase(capture->phases, ImportPhase::kWorking));
    EXPECT_TRUE(ContainsPhase(capture->phases, ImportPhase::kComplete));
  }

  NOLINT_TEST_F(ScriptAssetImportJobTest, ScriptAssetReportCountersArePopulated)
  {
    constexpr auto kScriptSource = std::string_view { "return 5" };
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "script_report_counters_asset";
    const auto source_path = cooked_root / "input" / "counter_asset.luau";
    WriteText(source_path, kScriptSource);

    const auto report = Submit(MakeScriptRequest({
      .source_path = source_path,
      .cooked_root = cooked_root,
      .storage = ScriptStorageMode::kExternal,
    }));
    ASSERT_TRUE(report.success);
    EXPECT_EQ(report.scripts_written, 1U);
    EXPECT_EQ(report.scripting_components_written, 0U);
    EXPECT_EQ(report.script_slots_written, 0U);
    EXPECT_EQ(report.script_params_written, 0U);
  }

  NOLINT_TEST_F(ScriptAssetImportJobTest,
    EmbeddedScriptImportWritesDescriptorAndScriptFiles)
  {
    using data::kNoResourceReference;
    using data::pak::scripting::ScriptAssetFlags;

    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "script_import_embedded_success";
    const auto source_path = cooked_root / "input" / "hello.luau";
    WriteText(source_path, "return 7");

    const auto report = Submit(MakeScriptRequest({
      .source_path = source_path,
      .cooked_root = cooked_root,
      .storage = ScriptStorageMode::kEmbedded,
    }));

    EXPECT_TRUE(report.success);

    const auto descriptor_path = CookedFile(cooked_root, "hello.oscript");
    EXPECT_TRUE(std::filesystem::exists(descriptor_path));

    const auto inspection = LoadInspection(cooked_root);

    const auto& scripts = inspection.ResourceTable(data::ResourceKind::kScript);
    EXPECT_FALSE(scripts.RowsStored().file.empty());
    EXPECT_FALSE(scripts.DataStored().file.empty());

    const auto assets = inspection.Assets();
    ASSERT_EQ(assets.size(), 1U);
    EXPECT_EQ(assets.front().type, AssetType::kScript);

    const auto desc = ReadScriptDescriptor(descriptor_path);
    EXPECT_NE(desc.source_resource_index, kNoResourceReference);
    EXPECT_EQ(desc.bytecode_resource_index, kNoResourceReference);
    EXPECT_EQ(desc.flags, ScriptAssetFlags::kNone);
  }

  NOLINT_TEST_F(ScriptAssetImportJobTest,
    ExternalScriptImportStoresExternalPathAndNoScriptFiles)
  {
    using data::kNoResourceReference;
    using data::pak::scripting::ScriptAssetFlags;

    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "script_import_external_success";
    const auto source_path = cooked_root.parent_path() / "scripts"
      / "script_import_external_success" / "external.lua";
    WriteText(source_path, "print('hello')");

    const auto report = Submit(MakeScriptRequest({
      .source_path = source_path,
      .cooked_root = cooked_root,
      .storage = ScriptStorageMode::kExternal,
    }));

    EXPECT_TRUE(report.success);

    const auto descriptor_path = CookedFile(cooked_root, "external.oscript");
    ASSERT_TRUE(std::filesystem::exists(descriptor_path));

    const auto inspection = LoadInspection(cooked_root);

    const auto& scripts = inspection.ResourceTable(data::ResourceKind::kScript);
    EXPECT_TRUE(scripts.RowsStored().file.empty());
    EXPECT_TRUE(scripts.DataStored().file.empty());

    const auto desc = ReadScriptDescriptor(descriptor_path);
    EXPECT_EQ(desc.source_resource_index, kNoResourceReference);
    EXPECT_EQ(desc.bytecode_resource_index, kNoResourceReference);
    EXPECT_EQ((desc.flags & ScriptAssetFlags::kAllowExternalSource),
      ScriptAssetFlags::kAllowExternalSource);

    // An external script stores its source's mount path.
    EXPECT_EQ(ReadExternalSourcePath(descriptor_path), "/Content/external.lua");
  }

  //! An external script stores its source's mount path, so a source in no
  //! mount cannot cook to one.
  NOLINT_TEST_F(ScriptAssetImportJobTest, ExternalScriptOutsideAnyMountFails)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "script_import_unmounted";
    const auto source_path = temp.Path() / "scripts" / "unmounted.lua";
    WriteText(source_path, "print('unmounted')");
    auto request = MakeScriptRequest({
      .source_path = source_path,
      .cooked_root = cooked_root,
      .storage = ScriptStorageMode::kExternal,
    });
    request.source_mount_path.clear();

    const auto report = Submit(request);

    EXPECT_FALSE(report.success);
    EXPECT_TRUE(HasDiagnosticCode(
      report.diagnostics, import_codes::kScriptAssetExternalSourceUnmounted));
    EXPECT_FALSE(HasCookedFile(cooked_root, "unmounted.oscript"));
  }

  NOLINT_TEST_F(
    ScriptAssetImportJobTest, CompileEnabledFailsWhenCompilerUnavailable)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "script_import_compile_unavailable";
    const auto source_path = cooked_root / "input" / "compile_me.luau";
    WriteText(source_path, "return 99");

    const auto report = Submit(MakeScriptRequest({
      .source_path = source_path,
      .cooked_root = cooked_root,
      .storage = ScriptStorageMode::kEmbedded,
      .compile_scripts = true,
    }));

    EXPECT_FALSE(report.success);
    EXPECT_TRUE(HasDiagnosticCode(
      report.diagnostics, import_codes::kScriptAssetCompilerUnavailable));
  }

  NOLINT_TEST_F(ScriptAssetImportJobTest,
    CompileEnabledEmbeddedWritesSourceAndBytecodeResources)
  {
    using data::kNoResourceReference;
    using data::pak::scripting::ScriptEncoding;
    using data::pak::scripting::ScriptResourceDesc;
    constexpr auto kCompileSentinel = std::byte { 0xAA };

    auto config = AsyncImportService::Config {};
    config.thread_pool_size = 2;
    config.script_compile_callback
      = [](const AsyncImportService::ScriptCompileRequest& request)
      -> AsyncImportService::ScriptCompileResult {
      auto bytecode = std::vector<std::byte> { kCompileSentinel };
      bytecode.insert(bytecode.end(), request.source_bytes.begin(),
        request.source_bytes.end());
      return AsyncImportService::ScriptCompileResult {
        .success = true,
        .bytecode = std::move(bytecode),
        .diagnostics = {},
      };
    };

    auto service = ScopedImportService(config);
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "script_import_compile_success";
    const auto source_path = cooked_root / "input" / "compile_ok.luau";
    WriteText(source_path, "return 21");

    const auto report = SubmitAndWait(service.Service(),
      MakeScriptRequest({
        .source_path = source_path,
        .cooked_root = cooked_root,
        .storage = ScriptStorageMode::kEmbedded,
        .compile_scripts = true,
      }));
    ASSERT_HAS_VALUE(report);
    ASSERT_TRUE(report->success);

    const auto descriptor_path = CookedFile(cooked_root, "compile_ok.oscript");
    ASSERT_TRUE(std::filesystem::exists(descriptor_path));
    const auto desc = ReadScriptDescriptor(descriptor_path);
    ASSERT_NE(desc.source_resource_index, kNoResourceReference);
    ASSERT_NE(desc.bytecode_resource_index, kNoResourceReference);

    const auto inspection = LoadInspection(cooked_root);
    const auto& table_file
      = inspection.ResourceTable(data::ResourceKind::kScript).RowsStored().file;
    ASSERT_FALSE(table_file.empty())
      << "Expected the script table to be present";
    const auto resources = ReadPackedRecords<ScriptResourceDesc>(table_file);

    const auto& references = inspection.Assets().front().references;
    const auto source_binding = references.ResolveResource(
      desc.source_resource_index, data::ResourceKind::kScript);
    const auto bytecode_binding = references.ResolveResource(
      desc.bytecode_resource_index, data::ResourceKind::kScript);
    ASSERT_HAS_VALUE(source_binding);
    ASSERT_HAS_VALUE(*source_binding);
    ASSERT_HAS_VALUE(bytecode_binding);
    ASSERT_HAS_VALUE(*bytecode_binding);
    const auto source_index = (**source_binding).get();
    const auto bytecode_index = (**bytecode_binding).get();
    ASSERT_LT(source_index, resources.size());
    ASSERT_LT(bytecode_index, resources.size());
    EXPECT_EQ(resources.at(source_index).encoding, ScriptEncoding::kSource);
    EXPECT_EQ(resources.at(bytecode_index).encoding, ScriptEncoding::kBytecode);
  }

  NOLINT_TEST_F(
    ScriptAssetImportJobTest, CompileFailureReportsCompileDiagnostic)
  {
    auto config = AsyncImportService::Config {};
    config.thread_pool_size = 2;
    config.script_compile_callback
      = [](const AsyncImportService::ScriptCompileRequest& /*request*/)
      -> AsyncImportService::ScriptCompileResult {
      return AsyncImportService::ScriptCompileResult {
        .success = false,
        .bytecode = {},
        .diagnostics = {
          scripting::ScriptDiagnostic {
            .severity = scripting::DiagnosticSeverity::kError,
            .code = scripting::DiagnosticCode::kCompileError,
            .message = "forced test compile failure",
            .labels = {},
            .notes = {},
            .help = std::nullopt,
            .slot = std::nullopt,
          },
        },
      };
    };

    auto service = ScopedImportService(config);
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "script_import_compile_failure";
    const auto source_path = cooked_root / "input" / "compile_fail.luau";
    WriteText(source_path, "return 22");

    const auto report = SubmitAndWait(service.Service(),
      MakeScriptRequest({
        .source_path = source_path,
        .cooked_root = cooked_root,
        .storage = ScriptStorageMode::kEmbedded,
        .compile_scripts = true,
      }));
    ASSERT_HAS_VALUE(report);
    EXPECT_FALSE(report->success);
    EXPECT_TRUE(HasDiagnosticCode(report->diagnostics, "script.S0201"));

    EXPECT_FALSE(HasCookedFile(cooked_root, "compile_fail.oscript"));
  }

  //! Compiling an external script embeds its bytecode and keeps the source
  //! path, so it runs from the source when available and from the bytecode
  //! otherwise.
  NOLINT_TEST_F(ScriptAssetImportJobTest,
    CompileWithExternalStorageEmbedsBytecodeAndRecordsSource)
  {
    using data::kNoResourceReference;
    using data::pak::scripting::ScriptAssetFlags;

    // Arrange
    auto config = AsyncImportService::Config {};
    config.thread_pool_size = 2;
    config.script_compile_callback
      = [](const AsyncImportService::ScriptCompileRequest& request)
      -> AsyncImportService::ScriptCompileResult {
      return AsyncImportService::ScriptCompileResult {
        .success = true,
        .bytecode = std::vector<std::byte>(
          request.source_bytes.begin(), request.source_bytes.end()),
        .diagnostics = {},
      };
    };
    auto service = ScopedImportService(config);
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "script_import_compiled_external";
    const auto source_path = cooked_root / "input" / "combo.luau";
    WriteText(source_path, "return 1");

    // Act
    const auto report = SubmitAndWait(service.Service(),
      MakeScriptRequest({
        .source_path = source_path,
        .cooked_root = cooked_root,
        .storage = ScriptStorageMode::kExternal,
        .compile_scripts = true,
      }));

    // Assert
    ASSERT_HAS_VALUE(report);
    ASSERT_TRUE(report->success);
    const auto desc
      = ReadScriptDescriptor(CookedFile(cooked_root, "combo.oscript"));
    EXPECT_NE(desc.bytecode_resource_index, kNoResourceReference);
    EXPECT_EQ(desc.source_resource_index, kNoResourceReference);
    EXPECT_EQ(desc.flags, ScriptAssetFlags::kAllowExternalSource);
    EXPECT_FALSE(
      ReadExternalSourcePath(CookedFile(cooked_root, "combo.oscript")).empty());
  }

  //! Declared parameters cook after the descriptor with their types,
  //! defaults and asset kinds.
  NOLINT_TEST_F(ScriptAssetImportJobTest, DeclaredParametersAreCooked)
  {
    using data::AssetType;
    using data::pak::scripting::ScriptAssetDesc;
    using data::pak::scripting::ScriptParamRecord;
    using data::pak::scripting::ScriptParamType;

    // Arrange
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "script_import_declarations";
    const auto source_path = cooked_root / "input" / "orbit.luau";
    constexpr auto kSpeedDefault = 1.5F;
    WriteText(source_path, R"lua(local Orbit = oxygen.script {
  params = {
    speed = oxygen.param.float { default = 1.5, min = 0, unit = "m/s" },
    orb = oxygen.param.asset { kind = "material" },
    target = oxygen.param.node {},
  },
}
return Orbit
)lua");

    // Act
    const auto report = Submit(MakeScriptRequest({
      .source_path = source_path,
      .cooked_root = cooked_root,
      .storage = ScriptStorageMode::kEmbedded,
    }));

    // Assert
    ASSERT_TRUE(report.success);
    const auto bytes = ReadBytes(CookedFile(cooked_root, "orbit.oscript"));
    const auto desc_read
      = oxygen::serio::CopyAt<ScriptAssetDesc>(std::span { bytes });
    ASSERT_HAS_VALUE(desc_read);
    const auto& desc = *desc_read;
    ASSERT_EQ(desc.params.count, 3U);
    EXPECT_EQ(desc.params.offset, sizeof(ScriptAssetDesc));
    EXPECT_EQ(desc.params.entry_size, sizeof(ScriptParamRecord));
    EXPECT_EQ(desc.header.strings.offset,
      sizeof(ScriptAssetDesc) + (3U * sizeof(ScriptParamRecord)));
    ASSERT_EQ(
      bytes.size(), desc.header.strings.offset + desc.header.strings.size);
    auto params = std::vector<ScriptParamRecord>(3U);
    std::memcpy(params.data(),
      std::span(bytes).subspan(sizeof(ScriptAssetDesc)).data(),
      params.size() * sizeof(ScriptParamRecord));

    EXPECT_EQ(oxygen::cooker::testing::ReadDescriptorString(
                bytes, params.at(0).key_offset),
      "speed");
    EXPECT_EQ(params.at(0).type, ScriptParamType::kFloat);
    EXPECT_FLOAT_EQ(params.at(0).value.as_float, kSpeedDefault);
    EXPECT_EQ(oxygen::cooker::testing::ReadDescriptorString(
                bytes, params.at(1).key_offset),
      "orb");
    EXPECT_EQ(params.at(1).type, ScriptParamType::kAsset);
    EXPECT_EQ(params.at(1).value.as_asset.asset_type, AssetType::kMaterial);
    EXPECT_TRUE(params.at(1).value.as_asset.key.IsNil());
    EXPECT_EQ(oxygen::cooker::testing::ReadDescriptorString(
                bytes, params.at(2).key_offset),
      "target");
    EXPECT_EQ(params.at(2).type, ScriptParamType::kNode);
    EXPECT_EQ(params.at(2).value.as_node.node_index,
      data::pak::scripting::kUnsetNodeParam);
  }

  //! A declaration error fails the import with its script diagnostic and
  //! writes no descriptor.
  NOLINT_TEST_F(ScriptAssetImportJobTest, InvalidDeclarationFailsImport)
  {
    // Arrange
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "script_import_bad_declaration";
    const auto source_path = cooked_root / "input" / "computed.luau";
    WriteText(source_path,
      "local base = 1\n"
      "local S = oxygen.script {\n"
      "  params = { speed = oxygen.param.float { default = base * 2 } },\n"
      "}\n"
      "return S\n");

    // Act
    const auto report = Submit(MakeScriptRequest({
      .source_path = source_path,
      .cooked_root = cooked_root,
      .storage = ScriptStorageMode::kEmbedded,
    }));

    // Assert
    EXPECT_FALSE(report.success);
    const auto diagnostic = std::ranges::find_if(
      report.diagnostics, [](const ImportDiagnostic& d) -> bool {
        return d.code == "script.S0302";
      });
    ASSERT_NE(diagnostic, report.diagnostics.end());
    EXPECT_NE(diagnostic->message.find("computed.luau:3:"), std::string::npos);
    EXPECT_FALSE(HasCookedFile(cooked_root, "computed.oscript"));
  }

  NOLINT_TEST_F(
    ScriptAssetImportJobTest, ReimportOverwritesScriptDescriptorIdentity)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "script_import_reimport";
    const auto source_path = cooked_root / "input" / "reload.luau";
    WriteText(source_path, "return 'first'");

    const auto report_first = Submit(MakeScriptRequest({
      .source_path = source_path,
      .cooked_root = cooked_root,
      .storage = ScriptStorageMode::kEmbedded,
    }));
    ASSERT_TRUE(report_first.success);

    const auto first_inspection = LoadInspection(cooked_root);
    const auto first_assets = first_inspection.Assets();
    ASSERT_EQ(first_assets.size(), 1U);
    ASSERT_EQ(first_assets.front().type, AssetType::kScript);
    const auto first_key = first_assets.front().key;

    WriteText(source_path, "return 'second'");

    const auto report_second = Submit(MakeScriptRequest({
      .source_path = source_path,
      .cooked_root = cooked_root,
      .storage = ScriptStorageMode::kEmbedded,
    }));
    ASSERT_TRUE(report_second.success);

    const auto second_inspection = LoadInspection(cooked_root);
    const auto second_assets = second_inspection.Assets();
    ASSERT_EQ(second_assets.size(), 1U);
    ASSERT_EQ(second_assets.front().type, AssetType::kScript);
    EXPECT_EQ(second_assets.front().key, first_key);
  }

  NOLINT_TEST_F(
    ScriptAssetImportJobTest, EmbeddedScriptImportIsDeterministicForSameInputs)
  {
    const ScopedTempDir temp;
    const auto cooked_root_a = temp.Path() / "script_import_determinism_a";
    const auto cooked_root_b = temp.Path() / "script_import_determinism_b";
    const auto source_a = cooked_root_a / "input" / "stable.luau";
    const auto source_b = cooked_root_b / "input" / "stable.luau";
    constexpr auto kSourceText = std::string_view { "return 'stable'" };
    WriteText(source_a, kSourceText);
    WriteText(source_b, kSourceText);

    const auto report_a = Submit(MakeScriptRequest({
      .source_path = source_a,
      .cooked_root = cooked_root_a,
      .storage = ScriptStorageMode::kEmbedded,
    }));
    const auto report_b = Submit(MakeScriptRequest({
      .source_path = source_b,
      .cooked_root = cooked_root_b,
      .storage = ScriptStorageMode::kEmbedded,
    }));
    ASSERT_TRUE(report_a.success);
    ASSERT_TRUE(report_b.success);

    const auto inspection_a = LoadInspection(cooked_root_a);
    const auto inspection_b = LoadInspection(cooked_root_b);

    const auto assets_a = inspection_a.Assets();
    const auto assets_b = inspection_b.Assets();
    ASSERT_EQ(assets_a.size(), 1U);
    ASSERT_EQ(assets_b.size(), 1U);
    ASSERT_EQ(assets_a.front().type, AssetType::kScript);
    ASSERT_EQ(assets_b.front().type, AssetType::kScript);
    EXPECT_EQ(assets_a.front().key, assets_b.front().key);

    const auto descriptor_a
      = ReadBytes(CookedFile(cooked_root_a, "stable.oscript"));
    const auto descriptor_b
      = ReadBytes(CookedFile(cooked_root_b, "stable.oscript"));
    EXPECT_EQ(descriptor_a, descriptor_b);
  }

  NOLINT_TEST_F(
    ScriptAssetImportJobTest, MissingSourceFileFailsWithAssetReadDiagnostic)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "script_import_missing_source_file";
    const auto missing_source = cooked_root / "input" / "does_not_exist.luau";

    const auto report = Submit(MakeScriptRequest({
      .source_path = missing_source,
      .cooked_root = cooked_root,
      .storage = ScriptStorageMode::kExternal,
    }));

    EXPECT_FALSE(report.success);
    EXPECT_TRUE(HasDiagnosticCode(
      report.diagnostics, import_codes::kScriptAssetSourceReadFailed));
  }

  NOLINT_TEST_F(ScriptAssetImportJobTest,
    DiagnosticsFieldsAreCompleteForScriptAssetFailures)
  {
    const ScopedTempDir temp;
    const auto cooked_root
      = temp.Path() / "script_diagnostics_fields_asset_failure";
    const auto source_path = cooked_root / "input" / "invalid_combo.luau";
    WriteText(source_path, "return 3");

    const auto report = Submit(MakeScriptRequest({
      .source_path = source_path,
      .cooked_root = cooked_root,
      .storage = ScriptStorageMode::kExternal,
      .compile_scripts = true,
    }));
    ASSERT_FALSE(report.success);
    ExpectDiagnosticFieldsComplete(report.diagnostics);
  }

  NOLINT_TEST_F(
    ScriptAssetImportJobTest, PackagingSummaryMatchesDiagnosticsForFailures)
  {
    const ScopedTempDir temp;
    const auto cooked_root
      = temp.Path() / "script_packaging_summary_asset_failure";
    const auto source_path = cooked_root / "input" / "summary_failure.luau";
    WriteText(source_path, "return 8");

    const auto report = Submit(MakeScriptRequest({
      .source_path = source_path,
      .cooked_root = cooked_root,
      .storage = ScriptStorageMode::kExternal,
      .compile_scripts = true,
    }));
    ASSERT_FALSE(report.success);
    ExpectPackagingSummaryMatchesDiagnostics(report);
  }

  //! Cooks embedded scripts through a storage that can refuse publications.
  class ScriptTablesPairTest : public ScriptingImportTestBase {
  protected:
    void SetUp() override
    {
      config_.cooked_storage = make_observer(&storage_);
      ScriptingImportTestBase::SetUp();
    }

    //! Cooks the embedded script `name` into `cooked_root`.
    auto CookEmbedded(const std::filesystem::path& cooked_root,
      const std::string_view name) -> ImportReport
    {
      const auto source = cooked_root / "input" / (std::string(name) + ".luau");
      WriteText(source, "return 1");
      return Submit(MakeScriptRequest({
        .source_path = source,
        .cooked_root = cooked_root,
      }));
    }

    [[nodiscard]] static auto TablePath(const std::filesystem::path& root)
      -> std::filesystem::path
    {
      return root / "Resources" / "scripts.table";
    }

    [[nodiscard]] static auto DataPath(const std::filesystem::path& root)
      -> std::filesystem::path
    {
      return root / "Resources" / "scripts.data";
    }

    oxygen::cooker::testing::RefusingStorage storage_ {
      cooked::RealCookerStorage(),
    };
  };

  //! A script whose data cannot be written leaves the table as it was, so the
  //! pair stays whole and the next cook appends to it.
  NOLINT_TEST_F(ScriptTablesPairTest, DataWriteFailureKeepsTheTable)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "scripts_data_write_failure";
    ASSERT_TRUE(CookEmbedded(cooked_root, "first").success);
    const auto table = ReadBytes(TablePath(cooked_root));
    storage_.Refuse([](const std::filesystem::path& path) -> bool {
      return path.filename() == "scripts.data";
    });

    const auto refused = CookEmbedded(cooked_root, "second");
    const auto table_after_refusal = ReadBytes(TablePath(cooked_root));
    storage_.Refuse({});
    const auto retried = CookEmbedded(cooked_root, "second");

    EXPECT_FALSE(refused.success);
    EXPECT_TRUE(HasDiagnosticCode(
      refused.diagnostics, import_codes::kScriptAssetScriptsDataWriteFailed));
    EXPECT_EQ(table_after_refusal, table);
    EXPECT_TRUE(retried.success);
  }

  //! A table without its data cannot be appended to: the rows it lists have
  //! no bytes.
  NOLINT_TEST_F(ScriptTablesPairTest, TableWithoutDataIsRefused)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "scripts_table_without_data";
    ASSERT_TRUE(CookEmbedded(cooked_root, "first").success);
    std::filesystem::remove(DataPath(cooked_root));

    const auto report = CookEmbedded(cooked_root, "second");

    EXPECT_FALSE(report.success);
    EXPECT_TRUE(HasDiagnosticCode(
      report.diagnostics, import_codes::kScriptAssetScriptsPairMismatch));
  }

  //! Data without a table is what an interrupted first write leaves: no row
  //! names its bytes, so the cook writes the pair anew.
  NOLINT_TEST_F(ScriptTablesPairTest, DataWithoutTableIsRewritten)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "scripts_data_without_table";
    WriteText(DataPath(cooked_root), "left by an interrupted write");

    const auto report = CookEmbedded(cooked_root, "first");

    EXPECT_TRUE(report.success);
    EXPECT_EQ(ReadText(DataPath(cooked_root)), "return 1");
    EXPECT_TRUE(std::filesystem::exists(TablePath(cooked_root)));
  }

  NOLINT_TEST_F(ScriptAssetImportJobTest, ImportsStandaloneScriptWithoutSidecar)
  {
    const ScopedTempDir temp;
    const auto cooked_root = temp.Path() / "script_dispatch_script_only";
    const auto source_path = cooked_root / "input" / "dispatch_only.luau";
    WriteText(source_path, "return 11");

    const auto report = Submit(MakeScriptRequest({
      .source_path = source_path,
      .cooked_root = cooked_root,
      .storage = ScriptStorageMode::kExternal,
    }));
    ASSERT_TRUE(report.success);
    EXPECT_EQ(report.scripts_written, 1U);
  }

} // namespace

} // namespace oxygen::content::import::test
