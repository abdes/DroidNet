//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>

#include <nlohmann/json.hpp>

#include <Oxygen/Content/ContentMounts.h>
#include <Oxygen/Player/LaunchFile.h>
#include <Oxygen/Player/PlayerConfig.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TempDirTest.h>

namespace {

using nlohmann::json;
using oxygen::content::ContentMount;
using oxygen::player::LaunchFile;
using oxygen::player::PlayerConfig;

//! A launch file that is right, with the fields of `more` added.
auto Launch(const std::string_view more = "{}") -> std::string
{
  auto launch = json::parse(R"({
    "schema_version": 6,
    "mounts": ["cooked"],
    "scene": "/Scenes/Harbour.oscene"
  })");
  launch.update(json::parse(more));
  return launch.dump();
}

class LaunchFileTest : public oxygen::testing::TempDirTest {
protected:
  void SetUp() override
  {
    std::filesystem::create_directories(TempDir() / "scripts");
  }

  [[nodiscard]] auto Write(const std::string_view text) const -> LaunchFile
  {
    const auto path = TempDir() / "launch.json";
    std::ofstream(path, std::ios::binary) << text;
    return LaunchFile(path);
  }
};

//! Paths are relative to the file, and a later mount has precedence.
NOLINT_TEST_F(LaunchFileTest, SaysWhatToPlay)
{
  const auto content
    = Write(Launch(R"({ "mounts": ["base.pak", "cooked"] })")).ReadContent();

  ASSERT_HAS_VALUE(content);
  EXPECT_EQ(content->scene, "/Scenes/Harbour.oscene");
  ASSERT_EQ(content->mounts.size(), 2U);
  EXPECT_EQ(content->mounts[0].kind, ContentMount::Kind::kPakFile);
  EXPECT_EQ(
    content->mounts[0].path, (TempDir() / "base.pak").lexically_normal());
  EXPECT_EQ(content->mounts[1].kind, ContentMount::Kind::kLooseCookedRoot);
  EXPECT_EQ(content->mounts[1].path, (TempDir() / "cooked").lexically_normal());
}

//! Each "play" sees what a launcher has written since the last one.
NOLINT_TEST_F(LaunchFileTest, EveryReadSeesTheFileAsItIs)
{
  const auto file = Write(Launch());
  static_cast<void>(Write(Launch(R"({ "scene": "/Scenes/Mine.oscene" })")));

  const auto content = file.ReadContent();

  ASSERT_HAS_VALUE(content);
  EXPECT_EQ(content->scene, "/Scenes/Mine.oscene");
}

//! A game with one level names none, and nothing is recorded unasked.
NOLINT_TEST_F(LaunchFileTest, NamesTheLevelsThatFollowInTheirOrder)
{
  const auto one = Write(Launch()).ReadContent();
  ASSERT_HAS_VALUE(one);
  EXPECT_TRUE(one->next_levels.empty());

  const auto file = Write(Launch(R"({
    "next_levels": [
      { "scene": "/Scenes/Bravo.oscene" },
      { "scene": "/Scenes/City.oscene", "loading_screen": "/Scenes/Boat.oscene" }
    ],
    "recording": true
  })"));
  const auto three = file.ReadContent();
  ASSERT_HAS_VALUE(three);
  using oxygen::player::Level;
  EXPECT_EQ(three->next_levels,
    (std::vector {
      Level { .scene = "/Scenes/Bravo.oscene", .loading_screen = {} },
      Level {
        .scene = "/Scenes/City.oscene",
        .loading_screen = "/Scenes/Boat.oscene",
      },
    }));
  const auto config = file.ReadConfig();
  ASSERT_HAS_VALUE(config);
  EXPECT_TRUE(config->recording);
}

NOLINT_TEST_F(LaunchFileTest, SaysHowThePlayerIsSetUp)
{
  const auto config = Write(Launch(R"({
    "source_mounts": { "Content": "scripts" },
    "window": { "title": "Level", "mode": "borderless", "width": 1600,
                "height": 900 },
    "control": { "port": 4711, "exit_when_owner_leaves": true }
  })"))
                        .ReadConfig();

  ASSERT_HAS_VALUE(config);
  EXPECT_EQ(config->window.title, "Level");
  EXPECT_EQ(config->window.mode, PlayerConfig::Window::Mode::kBorderless);
  EXPECT_EQ(config->window.width, 1600U);
  EXPECT_EQ(config->window.height, 900U);
  ASSERT_TRUE(config->source_mounts.contains("Content"));
  EXPECT_EQ(config->source_mounts.at("Content"),
    (TempDir() / "scripts").lexically_normal());
  ASSERT_HAS_VALUE(config->control);
  EXPECT_EQ(config->control->port, 4711U);
  EXPECT_TRUE(config->control->exit_when_owner_leaves);
}

//! Only the content and the scene are needed.
NOLINT_TEST_F(LaunchFileTest, TheConfigurationIsOptional)
{
  const auto config = Write(Launch()).ReadConfig();

  ASSERT_HAS_VALUE(config);
  EXPECT_EQ(config->window.mode, PlayerConfig::Window::Mode::kWindowed);
  EXPECT_TRUE(config->source_mounts.empty());
  EXPECT_FALSE(config->control.has_value());
}

//! A file that is wrong can neither be played nor set a player up, and the
//! message says where to look.
NOLINT_TEST_F(LaunchFileTest, AWrongFileIsRefusedWithThePlace)
{
  struct Wrong {
    std::string_view fields;
    std::string_view place;
  };
  constexpr auto kWrong = std::array {
    Wrong {
      .fields = R"({ "schema_version": 5 })",
      .place = "/schema_version",
    },
    Wrong { .fields = R"({ "mounts": [] })", .place = "/mounts" },
    Wrong { .fields = R"({ "scene": "A.oscene" })", .place = "/scene" },
    Wrong {
      .fields = R"({ "source_mounts": ["scripts"] })",
      .place = "/source_mounts",
    },
    Wrong {
      .fields = R"({ "window": { "width": "wide" } })",
      .place = "/window/width",
    },
    Wrong { .fields = R"({ "fullscreen": true })", .place = "fullscreen" },
  };
  for (const auto& [fields, place] : kWrong) {
    SCOPED_TRACE(fields);
    const auto file = Write(Launch(fields));

    const auto content = file.ReadContent();
    ASSERT_FALSE(content.has_value());
    EXPECT_TRUE(content.error().contains(place)) << content.error();
    EXPECT_FALSE(file.ReadConfig().has_value());
  }
}

//! Variables are kept in the workspace, or set with `--cvar`. The launch file
//! is not a third place for them.
NOLINT_TEST_F(LaunchFileTest, ItSetsNoVariables)
{
  for (const auto* window :
    { R"({ "vsync": false })", R"({ "frame_cap": 60 })" }) {
    SCOPED_TRACE(window);

    EXPECT_FALSE(Write(Launch(std::string(R"({ "window": )") + window + " }"))
        .ReadConfig()
        .has_value());
  }
}

NOLINT_TEST_F(LaunchFileTest, TextThatIsNotJsonIsRefused)
{
  EXPECT_FALSE(Write("{ not json").ReadContent().has_value());
}

NOLINT_TEST_F(LaunchFileTest, ASourceMountMustBeAFolder)
{
  const auto config
    = Write(Launch(R"({ "source_mounts": { "Content": "nowhere" } })"))
        .ReadConfig();

  ASSERT_FALSE(config.has_value());
  EXPECT_TRUE(config.error().contains("Content"));
  EXPECT_TRUE(config.error().contains("nowhere"));
}

//! Content that is not there yet is no mistake of the file: mounting it says
//! what is missing, and the player stays.
NOLINT_TEST_F(LaunchFileTest, MissingContentIsNotItsBusiness)
{
  EXPECT_TRUE(
    Write(Launch(R"({ "mounts": ["absent.pak"] })")).ReadContent().has_value());
}

NOLINT_TEST_F(LaunchFileTest, AMissingFileIsNamed)
{
  const auto config = LaunchFile(TempDir() / "missing.json").ReadConfig();

  ASSERT_FALSE(config.has_value());
  EXPECT_TRUE(config.error().contains("missing.json"));
}

} // namespace
