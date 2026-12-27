//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/Jobs/CollisionShapeDescriptorImportJob.cpp

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Cooker/Cooked/CookedContent.h>
#include <Oxygen/Cooker/Import/ImportCodes.h>
#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/Import/ImportReport.h>
#include <Oxygen/Cooker/Import/ImportRequest.h>
#include <Oxygen/Cooker/test/Support/AuthoredFiles.h>
#include <Oxygen/Cooker/test/Support/CookedFiles.h>
#include <Oxygen/Cooker/test/Support/Diagnostics.h>
#include <Oxygen/Cooker/test/Support/ImportHarness.h>
#include <Oxygen/Cooker/test/Support/TestPaths.h>
#include <Oxygen/Cooker/testing/LooseCookedRoot.h>
#include <Oxygen/Cooker/testing/Materialize.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::content::import::test {

namespace {

  using nlohmann::json;
  namespace phys = data::pak::physics;
  using oxygen::cooker::test::HasDiagnosticCode;
  using oxygen::cooker::test::ImportServiceTest;
  using oxygen::cooker::test::ReadCollisionShape;
  using oxygen::cooker::testing::LooseCookedRoot;
  using oxygen::cooker::testing::Materialize;

  constexpr auto kGroundMaterial = "/Cooked/Physics/Materials/ground.opmat";

  //! A box shape document named `name`, at `identity`, of the ground material.
  auto MakeShape(const std::string& identity, const std::string_view name)
    -> oxygen::cooker::test::CollisionShapeDescriptor
  {
    auto shape = oxygen::cooker::test::CollisionShapeDescriptor {
      identity,
      kGroundMaterial,
    };
    shape.Set("/name", name);
    return shape;
  }

  //! Imports shapes into a cooked root that holds the ground material.
  class CollisionShapeDescriptorImportJobTest : public ImportServiceTest {
  protected:
    void SetUp() override
    {
      ImportServiceTest::SetUp();
      auto cooked = LooseCookedRoot { "Cooked" };
      static_cast<void>(
        cooked.PhysicsMaterial("Physics/Materials/ground.opmat"));
      Materialize(cooked.Files(), CookedRoot());
    }

    auto ImportShape(
      const oxygen::cooker::test::CollisionShapeDescriptor& shape)
      -> std::optional<ImportReport>
    {
      auto request = ImportRequest {};
      request.source_path = TempDir() / "source_data" / "shape.shape.json";
      request.cooked_root = CookedRoot();
      request.asset_virtual_path = shape.Identity();
      request.source_mount_path
        = oxygen::cooker::test::SourceMountPath(request.source_path);
      request.collision_shape_descriptor
        = ImportRequest::CollisionShapeDescriptorPayload {
            .descriptor_json = shape.Json().dump(),
          };
      return Import(std::move(request));
    }
  };

  NOLINT_TEST_F(CollisionShapeDescriptorImportJobTest,
    PrimitiveShapeImportsSuccessfullyAndEmitsOcshape)
  {
    auto shape
      = MakeShape("/Cooked/Physics/Shapes/floor_box.ocshape", "floor_box");
    shape.Set("/half_extents", { 25.0F, 0.5F, 25.0F });

    const auto report = ImportShape(shape);
    ASSERT_HAS_VALUE(report);
    EXPECT_TRUE(report->success);

    constexpr auto kRelPath
      = std::string_view { "Physics/Shapes/floor_box.ocshape" };
    const auto has_output = [&](const std::string_view relpath) -> bool {
      return std::ranges::any_of(
        report->outputs, [&](const ImportOutputRecord& output) -> bool {
          return oxygen::cooker::test::LayoutPathOf(output.path) == relpath;
        });
    };
    EXPECT_TRUE(has_output(kRelPath));

    const auto content = LoadInspection(CookedRoot());
    const auto read = ReadCollisionShape(
      content, data::AssetKey::FromVirtualPath(shape.Identity()));
    EXPECT_EQ(read.descriptor.shape_type, phys::ShapeType::kBox);
    const auto* const material
      = content.FindAsset(read.descriptor.material_asset_key);
    ASSERT_NE(material, nullptr);
    EXPECT_EQ(material->type, data::AssetType::kPhysicsMaterial);
    const auto& box = read.descriptor.shape_params.box;
    EXPECT_EQ(box.half_extents[0], 25.0F);
    EXPECT_EQ(box.half_extents[1], 0.5F);
    EXPECT_EQ(box.half_extents[2], 25.0F);
  }

  NOLINT_TEST_F(
    CollisionShapeDescriptorImportJobTest, TopLevelUnknownFieldRejectedBySchema)
  {
    auto shape
      = MakeShape("/Cooked/Physics/Shapes/hull.ocshape", "convex_hull_shape");
    shape.Set("/shape_type", "convex_hull")
      .Remove("/half_extents")
      .Set(
        "/unexpected_field", "/Cooked/Physics/Resources/shape_payload.opres");

    const auto report = ImportShape(shape);
    ASSERT_HAS_VALUE(report);
    EXPECT_FALSE(report->success);
    EXPECT_TRUE(HasDiagnosticCode(
      report->diagnostics, import_codes::kPhysicsShapeSchemaValidationFailed));
  }

  NOLINT_TEST_F(
    CollisionShapeDescriptorImportJobTest, CompoundShapeCooksItsChildren)
  {
    auto shape = MakeShape(
      "/Cooked/Physics/Shapes/compound_shape.ocshape", "compound_shape");
    shape.Set("/shape_type", "compound")
      .Remove("/half_extents")
      .Set("/children",
        json::array({
          json {
            { "shape_type", "sphere" },
            { "radius", 0.5F },
            { "local_position", json::array({ 1.0F, 2.0F, 3.0F }) },
            { "local_rotation", json::array({ 0.0F, 0.0F, 0.0F, 1.0F }) },
            { "local_scale", json::array({ 1.0F, 1.0F, 1.0F }) },
          },
          json {
            { "shape_type", "box" },
            { "half_extents", json::array({ 0.25F, 0.5F, 0.75F }) },
            { "local_position", json::array({ -1.0F, 0.0F, 2.0F }) },
            { "local_rotation", json::array({ 0.0F, 0.0F, 0.0F, 1.0F }) },
            { "local_scale", json::array({ 0.9F, 0.9F, 0.9F }) },
          },
        }));

    const auto report = ImportShape(shape);
    ASSERT_HAS_VALUE(report);
    EXPECT_TRUE(report->success);

    const auto read = ReadCollisionShape(LoadInspection(CookedRoot()),
      data::AssetKey::FromVirtualPath(shape.Identity()));
    EXPECT_EQ(read.descriptor.shape_type, phys::ShapeType::kCompound);
    ASSERT_EQ(read.children.size(), 2U);
    const auto& sphere = read.children.front();
    EXPECT_EQ(
      sphere.shape_type, static_cast<uint32_t>(phys::ShapeType::kSphere));
    EXPECT_FLOAT_EQ(sphere.radius, 0.5F);
    EXPECT_FLOAT_EQ(sphere.local_position[0], 1.0F);
    EXPECT_FLOAT_EQ(sphere.local_position[1], 2.0F);
    EXPECT_FLOAT_EQ(sphere.local_position[2], 3.0F);
    const auto& box = read.children.back();
    EXPECT_EQ(box.shape_type, static_cast<uint32_t>(phys::ShapeType::kBox));
    EXPECT_FLOAT_EQ(box.half_extents[0], 0.25F);
    EXPECT_FLOAT_EQ(box.half_extents[1], 0.5F);
    EXPECT_FLOAT_EQ(box.half_extents[2], 0.75F);
  }

  NOLINT_TEST_F(CollisionShapeDescriptorImportJobTest,
    CompoundHullChildWithoutGeometryRejectedBySchema)
  {
    auto shape = MakeShape("/Cooked/Physics/Shapes/bad_compound.ocshape",
      "bad_compound_child_payload");
    shape.Set("/shape_type", "compound")
      .Remove("/half_extents")
      .Set("/children",
        json::array({
          json {
            { "shape_type", "convex_hull" },
            { "local_position", json::array({ 0.0F, 0.0F, 0.0F }) },
            { "local_rotation", json::array({ 0.0F, 0.0F, 0.0F, 1.0F }) },
            { "local_scale", json::array({ 1.0F, 1.0F, 1.0F }) },
          },
        }));

    const auto report = ImportShape(shape);
    ASSERT_HAS_VALUE(report);
    EXPECT_FALSE(report->success);
    EXPECT_TRUE(HasDiagnosticCode(
      report->diagnostics, import_codes::kPhysicsShapeSchemaValidationFailed));
  }

  NOLINT_TEST_F(CollisionShapeDescriptorImportJobTest,
    DocumentStatingAVirtualPathIsRefusedBySchema)
  {
    auto shape
      = MakeShape("/Cooked/Physics/Shapes/floor_box.ocshape", "floor_box");
    shape.Set("/half_extents", { 25.0F, 0.5F, 25.0F })
      .Set("/virtual_path", "/Cooked/Physics/Shapes/other.ocshape");

    const auto report = ImportShape(shape);
    ASSERT_HAS_VALUE(report);
    EXPECT_FALSE(report->success);
    EXPECT_TRUE(HasDiagnosticCode(
      report->diagnostics, import_codes::kPhysicsShapeSchemaValidationFailed));
  }

  //! A material_ref is looked up as every reference is: one of no mounted
  //! cooked root is `import.reference_unmounted`, and one the shape's own
  //! mount does not list is `physics.shape.material_ref_unresolved`, naming
  //! where it was looked for.
  NOLINT_TEST_F(CollisionShapeDescriptorImportJobTest,
    MaterialRefIsLookedUpLikeAnyReference)
  {
    const auto import_with = [&](const std::string_view material_ref) {
      auto shape
        = MakeShape("/Cooked/Physics/Shapes/floor_box.ocshape", "floor_box");
      shape.Set("/half_extents", { 25.0F, 0.5F, 25.0F })
        .Set("/material_ref", material_ref);
      return ImportShape(shape);
    };

    const auto unmounted
      = import_with("/Library/Physics/Materials/stone.opmat");
    const auto missing = import_with("../Materials/missing.opmat");

    ASSERT_HAS_VALUE(unmounted);
    EXPECT_FALSE(unmounted->success);
    EXPECT_TRUE(HasDiagnosticCode(
      unmounted->diagnostics, import_codes::kReferenceUnmounted));
    ASSERT_HAS_VALUE(missing);
    EXPECT_FALSE(missing->success);
    const auto unresolved = std::ranges::find(missing->diagnostics,
      std::string(import_codes::kPhysicsShapeMaterialRefUnresolved),
      &ImportDiagnostic::code);
    ASSERT_NE(unresolved, missing->diagnostics.end());
    EXPECT_THAT(unresolved->message, ::testing::HasSubstr("looked for"));
  }

} // namespace

} // namespace oxygen::content::import::test
