//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Internal/LooseCookedSource.h, Internal/LooseCookedSource.cpp
//
// A mount maps and opens real files, so these tests need a root on disk. What
// makes a root damaged is tested in memory, in LooseCookedIntegrity_test.cpp.

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

#include <Oxygen/Content/Internal/LooseCookedSource.h>
#include <Oxygen/Content/LooseCookedIndex.h>
#include <Oxygen/Cooker/testing/CookedBytes.h>
#include <Oxygen/Cooker/testing/LooseCookedRoot.h>
#include <Oxygen/Cooker/testing/Materialize.h>
#include <Oxygen/Cooker/testing/Seeds.h>
#include <Oxygen/Core/Meta/Data/ResourceIndex.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/BufferResource.h>
#include <Oxygen/Data/LooseCookedIndexFormat.h>
#include <Oxygen/Data/PhysicsResource.h>
#include <Oxygen/Data/ScriptResource.h>
#include <Oxygen/Data/TextureResource.h>
#include <Oxygen/Serio/FileLock.h>
#include <Oxygen/Serio/IoDriver.h>
#include <Oxygen/Serio/NativeFile.h>
#include <Oxygen/Serio/Types.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TempDirTest.h>

namespace {

namespace serio = oxygen::serio;
using oxygen::content::internal::LooseCookedSource;
using oxygen::content::lc::IntegrityError;
using oxygen::content::lc::IntegrityFailure;
using oxygen::cooker::testing::LooseCookedFiles;
using oxygen::cooker::testing::LooseCookedRoot;
using oxygen::cooker::testing::Materialize;
using oxygen::cooker::testing::SeedBytes;
using oxygen::data::AssetKey;
using oxygen::data::loose_cooked::FileKind;
using oxygen::data::pak::core::ResourceIndexT;
using OpenMode = LooseCookedSource::OpenMode;

constexpr auto kMaterial = std::string_view { "Materials/Wood.omat" };

//! A root with one material and one buffer.
auto MakeRoot() -> LooseCookedRoot
{
  auto root = LooseCookedRoot { "Content" };
  static_cast<void>(root.Material(kMaterial));
  static_cast<void>(root.AddBuffer(SeedBytes(1U)));
  return root;
}

class LooseCookedSourceTest : public oxygen::testing::TempDirTest {
protected:
  //! Mounts the root in `TempDir()`, awaiting payloads on this thread, as the
  //! tests have no loop.
  [[nodiscard]] auto Mount(const OpenMode mode) const -> LooseCookedSource
  {
    return LooseCookedSource(TempDir(), mode, serio::FileLock {},
      std::make_shared<serio::IoDriver>(
        serio::IoDriver::CreateInline().value()));
  }

  //! Why mounting the root in `TempDir()` is refused; none when it mounts.
  [[nodiscard]] auto MountRefusal(const OpenMode mode) const
    -> std::optional<IntegrityFailure>
  {
    try {
      static_cast<void>(Mount(mode));
    } catch (const IntegrityError& refused) {
      return refused.Reason();
    }
    return std::nullopt;
  }

  //! Puts `files` in `TempDir()`.
  auto Write(const LooseCookedFiles& files) const -> void
  {
    Materialize(files, TempDir());
  }
};

NOLINT_TEST_F(LooseCookedSourceTest, FolderWithoutAnIndexIsRefused)
{
  EXPECT_THROW(
    static_cast<void>(Mount(OpenMode::kIndexOnly)), std::runtime_error);
}

//! An index-only mount checks no file, a metadata mount checks what it can
//! without reading content, and a verifying mount reads everything.
NOLINT_TEST_F(LooseCookedSourceTest, ModeDecidesWhatAMountChecks)
{
  const auto root = MakeRoot();
  auto files = root.Files();
  files.at(root.StoredPath(kMaterial)).front() ^= std::byte { 1U };
  Write(files);

  EXPECT_EQ(MountRefusal(OpenMode::kIndexOnly), std::nullopt);
  EXPECT_EQ(MountRefusal(OpenMode::kValidateMetadata), std::nullopt);
  EXPECT_EQ(
    MountRefusal(OpenMode::kVerifyContent), IntegrityFailure::kDigestMismatch);
}

NOLINT_TEST_F(LooseCookedSourceTest, MetadataMountRefusesAMissingFile)
{
  const auto root = MakeRoot();
  auto files = root.Files();
  files.erase(root.StoredPath(kMaterial));
  Write(files);

  EXPECT_EQ(MountRefusal(OpenMode::kIndexOnly), std::nullopt);
  EXPECT_EQ(
    MountRefusal(OpenMode::kValidateMetadata), IntegrityFailure::kMissing);
}

//! A mounted root stays importable: an import opens a data file the mount
//! holds to append to it, sharing only reads, as the importer's writer does.
NOLINT_TEST_F(LooseCookedSourceTest, MountedDataFileAcceptsAnAppendingWriter)
{
  // Arrange
  const auto root = MakeRoot();
  Write(root.Files());
  const auto source = Mount(OpenMode::kValidateMetadata);
  ASSERT_TRUE(source.PayloadRegion(oxygen::data::BufferResource::ClassTypeId())
      .has_value());

  // Act
  auto writer = serio::NativeFile::Open(
    TempDir() / root.StoredPath("Resources/buffers.data"),
    {
      .access = serio::Access::kReadWrite,
      .sharing = serio::Sharing::kRead,
    });

  // Assert
  ASSERT_HAS_VALUE(writer);
  const auto size = writer->Size();
  ASSERT_HAS_VALUE(size);
  EXPECT_TRUE(
    writer->WriteAt(serio::ByteOffset { size->get() }, SeedBytes(2U)));
}

//! A root without resources or assets mounts, and holds none.
NOLINT_TEST_F(LooseCookedSourceTest, EmptyRootHoldsNothing)
{
  Write(LooseCookedRoot { "Content" }.Files());

  const auto source = Mount(OpenMode::kValidateMetadata);

  for (const auto type : {
         oxygen::data::BufferResource::ClassTypeId(),
         oxygen::data::TextureResource::ClassTypeId(),
         oxygen::data::ScriptResource::ClassTypeId(),
         oxygen::data::PhysicsResource::ClassTypeId(),
       }) {
    EXPECT_FALSE(source.PayloadRegion(type).has_value()) << type;
    EXPECT_FALSE(
      source.ResourceDescriptorBytes(type, ResourceIndexT { 0 }).has_value())
      << type;
  }
  EXPECT_EQ(source.CreateAssetDescriptorReader(
              AssetKey::FromVirtualPath("/Content/absent.omat")),
    nullptr);
}

//! A root mounts where its paths pass the 260 characters Windows allows
//! without a prefix.
NOLINT_TEST_F(LooseCookedSourceTest, LongPathsMount)
{
  const auto layout_path
    = std::string(120, 'a') + "/" + std::string(120, 'b') + ".obuf";
  auto root = MakeRoot();
  root.AddFile(FileKind::kAuxiliary, layout_path, SeedBytes(3U));
  Write(root.Files());
  ASSERT_GT((TempDir() / root.StoredPath(layout_path)).native().size(), 260U);

  EXPECT_EQ(MountRefusal(OpenMode::kVerifyContent), std::nullopt);
}

//! A mode that reads payloads has no way to await them without a driver; an
//! index-only mount reads none.
NOLINT_TEST_F(LooseCookedSourceTest, OnlyAnIndexOnlyMountNeedsNoDriver)
{
  Write(MakeRoot().Files());

  EXPECT_THROW(static_cast<void>(
                 LooseCookedSource(TempDir(), OpenMode::kValidateMetadata)),
    std::invalid_argument);
  EXPECT_THROW(
    static_cast<void>(LooseCookedSource(TempDir(), OpenMode::kVerifyContent)),
    std::invalid_argument);
  const auto source = LooseCookedSource(TempDir(), OpenMode::kIndexOnly);
  EXPECT_EQ(source.CookedRoot(), TempDir());
}

} // namespace
