//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <tuple>
#include <vector>

#include <Oxygen/Engine/Scripting/ScriptFileChanges.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedTempDir.h>

namespace {

using oxygen::scripting::ScriptFileChanges;
using ::testing::ElementsAre;
using ::testing::IsEmpty;

class ScriptFileChangesTest : public ::testing::Test {
protected:
  [[nodiscard]] auto Add(const std::string_view relative) const
    -> std::filesystem::path
  {
    const auto path = folder_.File(relative);
    std::ofstream { path } << "return 1";
    return path;
  }

  //! Gives a file another time, as if it was saved again.
  static auto Save(const std::filesystem::path& path) -> void
  {
    std::filesystem::last_write_time(path,
      std::filesystem::last_write_time(path) + std::chrono::seconds { 1 });
  }

  [[nodiscard]] auto Folder() const -> const std::filesystem::path&
  {
    return folder_.Path();
  }

private:
  oxygen::testing::ScopedTempDir folder_;
};

NOLINT_TEST_F(ScriptFileChangesTest, SavedScriptIsFoundOnce)
{
  const auto crane = Add("harbour/crane.luau");
  std::ignore = Add("lamp.lua");
  const auto notes = Add("notes.txt");
  auto changes = ScriptFileChanges { { Folder() } };
  EXPECT_THAT(changes.Look(), IsEmpty());

  Save(crane);
  Save(notes);
  EXPECT_THAT(changes.Look(), ElementsAre(crane));
  EXPECT_THAT(changes.Look(), IsEmpty());
}

//! As when another version is checked out.
NOLINT_TEST_F(ScriptFileChangesTest, SavedScriptIsFoundWhileFoldersGo)
{
  const auto crane = Add("m/crane.luau");
  std::ignore = Add("a/old/ship.luau");
  std::ignore = Add("z/old/quay.luau");
  auto changes = ScriptFileChanges { { Folder() } };
  std::ignore = changes.Look();

  Save(crane);
  std::filesystem::remove_all(Folder() / "a");
  std::filesystem::remove_all(Folder() / "z");
  EXPECT_THAT(changes.Look(), ElementsAre(crane));
}

NOLINT_TEST_F(ScriptFileChangesTest, FolderThatIsGoneHidesNoOther)
{
  std::ignore = Add("first/ship.luau");
  const auto crane = Add("second/crane.luau");
  auto changes
    = ScriptFileChanges { { Folder() / "first", Folder() / "second" } };
  std::ignore = changes.Look();

  std::filesystem::remove_all(Folder() / "first");
  Save(crane);
  EXPECT_THAT(changes.Look(), ElementsAre(crane));
}

NOLINT_TEST_F(ScriptFileChangesTest, ScriptThatComesBackIsFoundWhenItDiffers)
{
  const auto crane = Add("harbour/crane.luau");
  auto changes = ScriptFileChanges { { Folder() } };
  std::ignore = changes.Look();

  std::filesystem::remove_all(Folder() / "harbour");
  EXPECT_THAT(changes.Look(), IsEmpty());

  std::ignore = Add("harbour/crane.luau");
  Save(crane);
  EXPECT_THAT(changes.Look(), ElementsAre(crane));
}

} // namespace
