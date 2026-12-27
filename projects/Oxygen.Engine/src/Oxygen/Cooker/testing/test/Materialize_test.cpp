//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: testing/Materialize.cpp, testing/LooseCookedRoot.cpp (its layout)

#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Base/Sha256.h>
#include <Oxygen/Content/LooseCookedIndex.h>
#include <Oxygen/Cooker/Cooked/CookerStorage.h>
#include <Oxygen/Cooker/Import/Internal/LooseCookedLayout.h>
#include <Oxygen/Cooker/Import/Internal/LooseCookedWriter.h>
#include <Oxygen/Cooker/test/Support/FileIo.h>
#include <Oxygen/Cooker/testing/GeometryBuilder.h>
#include <Oxygen/Cooker/testing/LooseCookedRoot.h>
#include <Oxygen/Cooker/testing/MaterialBuilder.h>
#include <Oxygen/Cooker/testing/Materialize.h>
#include <Oxygen/Cooker/testing/Seeds.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/LooseCookedIndexFormat.h>
#include <Oxygen/Data/LooseCookedPaths.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TempDirTest.h>

namespace {

namespace cooked = oxygen::content::cooked;
namespace data = oxygen::data;
namespace fixtures = oxygen::cooker::testing;
namespace layout = oxygen::content::import::internal::loose_layout;
using data::loose_cooked::FileKind;
using fixtures::LooseCookedRoot;
using fixtures::Materialize;
using fixtures::SeedBytes;
using oxygen::content::import::LooseCookedWriter;

constexpr auto kMaterial = std::string_view { "Materials/Wood.omat" };
constexpr auto kGeometry = std::string_view { "Geometry/Props/Crate.ogeo" };
constexpr auto kTexture = std::string_view { "Textures/Sky.otex" };

//! The files below `folder`, by path relative to it.
auto ReadTree(const std::filesystem::path& folder)
  -> std::map<std::string, std::vector<std::byte>>
{
  auto files = std::map<std::string, std::vector<std::byte>> {};
  for (const auto& entry :
    std::filesystem::recursive_directory_iterator(folder)) {
    if (entry.is_regular_file()) {
      files.emplace(entry.path().lexically_relative(folder).generic_string(),
        oxygen::cooker::test::ReadBytes(entry.path()));
    }
  }
  return files;
}

//! The paths of `files`.
auto PathsOf(const std::map<std::string, std::vector<std::byte>>& files)
  -> std::vector<std::string>
{
  auto paths = std::vector<std::string> {};
  for (const auto& [path, bytes] : files) {
    paths.push_back(path);
  }
  return paths;
}

//! Content that takes every kind of file a loose root holds, and the same
//! content written by the product.
class MaterializeTest : public oxygen::testing::TempDirTest {
protected:
  auto SetUp() -> void override
  {
    const auto texture = root_.AddTexture(SeedBytes(1U));
    static_cast<void>(root_.AddBuffer(SeedBytes(2U)));
    static_cast<void>(root_.AddScript(SeedBytes(3U)));
    static_cast<void>(root_.AddPhysics(SeedBytes(4U)));
    root_.DescribeTexture(kTexture, texture);
    material_.Texture(
      &data::pak::render::MaterialAssetDesc::base_color_texture, texture);
    root_.Material(kMaterial, material_);
    root_.Geometry(kGeometry, geometry_);
  }

  [[nodiscard]] auto Root() const -> const LooseCookedRoot& { return root_; }

  //! Writes the content of `Root()` into `folder` with `LooseCookedWriter`.
  auto Cook(const std::filesystem::path& folder) const -> void
  {
    const auto files = root_.Files();
    auto writer = LooseCookedWriter(folder, cooked::RealCookerStorage());
    writer.SetSourceKey(root_.SourceKey());
    for (const auto& [kind, path] : {
           std::pair { FileKind::kTexturesTable, layout::kTexturesTable },
           std::pair { FileKind::kTexturesData, layout::kTexturesData },
           std::pair { FileKind::kBuffersTable, layout::kBuffersTable },
           std::pair { FileKind::kBuffersData, layout::kBuffersData },
           std::pair { FileKind::kScriptsTable, layout::kScriptsTable },
           std::pair { FileKind::kScriptsData, layout::kScriptsData },
           std::pair { FileKind::kPhysicsTable, layout::kPhysicsTable },
           std::pair { FileKind::kPhysicsData, layout::kPhysicsData },
         }) {
      writer.WriteFile(kind, path, files.at(root_.StoredPath(path)));
    }
    writer.WriteAssetDescriptor(root_.KeyOf(kMaterial),
      data::AssetType::kMaterial, root_.VirtualPath(kMaterial), kMaterial,
      material_.Bytes(), material_.References(),
      { .source = SourceOf(kMaterial), .completes = {} });
    writer.WriteAssetDescriptor(root_.KeyOf(kGeometry),
      data::AssetType::kGeometry, root_.VirtualPath(kGeometry), kGeometry,
      geometry_.Bytes(), geometry_.References(),
      { .source = SourceOf(kGeometry), .completes = {} });

    // An emitter writes a texture descriptor under its content name, and the
    // writer lists it.
    const auto& texture = files.at(root_.StoredPath(kTexture));
    const auto digest = oxygen::base::ComputeSha256(texture);
    const auto texture_path
      = data::loose_cooked::ContentRelPath(kTexture, digest);
    Materialize(texture, folder / texture_path);
    writer.RegisterExternalTextureDescriptor(texture_path,
      root_.VirtualPath(kTexture),
      { .source = SourceOf(kTexture), .completes = {} },
      { .size = texture.size(), .sha256 = digest });
    static_cast<void>(writer.Finish());
  }

private:
  //! The source a root records for the content at `leaf`.
  [[nodiscard]] auto SourceOf(const std::string_view leaf) const -> std::string
  {
    return root_.VirtualPath(leaf) + ".json";
  }

  LooseCookedRoot root_ { "Game", 7U };
  fixtures::MaterialBuilder material_ { "Wood" };
  fixtures::GeometryBuilder geometry_ { "Crate" };
};

//! A materialized root is the root `LooseCookedWriter` writes for the same
//! content: the same files, byte for byte, so the same index with its version,
//! paths and digests.
NOLINT_TEST_F(MaterializeTest, RootIsTheOneTheWriterProduces)
{
  // Arrange
  const auto materialized = TempDir() / "materialized";
  const auto cooked_root = TempDir() / "cooked";
  Cook(cooked_root);

  // Act
  Materialize(Root().Files(), materialized);

  // Assert
  const auto actual = ReadTree(materialized);
  const auto expected = ReadTree(cooked_root);
  ASSERT_EQ(PathsOf(actual), PathsOf(expected));
  for (const auto& [path, bytes] : expected) {
    EXPECT_EQ(actual.at(path), bytes) << path;
  }
  const auto index
    = oxygen::content::lc::LooseCookedIndex::LoadFromRoot(materialized);
  EXPECT_EQ(index.Guid(), Root().SourceKey());
  EXPECT_EQ(index.GetFileInventory().size() + 1U, actual.size());
}

//! A file is written whole over an older one, and its folders are created.
NOLINT_TEST_F(MaterializeTest, FileReplacesAnOlderOne)
{
  const auto path = TempDir() / "a" / "b" / "file.bin";

  Materialize(SeedBytes(1U, 32U), path);
  Materialize(SeedBytes(2U, 8U), path);

  EXPECT_EQ(oxygen::cooker::test::ReadBytes(path), SeedBytes(2U, 8U));
}

} // namespace
