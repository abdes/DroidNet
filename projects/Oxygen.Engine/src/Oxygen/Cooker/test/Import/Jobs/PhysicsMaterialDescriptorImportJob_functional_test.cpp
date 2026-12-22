//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/Jobs/PhysicsMaterialDescriptorImportJob.cpp

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include <Oxygen/Content/Loaders/PhysicsAssetLoader.h>
#include <Oxygen/Content/VirtualPath.h>
#include <Oxygen/Cooker/Cooked/CookedContent.h>
#include <Oxygen/Cooker/Import/ImportCodes.h>
#include <Oxygen/Cooker/Import/ImportReport.h>
#include <Oxygen/Cooker/Import/ImportRequest.h>
#include <Oxygen/Cooker/test/Support/CookedFiles.h>
#include <Oxygen/Cooker/test/Support/Diagnostics.h>
#include <Oxygen/Cooker/test/Support/ImportHarness.h>
#include <Oxygen/Cooker/test/Support/TestPaths.h>
#include <Oxygen/Cooker/testing/ProductLoad.h>
#include <Oxygen/Data/PakFormat.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::content::import::test {

namespace {

  using oxygen::cooker::test::HasDiagnosticCode;
  using oxygen::cooker::test::ImportServiceTest;
  using oxygen::cooker::testing::LoadDescriptor;

  class PhysicsMaterialDescriptorImportJobTest : public ImportServiceTest { };

  NOLINT_TEST_F(
    PhysicsMaterialDescriptorImportJobTest, SuccessfulJobEmitsMaterialAsset)
  {
    const auto cooked_root = TempDir() / "emits_material";
    std::filesystem::create_directories(cooked_root);
    const auto source_root = cooked_root.parent_path() / "source_data";

    auto request = ImportRequest {};
    request.source_path = source_root / "ground.material.json";
    request.cooked_root = cooked_root;
    request.asset_virtual_path = "/Cooked/Physics/Materials/ground.opmat";
    request.source_mount_path
      = oxygen::cooker::test::SourceMountPath(request.source_path);
    request.physics_material_descriptor
      = ImportRequest::PhysicsMaterialDescriptorPayload {
          .descriptor_json = R"({
            "name": "ground",
            "static_friction": 0.95,
            "dynamic_friction": 0.65,
            "restitution": 0.05,
            "density": 1700.0,
            "combine_mode_friction": "max",
            "combine_mode_restitution": "average"
          })",
        };

    const auto report = Import(std::move(request));
    ASSERT_HAS_VALUE(report);
    EXPECT_TRUE(report->success);

    constexpr auto kRelPath
      = std::string_view { "Physics/Materials/ground.opmat" };
    const auto has_output = [&](const std::string_view relpath) -> bool {
      return std::ranges::any_of(
        report->outputs, [&](const ImportOutputRecord& output) -> bool {
          return oxygen::cooker::test::LayoutPathOf(output.path) == relpath;
        });
    };
    EXPECT_TRUE(has_output(kRelPath));

    const auto content = LoadInspection(cooked_root);
    const auto* const material
      = content.FindAsset("/Cooked/Physics/Materials/ground.opmat");
    ASSERT_NE(material, nullptr);
    const auto desc = LoadDescriptor(content.Descriptor(material->key),
      material->references, loaders::LoadPhysicsMaterialDescriptor);
    EXPECT_EQ(desc.static_friction, 0.95F);
    EXPECT_EQ(desc.dynamic_friction, 0.65F);
    EXPECT_EQ(desc.restitution, 0.05F);
    EXPECT_EQ(desc.density, 1700.0F);
    EXPECT_EQ(
      desc.combine_mode_friction, data::pak::physics::PhysicsCombineMode::kMax);
    EXPECT_EQ(desc.combine_mode_restitution,
      data::pak::physics::PhysicsCombineMode::kAverage);
  }

  NOLINT_TEST_F(PhysicsMaterialDescriptorImportJobTest,
    InvalidSchemaPayloadProducesDiagnostic)
  {
    const auto cooked_root = TempDir() / "invalid_schema_payload";
    std::filesystem::create_directories(cooked_root);
    const auto source_root = cooked_root.parent_path() / "source_data";

    auto request = ImportRequest {};
    request.source_path = source_root / "bad.material.json";
    request.cooked_root = cooked_root;
    request.asset_virtual_path = "/Cooked/Physics/Materials/bad.opmat";
    request.source_mount_path
      = oxygen::cooker::test::SourceMountPath(request.source_path);
    request.physics_material_descriptor
      = ImportRequest::PhysicsMaterialDescriptorPayload {
          .descriptor_json = R"({
            "name": "bad_material",
            "static_friction": 0.5,
            "unexpected": true
          })",
        };

    const auto report = Import(std::move(request));
    ASSERT_HAS_VALUE(report);
    EXPECT_FALSE(report->success);
    EXPECT_TRUE(HasDiagnosticCode(report->diagnostics,
      import_codes::kPhysicsMaterialSchemaValidationFailed));
  }

  //! A physics material request cooked at `virtual_path`, its descriptor
  //! stating `document`.
  auto MakeIdentityRequest(const std::filesystem::path& cooked_root,
    const std::string& virtual_path, const nlohmann::json& document)
    -> ImportRequest
  {
    auto request = ImportRequest {};
    request.source_path = cooked_root.parent_path() / "source_data" / "m.json";
    request.cooked_root = cooked_root;
    request.asset_virtual_path = virtual_path;
    request.source_mount_path
      = oxygen::cooker::test::SourceMountPath(request.source_path);
    request.physics_material_descriptor
      = ImportRequest::PhysicsMaterialDescriptorPayload {
          .descriptor_json = document.dump(),
        };
    return request;
  }

  NOLINT_TEST_F(PhysicsMaterialDescriptorImportJobTest,
    IdentityFollowingTheSegmentRuleIsCookedAsSpelled)
  {
    const auto cooked_root = TempDir() / "segment_rule_identity";
    std::filesystem::create_directories(cooked_root);

    const auto report = Import(MakeIdentityRequest(cooked_root,
      "/Cooked/Physics/Materials/Wet Ground.v2 (2).opmat",
      nlohmann::json { { "name", "ground" } }));
    ASSERT_HAS_VALUE(report);
    EXPECT_TRUE(report->success);
    EXPECT_TRUE(std::ranges::any_of(
      report->outputs, [](const ImportOutputRecord& output) -> bool {
        return oxygen::cooker::test::LayoutPathOf(output.path)
          == "Physics/Materials/Wet Ground.v2 (2).opmat";
      }));
  }

  NOLINT_TEST_F(PhysicsMaterialDescriptorImportJobTest,
    IdentityWithOverlongSegmentIsRefusedWithRuleCode)
  {
    const auto cooked_root = TempDir() / "overlong_identity";
    std::filesystem::create_directories(cooked_root);

    // The leaf exceeds the 255-byte segment bound.
    const auto report = Import(MakeIdentityRequest(cooked_root,
      "/Cooked/Physics/Materials/" + std::string(255U, 'x') + ".opmat",
      nlohmann::json { { "name", "ground" } }));
    ASSERT_HAS_VALUE(report);
    EXPECT_FALSE(report->success);
    EXPECT_TRUE(HasDiagnosticCode(
      report->diagnostics, oxygen::content::vpath_codes::kSegmentTooLong));
  }

  NOLINT_TEST_F(PhysicsMaterialDescriptorImportJobTest,
    DocumentStatingAVirtualPathIsRefusedBySchema)
  {
    // The identity comes from the job; the descriptor has no `virtual_path`.
    const auto cooked_root = TempDir() / "document_virtual_path";
    std::filesystem::create_directories(cooked_root);

    const auto report = Import(
      MakeIdentityRequest(cooked_root, "/Cooked/Physics/Materials/ground.opmat",
        nlohmann::json {
          { "name", "ground" },
          { "virtual_path", "/Cooked/Physics/Materials/other.opmat" },
        }));
    ASSERT_HAS_VALUE(report);
    EXPECT_FALSE(report->success);
    EXPECT_TRUE(HasDiagnosticCode(report->diagnostics,
      import_codes::kPhysicsMaterialSchemaValidationFailed));
  }

} // namespace

} // namespace oxygen::content::import::test
