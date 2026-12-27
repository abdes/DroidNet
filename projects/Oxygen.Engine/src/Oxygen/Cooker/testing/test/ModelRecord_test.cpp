//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <filesystem>
#include <fstream>
#include <ios>
#include <optional>
#include <stdexcept>
#include <vector>

#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/Import/ModelImportRecord.h>
#include <Oxygen/Cooker/Import/SourceMounts.h>
#include <Oxygen/Cooker/testing/ModelRecord.h>
#include <Oxygen/Cooker/testing/Seeds.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TempDirTest.h>

namespace {

using oxygen::content::import::ImportDiagnostic;
using oxygen::content::import::ModelImportRecord;
using oxygen::content::import::ModelImportRecordContent;
using oxygen::content::import::MountDeclaration;
using oxygen::content::import::MountDeclarationForm;
using oxygen::content::import::MountKind;
using oxygen::content::import::MountTableOwner;
using oxygen::content::import::MountTableRequest;
using oxygen::content::import::ResolveMountTable;
using oxygen::cooker::testing::ModelRecord;
using oxygen::cooker::testing::UuidOf;

//! Reads records with the product reader, from a `Props` mount that holds
//! their sources.
class ModelRecordTest : public oxygen::testing::TempDirTest {
protected:
  //! What the product reads from `record`, written at its identity.
  [[nodiscard]] auto Read(const ModelRecord& record) const
    -> ModelImportRecordContent
  {
    const auto mounts = ResolveMountTable(MountTableRequest {
      .project_root = TempDir(),
      .declarations = { MountDeclaration {
        .name = "Props", .kind = MountKind::kSource, .path = ".", }, },
      .form = MountDeclarationForm::kCommittedFile,
      .declared_in = "test",
      .working_directory = TempDir(),
      .mounts_option = std::nullopt,
      .owner = MountTableOwner::kProject,
    });
    auto findings = std::vector<ImportDiagnostic> {};
    const auto path
      = ModelImportRecord::RecordPathOf(mounts, record.Identity(), findings);
    if (!path.has_value()) {
      throw std::invalid_argument("the record has no location");
    }
    std::filesystem::create_directories(path->parent_path());
    for (const auto* const source : { "Truck.glb", "Truck.fbx" }) {
      std::ofstream { path->parent_path() / source, std::ios::binary }
        << "model";
    }
    std::ofstream { *path, std::ios::binary } << record.Text();
    return ModelImportRecord::Read(*path, mounts);
  }
};

//! The product reads back the source a record names and its seed's identity.
NOLINT_TEST_F(ModelRecordTest, NamesItsSourceFromTheRecord)
{
  const auto record
    = ModelRecord { "/Props/Models/Truck.glb", 4U }.Source("Truck.fbx");

  const auto content = Read(record);

  EXPECT_EQ(content.source_mount_path, "/Props/Models/Truck.fbx");
  EXPECT_EQ(content.source_identity, UuidOf(4U));
}

//! A record imports the model's own file by default, with default settings.
NOLINT_TEST_F(ModelRecordTest, ImportsTheModelItselfByDefault)
{
  const auto record = ModelRecord { "/Props/Models/Truck.glb" };

  const auto content = Read(record);

  EXPECT_EQ(content.source_mount_path, record.Identity());
  EXPECT_EQ(content.settings_json, "{}");
}

//! A mount path is the source as is; a file name is beside the model, whether
//! or not the model's identity has a folder.
NOLINT_TEST_F(ModelRecordTest, SourcesAreMountPathsOrFilesBesideTheModel)
{
  auto truck = ModelRecord { "/Props/Models/Truck.glb" };
  auto bare = ModelRecord { "Truck.glb" };

  EXPECT_EQ(
    truck.Source("/Media/DCC/Truck.fbx").SourcePath(), "/Media/DCC/Truck.fbx");
  EXPECT_EQ(truck.Source("Truck.fbx").SourcePath(), "/Props/Models/Truck.fbx");
  EXPECT_EQ(bare.Source("Truck.fbx").SourcePath(), "Truck.fbx");
}

} // namespace
