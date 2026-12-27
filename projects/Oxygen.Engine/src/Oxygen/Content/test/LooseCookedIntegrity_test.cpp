//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Internal/LooseCookedIndexValidation.cpp (CheckContent)

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Content/LooseCookedIndex.h>
#include <Oxygen/Cooker/testing/CookedBytes.h>
#include <Oxygen/Cooker/testing/LooseCookedRoot.h>
#include <Oxygen/Cooker/testing/MemoryRootFiles.h>
#include <Oxygen/Cooker/testing/Seeds.h>
#include <Oxygen/Data/LooseCookedIndexFormat.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::content::lc::FileIntegrityIssue;
using oxygen::content::lc::IntegrityCheck;
using oxygen::content::lc::IntegrityFailure;
using oxygen::content::lc::LooseCookedIndex;
using oxygen::cooker::testing::CookedBytes;
using oxygen::cooker::testing::LooseCookedFiles;
using oxygen::cooker::testing::LooseCookedRoot;
using oxygen::cooker::testing::MemoryRootFiles;
using oxygen::cooker::testing::SeedBytes;
using oxygen::data::loose_cooked::FileKind;

constexpr auto kMaterial = std::string_view { "Materials/Wood.omat" };
constexpr auto kSidecar = std::string_view { "Buffers/Crate.obuf" };
constexpr auto kBuffersTable = std::string_view { "Resources/buffers.table" };
constexpr auto kBuffersData = std::string_view { "Resources/buffers.data" };

//! A root with a descriptor, a sidecar, a resource table and its data file.
auto MakeRoot() -> LooseCookedRoot
{
  auto root = LooseCookedRoot { "Content" };
  static_cast<void>(root.AddBuffer(SeedBytes(1U)));
  static_cast<void>(root.Material(kMaterial));
  root.AddFile(FileKind::kAuxiliary, std::string(kSidecar), SeedBytes(2U));
  return root;
}

//! What the index of `files` finds wrong with them.
auto Check(LooseCookedFiles files, const IntegrityCheck check)
  -> std::vector<FileIntegrityIssue>
{
  const auto index = LooseCookedIndex::LoadFromBytes(CookedBytes::Index(files));
  return index.CheckContent(MemoryRootFiles(std::move(files)), check);
}

//! The one issue of a damaged file.
auto Issue(const std::string_view path, const IntegrityFailure reason)
  -> std::vector<FileIntegrityIssue>
{
  return {
    {
      .relative_path = std::string(path),
      .reason = reason,
      .resource_row = std::nullopt,
      .table_defect = std::nullopt,
    },
  };
}

NOLINT_TEST(LooseCookedIntegrityTest, IntactRootHasNoIssue)
{
  const auto files = MakeRoot().Files();

  EXPECT_THAT(Check(files, IntegrityCheck::kMetadata), ::testing::IsEmpty());
  EXPECT_THAT(Check(files, IntegrityCheck::kFull), ::testing::IsEmpty());
}

//! Every kind of file the index lists must be there.
NOLINT_TEST(LooseCookedIntegrityTest, MissingFileIsReported)
{
  const auto root = MakeRoot();
  for (const auto layout_path :
    { kMaterial, kSidecar, kBuffersTable, kBuffersData }) {
    SCOPED_TRACE(layout_path);
    const auto path = root.StoredPath(layout_path);
    auto files = root.Files();
    files.erase(path);

    EXPECT_EQ(Check(std::move(files), IntegrityCheck::kMetadata),
      Issue(path, IntegrityFailure::kMissing));
  }
}

//! A file shorter than its indexed size fails even the cheap check.
NOLINT_TEST(LooseCookedIntegrityTest, ShorterFileIsASizeMismatch)
{
  const auto root = MakeRoot();
  for (const auto layout_path :
    { kMaterial, kSidecar, kBuffersTable, kBuffersData }) {
    SCOPED_TRACE(layout_path);
    const auto path = root.StoredPath(layout_path);
    auto files = root.Files();
    files.at(path).pop_back();

    EXPECT_EQ(Check(std::move(files), IntegrityCheck::kMetadata),
      Issue(path, IntegrityFailure::kSizeMismatch));
  }
}

//! Changed bytes of the same size show only in the full check, which hashes
//! each file.
NOLINT_TEST(LooseCookedIntegrityTest, ChangedBytesFailOnlyTheFullCheck)
{
  const auto root = MakeRoot();
  for (const auto layout_path : { kMaterial, kSidecar }) {
    SCOPED_TRACE(layout_path);
    const auto path = root.StoredPath(layout_path);
    auto files = root.Files();
    files.at(path).front() ^= std::byte { 1U };

    EXPECT_THAT(Check(files, IntegrityCheck::kMetadata), ::testing::IsEmpty());
    EXPECT_EQ(Check(files, IntegrityCheck::kFull),
      Issue(path, IntegrityFailure::kDigestMismatch));
  }
}

//! A file the index does not list is no part of the root, the index of
//! another root below it included.
NOLINT_TEST(LooseCookedIntegrityTest, UnlistedFileIsUnexpected)
{
  for (const auto* const path : { "stray.bin", "nested/container.index.bin" }) {
    SCOPED_TRACE(path);
    auto files = MakeRoot().Files();
    files.emplace(path, SeedBytes(3U));

    EXPECT_EQ(Check(std::move(files), IntegrityCheck::kMetadata),
      Issue(path, IntegrityFailure::kUnexpected));
  }
}

//! The root's own files are never content.
NOLINT_TEST(LooseCookedIntegrityTest, ReservedFilesAreNoIssue)
{
  using oxygen::data::loose_cooked::kGenerationLeaseFileName;
  using oxygen::data::loose_cooked::kWriterLockFileName;
  auto files = MakeRoot().Files();
  files.emplace(kGenerationLeaseFileName, std::vector<std::byte> {});
  files.emplace(kWriterLockFileName, std::vector<std::byte> {});

  EXPECT_THAT(
    Check(std::move(files), IntegrityCheck::kFull), ::testing::IsEmpty());
}

} // namespace
