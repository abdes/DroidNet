//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <filesystem>
#include <fstream>

#include <Oxygen/Config/Workspace.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TempDirTest.h>

namespace {

using oxygen::Workspace;
using oxygen::WorkspaceFolder;

class WorkspaceTest : public oxygen::testing::TempDirTest {
protected:
  [[nodiscard]] auto Harbour() const -> Workspace
  {
    return Workspace { TempDir() / "harbour" };
  }
};

//! A plain name is in the folder, and a full path is that file.
NOLINT_TEST_F(WorkspaceTest, FilesArePlainNamesAndFullPaths)
{
  const auto full = TempDir() / "dev-scripts" / "god-mode.txt";

  const auto plain = Harbour().PathOf(WorkspaceFolder::kScripts, "a.txt");
  ASSERT_HAS_VALUE(plain);
  EXPECT_EQ(*plain, TempDir() / "harbour" / "scripts" / "a.txt");

  const auto elsewhere = Harbour().PathOf(WorkspaceFolder::kScripts, full);
  ASSERT_HAS_VALUE(elsewhere);
  EXPECT_EQ(*elsewhere, full);
}

//! What is neither is refused, and the reason names the folder.
NOLINT_TEST_F(WorkspaceTest, RefusesAFileThatIsNeither)
{
  const auto folder = Harbour().Folder(WorkspaceFolder::kScripts).string();

  for (const auto* name :
    { "", ".", "..", "../try.txt", "sub/try.txt", "./try.txt" }) {
    const auto file = Harbour().PathOf(WorkspaceFolder::kScripts, name);
    ASSERT_FALSE(file.has_value()) << name;
    EXPECT_TRUE(file.error().contains(folder)) << name;
  }
}

//! Without a workspace, a path means what it has always meant, and there is no
//! place for a new file.
NOLINT_TEST_F(WorkspaceTest, AProgramCanHaveNone)
{
  const auto none = Workspace { {} };

  const auto file = none.PathOf(WorkspaceFolder::kScripts, "../try.txt");
  ASSERT_HAS_VALUE(file);
  EXPECT_EQ(*file, std::filesystem::path("../try.txt"));
  EXPECT_TRUE(none.Folder(WorkspaceFolder::kScripts).empty());
  EXPECT_FALSE(none.NewFile(WorkspaceFolder::kLogs, ".log").has_value());
}

//! A new path is in its folder and has the ending. Nothing is made.
NOLINT_TEST_F(WorkspaceTest, ANewPathMakesNothing)
{
  const auto path = Harbour().NewPath(WorkspaceFolder::kCaptures, "-crane.png");

  EXPECT_EQ(path.parent_path(), TempDir() / "harbour" / "captures");
  EXPECT_TRUE(path.filename().string().ends_with("-crane.png"));
  EXPECT_FALSE(std::filesystem::exists(TempDir() / "harbour"));
}

//! Whoever asks for a new file has one of their own, also in the same second.
NOLINT_TEST_F(WorkspaceTest, NoTwoCallersGetTheSameFile)
{
  const auto first = Harbour().NewFile(WorkspaceFolder::kLogs, ".log");
  const auto second = Harbour().NewFile(WorkspaceFolder::kLogs, ".log");

  ASSERT_HAS_VALUE(first);
  ASSERT_HAS_VALUE(second);
  EXPECT_NE(*first, *second);
  for (const auto& file : { *first, *second }) {
    EXPECT_TRUE(std::filesystem::is_empty(file));
    EXPECT_EQ(file.parent_path(), TempDir() / "harbour" / "logs");
    EXPECT_EQ(file.extension(), ".log");
  }
}

NOLINT_TEST_F(WorkspaceTest, AFileThatCannotBeMadeIsAnError)
{
  std::ofstream(TempDir() / "harbour") << "not a folder";

  EXPECT_FALSE(Harbour().NewFile(WorkspaceFolder::kLogs, ".log").has_value());
}

} // namespace
