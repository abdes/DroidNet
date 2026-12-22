//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: testing/MemoryFileSystem.h

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Content/LooseCookedIndex.h>
#include <Oxygen/Cooker/Cooked/CookerStorage.h>
#include <Oxygen/Cooker/Import/Internal/ImportEventLoop.h>
#include <Oxygen/Cooker/testing/MemoryFileSystem.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/Serio/Error.h>
#include <Oxygen/Serio/FileLock.h>
#include <Oxygen/Serio/Types.h>
#include <Oxygen/Testing/GTest.h>

namespace {

namespace co = oxygen::co;
namespace serio = oxygen::serio;
using oxygen::content::cooked::PathKind;
using oxygen::content::import::ImportEventLoop;
using oxygen::content::lc::RootEntry;
using oxygen::content::lc::RootEntryKind;
using oxygen::cooker::testing::MemoryFileSystem;

//! The bytes of `text`.
auto BytesOf(const std::string_view text) -> std::span<const std::byte>
{
  return std::as_bytes(std::span(text));
}

//! The file `path` as text; empty when there is none.
auto TextOf(const MemoryFileSystem& files, const std::filesystem::path& path)
  -> std::string
{
  auto text = std::string {};
  for (const auto byte : files.Bytes(path)) {
    text.push_back(static_cast<char>(byte));
  }
  return text;
}

//! A file system whose awaited writes run on a loop of their own.
class MemoryFileSystemAsyncTest : public ::testing::Test {
protected:
  auto Files() -> MemoryFileSystem& { return files_; }
  auto Loop() -> ImportEventLoop& { return loop_; }

  //! Publishes `text` as the file `path` with `PublishAsync`.
  auto PublishAsync(const std::filesystem::path& path,
    const std::string_view text) -> oxygen::Result<void>
  {
    return co::Run(
      loop_, files_.PublishAsync(loop_.Driver(), path, BytesOf(text)));
  }

private:
  ImportEventLoop loop_;
  MemoryFileSystem files_;
};

//=== Adding and listing ===--------------------------------------------------//

//! A folder lists every folder and file below it, by its path below it, as
//! the real storage does: each file with its size, nothing outside it.
NOLINT_TEST(MemoryFileSystemTest, ListNamesEverythingBelowTheFolder)
{
  // Arrange
  auto files = MemoryFileSystem {};
  files.AddFolder("/root");
  files.AddFolder("/root/Materials");
  files.AddFile("/root/container.index.bin", std::vector<std::byte>(3));
  files.AddFile("/root/Materials/A.omat", std::vector<std::byte>(5));
  files.AddFile("/rootless/B.omat", std::vector<std::byte>(1));

  // Act
  const auto listed = files.List("/root");

  // Assert
  ASSERT_HAS_VALUE(listed);
  auto entries = *listed;
  std::ranges::sort(entries, {}, &RootEntry::relative_path);
  EXPECT_EQ(entries,
    (std::vector<RootEntry> {
      {
        .relative_path = "Materials",
        .kind = RootEntryKind::kFolder,
        .size = 0U,
      },
      {
        .relative_path = "Materials/A.omat",
        .kind = RootEntryKind::kFile,
        .size = 5U,
      },
      {
        .relative_path = "container.index.bin",
        .kind = RootEntryKind::kFile,
        .size = 3U,
      },
    }));
}

//! A folder that does not exist cannot be listed.
NOLINT_TEST(MemoryFileSystemTest, ListOfAMissingFolderFails)
{
  // Arrange
  const auto files = MemoryFileSystem {};

  // Act / Assert
  EXPECT_FALSE(files.List("/missing").has_value());
}

//! No path is a file and a folder at once.
NOLINT_TEST(MemoryFileSystemTest, AddRefusesAPathThatIsBothAFileAndAFolder)
{
  auto files = MemoryFileSystem {};
  files.AddFolder("/root/folder");
  files.AddFile("/root/file", "bytes");

  NOLINT_EXPECT_THROW(files.AddFile("/root/folder", "x"), std::system_error);
  NOLINT_EXPECT_THROW(files.AddFile("/root/file/x", "x"), std::system_error);
  NOLINT_EXPECT_THROW(files.AddFolder("/root/file"), std::system_error);
  NOLINT_EXPECT_THROW(files.AddFolder("/root/file/x"), std::system_error);

  EXPECT_EQ(files.KindOf("/root/folder"), PathKind::kFolder);
  EXPECT_EQ(files.KindOf("/root/file"), PathKind::kFile);
  EXPECT_EQ(files.KindOf("/root/file/x"), PathKind::kNone);
}

//=== Publish ===-------------------------------------------------------------//

//! A publication dropped without a commit leaves the destination as it was.
NOLINT_TEST(MemoryFileSystemTest, PublishWithoutCommitChangesNothing)
{
  auto files = MemoryFileSystem {};
  files.AddFile("/root/old.bin", "old");

  for (const auto* const path : { "/root/old.bin", "/root/new.bin" }) {
    const auto publication = files.Publish(path);
    ASSERT_TRUE(publication);
    ASSERT_TRUE((*publication)->Write(BytesOf("written")));
    ASSERT_TRUE((*publication)->Flush());
  }

  EXPECT_EQ(TextOf(files, "/root/old.bin"), "old");
  EXPECT_EQ(files.KindOf("/root/new.bin"), PathKind::kNone);
}

//! A commit replaces the file whole, with what was written and patched, and
//! creates the parent folders.
NOLINT_TEST(MemoryFileSystemTest, CommitReplacesTheFile)
{
  auto files = MemoryFileSystem {};
  files.AddFile("/root/a.bin", "an older and longer content");

  for (const auto* const path : { "/root/a.bin", "/root/new/b.bin" }) {
    const auto publication = files.Publish(path);
    ASSERT_TRUE(publication);
    ASSERT_TRUE((*publication)->Write(BytesOf("new")));
    ASSERT_TRUE((*publication)->PatchAt(serio::ByteOffset { 0 }, BytesOf("N")));
    EXPECT_EQ((*publication)->Position(), serio::ByteOffset { 3 });
    ASSERT_TRUE((*publication)->Commit());
  }

  EXPECT_EQ(TextOf(files, "/root/a.bin"), "New");
  EXPECT_EQ(TextOf(files, "/root/new/b.bin"), "New");
  EXPECT_EQ(files.KindOf("/root/new"), PathKind::kFolder);
}

//! A commit spends its publication: nothing is written or committed after it.
NOLINT_TEST(MemoryFileSystemTest, SpentPublicationRefusesEveryCall)
{
  auto files = MemoryFileSystem {};
  const auto publication = files.Publish("/root/a.bin");
  ASSERT_TRUE(publication);
  ASSERT_TRUE((*publication)->Write(BytesOf("first")));
  ASSERT_TRUE((*publication)->Commit());

  const auto written = (*publication)->Write(BytesOf("second"));
  const auto patched
    = (*publication)->PatchAt(serio::ByteOffset { 0 }, BytesOf("F"));
  const auto flushed = (*publication)->Flush();
  const auto committed = (*publication)->Commit();

  ASSERT_FALSE(written);
  EXPECT_EQ(written.error(), std::errc::bad_file_descriptor);
  ASSERT_FALSE(patched);
  EXPECT_EQ(patched.error(), std::errc::bad_file_descriptor);
  ASSERT_FALSE(flushed);
  EXPECT_EQ(flushed.error(), std::errc::bad_file_descriptor);
  ASSERT_FALSE(committed);
  EXPECT_EQ(committed.error(), std::errc::bad_file_descriptor);
  EXPECT_EQ((*publication)->Position(), serio::ByteOffset { 0 });
  EXPECT_EQ(TextOf(files, "/root/a.bin"), "first");
}

//! A folder cannot be published over, whether it is there from the start or
//! appears before the commit.
NOLINT_TEST(MemoryFileSystemTest, PublishRefusesAFolder)
{
  auto files = MemoryFileSystem {};
  files.AddFolder("/root/folder");
  const auto publication = files.Publish("/root/later");
  ASSERT_TRUE(publication);
  files.AddFolder("/root/later");

  const auto refused = files.Publish("/root/folder");
  const auto committed = (*publication)->Commit();

  ASSERT_FALSE(refused);
  EXPECT_EQ(refused.error(), serio::Error::kIsDirectory);
  ASSERT_FALSE(committed);
  EXPECT_EQ(committed.error(), serio::Error::kIsDirectory);
  EXPECT_EQ(files.KindOf("/root/later"), PathKind::kFolder);
}

//! A file has nothing below it, so nothing is published there.
NOLINT_TEST(MemoryFileSystemTest, PublishRefusesAPathBelowAFile)
{
  auto files = MemoryFileSystem {};
  files.AddFile("/root/file", "bytes");

  const auto refused = files.Publish("/root/file/a.bin");

  ASSERT_FALSE(refused);
  EXPECT_EQ(refused.error(), std::errc::not_a_directory);
}

//! A destination told to fail refuses a new publication, and the commit of one
//! already started, which it spends.
NOLINT_TEST(MemoryFileSystemTest, FailPublishingAppliesAtPublishAndAtCommit)
{
  auto files = MemoryFileSystem {};
  files.AddFile("/root/a.bin", "old");
  const auto started = files.Publish("/root/a.bin");
  ASSERT_TRUE(started);
  ASSERT_TRUE((*started)->Write(BytesOf("new")));
  files.FailPublishing(
    "/root/a.bin", std::make_error_code(std::errc::no_space_on_device));

  const auto refused = files.Publish("/root/a.bin");
  const auto committed = (*started)->Commit();
  const auto again = (*started)->Commit();

  ASSERT_FALSE(refused);
  EXPECT_EQ(refused.error(), std::errc::no_space_on_device);
  ASSERT_FALSE(committed);
  EXPECT_EQ(committed.error(), std::errc::no_space_on_device);
  ASSERT_FALSE(again);
  EXPECT_EQ(again.error(), std::errc::bad_file_descriptor);
  EXPECT_EQ(TextOf(files, "/root/a.bin"), "old");
}

//=== PublishAsync ===--------------------------------------------------------//

//! An awaited publication replaces the file and creates its folders.
NOLINT_TEST_F(MemoryFileSystemAsyncTest, PublishAsyncReplacesTheFile)
{
  Files().AddFile("/root/a.bin", "an older and longer content");

  EXPECT_TRUE(PublishAsync("/root/a.bin", "new"));
  EXPECT_TRUE(PublishAsync("/root/new/b.bin", "new"));

  EXPECT_EQ(TextOf(Files(), "/root/a.bin"), "new");
  EXPECT_EQ(TextOf(Files(), "/root/new/b.bin"), "new");
}

//! An awaited publication refuses what `Publish` refuses.
NOLINT_TEST_F(MemoryFileSystemAsyncTest, PublishAsyncRefusesWhatPublishRefuses)
{
  Files().AddFolder("/root/folder");
  Files().AddFile("/root/a.bin", "old");
  Files().FailPublishing("/root/a.bin");

  const auto folder = PublishAsync("/root/folder", "new");
  const auto failed = PublishAsync("/root/a.bin", "new");

  ASSERT_FALSE(folder);
  EXPECT_EQ(folder.error(), serio::Error::kIsDirectory);
  ASSERT_FALSE(failed);
  EXPECT_EQ(failed.error(), std::errc::permission_denied);
  EXPECT_EQ(Files().KindOf("/root/folder"), PathKind::kFolder);
  EXPECT_EQ(TextOf(Files(), "/root/a.bin"), "old");
}

//=== Move ===----------------------------------------------------------------//

//! A move renames the file and replaces the one its destination names.
NOLINT_TEST(MemoryFileSystemTest, MoveReplacesTheDestination)
{
  auto files = MemoryFileSystem {};
  files.AddFile("/root/from.bin", "moved");
  files.AddFile("/root/to.bin", "replaced");

  EXPECT_TRUE(files.Move("/root/from.bin", "/root/to.bin"));

  EXPECT_EQ(files.KindOf("/root/from.bin"), PathKind::kNone);
  EXPECT_EQ(TextOf(files, "/root/to.bin"), "moved");
}

//! A move needs a file to move and a folder to move it to.
NOLINT_TEST(MemoryFileSystemTest, MoveNeedsItsSourceAndTheParentFolder)
{
  auto files = MemoryFileSystem {};
  files.AddFile("/root/a.bin", "bytes");

  const auto no_source = files.Move("/root/missing.bin", "/root/b.bin");
  const auto no_parent = files.Move("/root/a.bin", "/missing/a.bin");

  ASSERT_FALSE(no_source);
  EXPECT_EQ(no_source.error(), serio::Error::kNotFound);
  ASSERT_FALSE(no_parent);
  EXPECT_EQ(no_parent.error(), serio::Error::kNotFound);
  EXPECT_EQ(TextOf(files, "/root/a.bin"), "bytes");
}

//! Neither end of a move is a folder.
NOLINT_TEST(MemoryFileSystemTest, MoveRefusesAFolder)
{
  auto files = MemoryFileSystem {};
  files.AddFolder("/root/folder");
  files.AddFile("/root/a.bin", "bytes");

  const auto from_folder = files.Move("/root/folder", "/root/b.bin");
  const auto to_folder = files.Move("/root/a.bin", "/root/folder");

  ASSERT_FALSE(from_folder);
  EXPECT_EQ(from_folder.error(), serio::Error::kIsDirectory);
  ASSERT_FALSE(to_folder);
  EXPECT_EQ(to_folder.error(), serio::Error::kIsDirectory);
  EXPECT_EQ(TextOf(files, "/root/a.bin"), "bytes");
}

//! A file told not to move stays, and so does the destination.
NOLINT_TEST(MemoryFileSystemTest, FailMovingLeavesBothFiles)
{
  auto files = MemoryFileSystem {};
  files.AddFile("/root/from.bin", "from");
  files.AddFile("/root/to.bin", "to");
  files.FailMoving("/root/from.bin");

  const auto moved = files.Move("/root/from.bin", "/root/to.bin");

  ASSERT_FALSE(moved);
  EXPECT_EQ(moved.error(), std::errc::permission_denied);
  EXPECT_EQ(TextOf(files, "/root/from.bin"), "from");
  EXPECT_EQ(TextOf(files, "/root/to.bin"), "to");
}

//=== TryLock ===-------------------------------------------------------------//

//! Shared locks hold together and exclude an exclusive one, until the last is
//! released.
NOLINT_TEST(MemoryFileSystemTest, SharedLocksExcludeAnExclusiveOne)
{
  const auto files = MemoryFileSystem {};
  auto first = files.TryLock("/root/lease", serio::FileLockMode::kShared);
  auto second = files.TryLock("/root/lease", serio::FileLockMode::kShared);
  ASSERT_TRUE(first);
  ASSERT_TRUE(second);

  first->reset();
  const auto refused
    = files.TryLock("/root/lease", serio::FileLockMode::kExclusive);
  second->reset();
  const auto taken
    = files.TryLock("/root/lease", serio::FileLockMode::kExclusive);

  ASSERT_FALSE(refused);
  EXPECT_EQ(refused.error(), std::errc::device_or_resource_busy);
  EXPECT_TRUE(taken);
}

//! An exclusive lock excludes every other of its path, and none of another.
NOLINT_TEST(MemoryFileSystemTest, AnExclusiveLockExcludesEveryOther)
{
  const auto files = MemoryFileSystem {};
  auto held = files.TryLock("/root/lease", serio::FileLockMode::kExclusive);
  ASSERT_TRUE(held);

  const auto shared
    = files.TryLock("/root/lease", serio::FileLockMode::kShared);
  const auto exclusive
    = files.TryLock("/root/lease", serio::FileLockMode::kExclusive);
  const auto other
    = files.TryLock("/root/other", serio::FileLockMode::kExclusive);

  ASSERT_FALSE(shared);
  EXPECT_EQ(shared.error(), std::errc::device_or_resource_busy);
  ASSERT_FALSE(exclusive);
  EXPECT_EQ(exclusive.error(), std::errc::device_or_resource_busy);
  EXPECT_TRUE(other);
  EXPECT_TRUE(files.IsLocked("/root/lease"));

  held->reset();

  EXPECT_FALSE(files.IsLocked("/root/lease"));
  EXPECT_TRUE(files.TryLock("/root/lease", serio::FileLockMode::kShared));
}

//! A lock file is listed, empty, for as long as it is held.
NOLINT_TEST(MemoryFileSystemTest, AHeldLockFileIsListed)
{
  auto files = MemoryFileSystem {};
  files.AddFolder("/root");
  auto held = files.TryLock("/root/lease", serio::FileLockMode::kShared);
  ASSERT_TRUE(held);

  const auto while_held = files.List("/root");
  held->reset();
  const auto released = files.List("/root");

  ASSERT_HAS_VALUE(while_held);
  EXPECT_EQ(*while_held,
    (std::vector<RootEntry> {
      {
        .relative_path = "lease",
        .kind = RootEntryKind::kFile,
        .size = 0U,
      },
    }));
  ASSERT_HAS_VALUE(released);
  EXPECT_TRUE(released->empty());
}

//=== RemoveEmptyFolder and Truncate ===--------------------------------------//

//! Only a folder that holds nothing is removed.
NOLINT_TEST(MemoryFileSystemTest, RemoveEmptyFolderRemovesOnlyAnEmptyFolder)
{
  auto files = MemoryFileSystem {};
  files.AddFolder("/root/empty");
  files.AddFolder("/root/parent/child");
  files.AddFile("/root/full/a.bin", "bytes");
  // Shares the empty folder's name as a prefix; it is not inside it.
  files.AddFile("/root/empty.bin", "bytes");

  const auto removed = files.RemoveEmptyFolder("/root/empty");
  ASSERT_HAS_VALUE(removed);
  EXPECT_TRUE(*removed);
  EXPECT_EQ(files.KindOf("/root/empty"), PathKind::kNone);

  for (const auto* const kept :
    { "/root/parent", "/root/full", "/root/full/a.bin", "/root/missing" }) {
    const auto kind = files.KindOf(kept);
    const auto result = files.RemoveEmptyFolder(kept);
    ASSERT_HAS_VALUE(result) << kept;
    EXPECT_FALSE(*result) << kept;
    EXPECT_EQ(files.KindOf(kept), kind) << kept;
  }
}

//! A longer file is cut, a shorter one stays, and a missing one is an error.
NOLINT_TEST(MemoryFileSystemTest, TruncateCutsOnlyALongerFile)
{
  auto files = MemoryFileSystem {};
  files.AddFile("/root/long.data", "0123456789");
  files.AddFile("/root/short.data", "01");

  EXPECT_TRUE(files.Truncate("/root/long.data", serio::ByteCount { 4 }));
  EXPECT_TRUE(files.Truncate("/root/short.data", serio::ByteCount { 4 }));
  const auto missing
    = files.Truncate("/root/missing.data", serio::ByteCount { 4 });

  EXPECT_EQ(TextOf(files, "/root/long.data"), "0123");
  EXPECT_EQ(TextOf(files, "/root/short.data"), "01");
  ASSERT_FALSE(missing);
  EXPECT_EQ(missing.error(), std::errc::no_such_file_or_directory);
  EXPECT_EQ(files.KindOf("/root/missing.data"), PathKind::kNone);
}

//=== OpenData ===------------------------------------------------------------//

//! A data file is created when missing and kept when not; a write past its end
//! leaves zeros in the gap, and an empty write changes nothing.
NOLINT_TEST_F(MemoryFileSystemAsyncTest, OpenDataWritesTheStoredFile)
{
  Files().AddFile("/root/a.data", "0123");
  auto kept = Files().OpenData(Loop().Driver(), "/root/a.data");
  auto created = Files().OpenData(Loop().Driver(), "/root/new/b.data");
  ASSERT_TRUE(kept);
  ASSERT_TRUE(created);

  EXPECT_TRUE(kept->WriteAt(serio::ByteOffset { 6 }, BytesOf("67")));
  EXPECT_TRUE(created->WriteAt(serio::ByteOffset { 9 }, {}));

  EXPECT_EQ(TextOf(Files(), "/root/a.data"),
    std::string("0123\0\0"
                "67",
      8));
  EXPECT_EQ(Files().KindOf("/root/new/b.data"), PathKind::kFile);
  EXPECT_EQ(Files().SizeOf("/root/new/b.data"), serio::ByteCount { 0 });
}

//! A folder is not a data file.
NOLINT_TEST_F(MemoryFileSystemAsyncTest, OpenDataRefusesAFolder)
{
  Files().AddFolder("/root/folder");

  const auto device = Files().OpenData(Loop().Driver(), "/root/folder");

  ASSERT_FALSE(device);
  EXPECT_EQ(device.error(), serio::Error::kIsDirectory);
  EXPECT_EQ(Files().KindOf("/root/folder"), PathKind::kFolder);
}

//! Data writes told to fail fail, on a device opened before or after, and
//! leave the file as it was.
NOLINT_TEST_F(MemoryFileSystemAsyncTest, FailDataWritesLeavesTheFile)
{
  Files().AddFile("/root/a.data", "0123");
  auto device = Files().OpenData(Loop().Driver(), "/root/a.data");
  ASSERT_TRUE(device);
  Files().FailDataWrites("/root/a.data");

  const auto written = device->WriteAt(serio::ByteOffset { 0 }, BytesOf("x"));

  ASSERT_FALSE(written);
  EXPECT_EQ(written.error(), serio::Error::kNoSpace);
  EXPECT_EQ(TextOf(Files(), "/root/a.data"), "0123");
}

//! A device whose file was removed or moved fails; it never creates the file
//! again.
NOLINT_TEST_F(MemoryFileSystemAsyncTest, DataWritesNeverRecreateTheFile)
{
  Files().AddFile("/root/removed.data", "0123");
  Files().AddFile("/root/moved.data", "0123");
  auto removed = Files().OpenData(Loop().Driver(), "/root/removed.data");
  auto moved = Files().OpenData(Loop().Driver(), "/root/moved.data");
  ASSERT_TRUE(removed);
  ASSERT_TRUE(moved);
  ASSERT_TRUE(Files().Remove("/root/removed.data"));
  ASSERT_TRUE(Files().Move("/root/moved.data", "/root/kept.data"));

  const auto after_remove
    = removed->WriteAt(serio::ByteOffset { 0 }, BytesOf("x"));
  const auto after_move = moved->WriteAt(serio::ByteOffset { 0 }, BytesOf("x"));
  const auto reserved = removed->Reserve(serio::ByteCount { 16 });

  ASSERT_FALSE(after_remove);
  EXPECT_EQ(after_remove.error(), serio::Error::kNotFound);
  ASSERT_FALSE(after_move);
  EXPECT_EQ(after_move.error(), serio::Error::kNotFound);
  ASSERT_FALSE(reserved);
  EXPECT_EQ(reserved.error(), serio::Error::kNotFound);
  EXPECT_EQ(Files().KindOf("/root/removed.data"), PathKind::kNone);
  EXPECT_EQ(Files().KindOf("/root/moved.data"), PathKind::kNone);
  EXPECT_EQ(TextOf(Files(), "/root/kept.data"), "0123");
}

//! An offset whose end does not fit a file is refused, not wrapped.
NOLINT_TEST_F(MemoryFileSystemAsyncTest, DataWritesRefuseAnEndPastAnyFile)
{
  Files().AddFile("/root/a.data", "0123");
  auto device = Files().OpenData(Loop().Driver(), "/root/a.data");
  ASSERT_TRUE(device);
  constexpr auto kLast = std::numeric_limits<uint64_t>::max();

  const auto written
    = device->WriteAt(serio::ByteOffset { kLast }, BytesOf("wraps"));

  ASSERT_FALSE(written);
  EXPECT_EQ(written.error(), std::errc::value_too_large);
  EXPECT_EQ(TextOf(Files(), "/root/a.data"), "0123");
}

//=== Links ===---------------------------------------------------------------//

//! A path below a link has its canonical spelling below the link's target, as
//! far as links lead; a path that only starts with a link's name does not.
NOLINT_TEST(MemoryFileSystemTest, CanonicalResolvesLinks)
{
  auto files = MemoryFileSystem {};
  files.AddLink("/project/link", "/shared/second");
  files.AddLink("/shared/second", "/real");
  const auto canonical
    = [&files](const std::filesystem::path& path) -> std::string {
    return files.Canonical(path).generic_string();
  };

  EXPECT_EQ(canonical("/project/link"), "/real");
  EXPECT_EQ(canonical("/project/link/a.bin"), "/real/a.bin");
  EXPECT_EQ(canonical("/project/linked/a.bin"), "/project/linked/a.bin");
  EXPECT_EQ(canonical("/project/x/../link/./a.bin"), "/real/a.bin");
  EXPECT_EQ(files.KindOf("/project"), PathKind::kFolder);
}

} // namespace
