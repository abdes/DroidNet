//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <filesystem>
#include <utility>

#include <Oxygen/Base/Filesystem.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Config/PathFinderConfig.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedTempDir.h>

namespace {

using oxygen::PathFinder;
using oxygen::PathFinderConfig;
using oxygen::WorkspaceFolder;

//! A full path on every platform.
auto Root() -> std::filesystem::path
{
  return std::filesystem::current_path() / "games";
}

auto FinderFor(PathFinderConfig::Builder&& builder) -> PathFinder
{
  return PathFinder { std::move(builder).BuildShared(), Root() };
}

//! A relative path is in the folder of the engine, and a full path is that
//! file.
NOLINT_TEST(PathFinderTest, RelativePathsAreInTheEngineRoot)
{
  const auto finder
    = FinderFor(PathFinderConfig::Create().WithEngineRoot(Root() / "engine"));
  const auto full = Root() / "elsewhere" / "crane.png";

  EXPECT_EQ(finder.EngineRoot(), Root() / "engine");
  EXPECT_EQ(finder.ResolvePath("art/crane.png"),
    Root() / "engine" / "art" / "crane.png");
  EXPECT_EQ(finder.ResolvePath(full), full);
}

NOLINT_TEST(PathFinderTest, TheWorkingDirectoryIsTheDefaultEngineRoot)
{
  const auto finder = FinderFor(PathFinderConfig::Create());

  EXPECT_EQ(finder.EngineRoot(), Root());
}

//! Every file that the engine reads can be moved, and follows the engine.
NOLINT_TEST(PathFinderTest, TheFilesOfTheEngineAreInItsRoot)
{
  const auto finder = FinderFor(PathFinderConfig::Create()
      .WithShaderLibraryPath("shaders.bin")
      .WithEngineContentPakPath("engine.pak")
      .WithScriptBytecodeCachePath("scripts.bin")
      .WithCVarsArchivePath("cvars.json"));

  EXPECT_EQ(finder.ShaderLibraryPath(), Root() / "shaders.bin");
  EXPECT_EQ(finder.EngineContentPakPath(), Root() / "engine.pak");
  EXPECT_EQ(finder.ScriptBytecodeCachePath(), Root() / "scripts.bin");
  EXPECT_EQ(finder.CVarsArchivePath(), Root() / "cvars.json");
}

NOLINT_TEST(PathFinderTest, SourceMountsAreFoldersInTheEngineRoot)
{
  const auto finder = FinderFor(PathFinderConfig::Create()
      .WithSourceMount("Game", "old")
      .WithSourceMount("Game", "content")
      .WithSourceMount("Shared", Root() / "elsewhere"));

  EXPECT_EQ(finder.SourceMounts(),
    (PathFinderConfig::SourceMountTable {
      { "Game", Root() / "content" },
      { "Shared", Root() / "elsewhere" },
    }));
}

//! A host changes one path of a configuration, and the others stay.
NOLINT_TEST(PathFinderTest, ABuilderKeepsWhatItDoesNotChange)
{
  const auto config = PathFinderConfig::Create()
                        .WithEngineRoot(Root() / "engine")
                        .WithUserDataFolder(Root() / "user")
                        .WithWorkspace("harbour")
                        .WithSourceMount("Game", "content")
                        .Build();

  const auto finder = FinderFor(
    PathFinderConfig::Builder(config).WithWorkspace(Root() / "run-17"));

  EXPECT_EQ(finder.Workspace().Root(), Root() / "run-17");
  EXPECT_EQ(finder.EngineRoot(), Root() / "engine");
  EXPECT_EQ(finder.UserDataFolder(), Root() / "user");
  EXPECT_TRUE(finder.SourceMounts().contains("Game"));
}

//! Unless a program says otherwise, the system says where the user's data is.
NOLINT_TEST(PathFinderTest, TheUserDataFolderIsTheSystems)
{
  const auto finder = FinderFor(PathFinderConfig::Create());

  EXPECT_EQ(finder.UserDataFolder(), oxygen::base::UserDataFolder());
  EXPECT_EQ(finder.ControlFolder(),
    oxygen::base::UserRuntimeFolder() / "Oxygen" / "control");
}

//! Each game has folders of its own, and its variables are in its settings.
NOLINT_TEST(PathFinderTest, EveryFolderIsInTheWorkspace)
{
  const auto harbour
    = FinderFor(PathFinderConfig::Create().WithWorkspace(Root() / "harbour"));
  const auto mine
    = FinderFor(PathFinderConfig::Create().WithWorkspace(Root() / "mine"));

  EXPECT_EQ(harbour.Workspace().Folder(WorkspaceFolder::kScripts),
    Root() / "harbour" / "scripts");
  EXPECT_EQ(mine.Workspace().Folder(WorkspaceFolder::kCaptures),
    Root() / "mine" / "captures");
  EXPECT_EQ(
    harbour.CVarsArchivePath(), Root() / "harbour" / "settings" / "cvars.json");
}

//! Two games have two folders, in the same profile, under the engine's name.
NOLINT_TEST(PathFinderTest, EachGameHasItsOwnFolderInTheProfile)
{
  const auto harbour = FinderFor(PathFinderConfig::Create().WithWorkspace(
    PathFinderConfig::DefaultWorkspace("harbour")));
  const auto mine = FinderFor(PathFinderConfig::Create().WithWorkspace(
    PathFinderConfig::DefaultWorkspace("mine")));

  EXPECT_TRUE(harbour.Workspace().Root().is_absolute());
  EXPECT_NE(harbour.Workspace().Root(), mine.Workspace().Root());
  EXPECT_EQ(harbour.Workspace().Root(),
    harbour.UserDataFolder() / "Oxygen/games/harbour");
}

//! Everything of the user follows the folder that a program or a test gives.
NOLINT_TEST(PathFinderTest, TheUserDataFolderCanBeAnotherOne)
{
  const auto finder = FinderFor(
    PathFinderConfig::Create().WithUserDataFolder(Root()).WithWorkspace(
      "Fight Club Studio/Harbour"));

  EXPECT_EQ(
    finder.Workspace().Root(), Root() / "Fight Club Studio" / "Harbour");
  EXPECT_EQ(finder.ControlFolder(), Root() / "Oxygen" / "control");
}

//! A host that sets the path of the variables itself keeps it.
NOLINT_TEST(PathFinderTest, AnExplicitVariablesPathWins)
{
  const auto path = Root() / "elsewhere.json";
  const auto finder = FinderFor(PathFinderConfig::Create()
      .WithWorkspace(Root() / "harbour")
      .WithCVarsArchivePath(path));

  EXPECT_EQ(finder.CVarsArchivePath(), path);
}

//! With a full path, as from `--workspace`, nothing is left in the user's
//! folder.
NOLINT_TEST(PathFinderTest, AWorkspaceWithAFullPathHoldsEverything)
{
  const auto run = Root() / "out" / "run-17";
  const auto finder = FinderFor(PathFinderConfig::Create()
      .WithUserDataFolder(Root() / "user")
      .WithWorkspace(run));

  EXPECT_EQ(finder.CVarsArchivePath(), run / "settings" / "cvars.json");
  for (const auto folder : {
         WorkspaceFolder::kSettings,
         WorkspaceFolder::kLogs,
         WorkspaceFolder::kScripts,
         WorkspaceFolder::kCaptures,
       }) {
    EXPECT_EQ(finder.Workspace().Folder(folder).parent_path(), run);
  }
}

//! Asking where something is does not make a folder.
NOLINT_TEST(PathFinderTest, NoFolderIsMade)
{
  const oxygen::testing::ScopedTempDir user;
  const auto finder = FinderFor(PathFinderConfig::Create()
      .WithUserDataFolder(user.Path())
      .WithWorkspace(PathFinderConfig::DefaultWorkspace("harbour")));

  static_cast<void>(finder.Workspace().Folder(WorkspaceFolder::kSettings));
  static_cast<void>(
    finder.Workspace().PathOf(WorkspaceFolder::kScripts, "a.txt"));
  static_cast<void>(finder.Workspace().NewPath(WorkspaceFolder::kLogs, ".log"));
  static_cast<void>(finder.CVarsArchivePath());

  EXPECT_TRUE(std::filesystem::is_empty(user.Path()));
}

//! A program without a workspace has no folders.
NOLINT_TEST(PathFinderTest, WithoutAWorkspaceThereAreNoFolders)
{
  const auto finder = FinderFor(PathFinderConfig::Create());

  EXPECT_TRUE(finder.Workspace().Root().empty());
  EXPECT_TRUE(finder.Workspace().Folder(WorkspaceFolder::kScripts).empty());
}

} // namespace
