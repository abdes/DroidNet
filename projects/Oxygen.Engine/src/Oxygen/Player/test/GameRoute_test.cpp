//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include <Oxygen/Player/GameContent.h>
#include <Oxygen/Player/GameRoute.h>
#include <Oxygen/Replay/Recording.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using nlohmann::json;
using oxygen::player::FromSceneStart;
using oxygen::player::GameContent;
using oxygen::player::GameRoute;
using oxygen::player::Level;
using oxygen::player::PlaceOf;
using oxygen::player::ToSceneStart;

//! An island and a city, with the same cutscene after each of them.
auto MakeGame() -> GameContent
{
  return {
    .mounts = {},
    .scene = "/Island",
    .next_levels = {
      { .scene = "/Bravo", .loading_screen = {} },
      { .scene = "/City", .loading_screen = "/Loading" },
      { .scene = "/Bravo", .loading_screen = {} },
    },
  };
}

auto Gold(const int amount) -> json
{
  auto brought = json::object();
  brought["gold"] = amount;
  return brought;
}

//! Goes from the first scene to the last, as a player does. In each level they
//! win something else.
auto PlayThrough(const GameContent& game) -> std::vector<GameRoute::Stop>
{
  constexpr auto kFarTooMany = 20;
  auto route = GameRoute {};
  route.Arrive({ .scene = game.scene, .place = PlaceOf(game, game.scene) });
  auto stops = std::vector { route.Present() };
  for (auto i = 1; i < kFarTooMany; ++i) {
    if (!route.Next() && !route.Win(game.next_levels, Gold(i))) {
      break;
    }
    route.Arrive(*route.Next());
    stops.push_back(route.Present());
  }
  return stops;
}

//! The same scene can be in a game twice, and the way does not go in circles.
NOLINT_TEST(GameRouteTest, GoesThroughAllLevelsAndEnds)
{
  auto scenes = std::vector<std::string> {};
  for (const auto& stop : PlayThrough(MakeGame())) {
    scenes.push_back(stop.scene);
  }
  EXPECT_EQ(scenes,
    (std::vector<std::string> {
      "/Island", "/Bravo", "/Loading", "/City", "/Bravo" }));
}

//! What a level gives goes through the loading screen to the next level.
NOLINT_TEST(GameRouteTest, LoadingScreenHandsOnWhatItGot)
{
  const auto stops = PlayThrough(MakeGame());
  ASSERT_EQ(stops.size(), 5U);
  EXPECT_EQ(stops[1].brought, Gold(1));
  EXPECT_EQ(stops[2].brought, Gold(2));
  EXPECT_EQ(stops[2].loads, "/City");
  EXPECT_EQ(stops[3].brought, Gold(2));
  EXPECT_TRUE(stops[3].loads.empty());
}

//! Somebody can begin at any stop that a recording has, also at a loading
//! screen, and comes to the same end.
NOLINT_TEST(GameRouteTest, GoesOnFromEachStopOfARecording)
{
  const auto game = MakeGame();
  const auto stops = PlayThrough(game);
  for (auto i = 0U; i < stops.size(); ++i) {
    SCOPED_TRACE(i);
    auto route = GameRoute {};
    route.Arrive(FromSceneStart(ToSceneStart(stops[i])));
    EXPECT_EQ(route.Present(), stops[i]);
    if (!route.Next()) {
      EXPECT_EQ(
        route.Win(game.next_levels, json::object()), i + 1U < stops.size());
    }
    EXPECT_EQ(route.Next().has_value(), i + 1U < stops.size());
    if (route.Next() && i + 1U < stops.size()) {
      EXPECT_EQ(route.Next()->scene, stops[i + 1U].scene);
    }
  }
}

//! A scene that somebody plays alone, or a file that says nonsense, is a level
//! without anything before or after it.
NOLINT_TEST(GameRouteTest, SceneOutsideTheGameLeadsNowhere)
{
  const auto game = MakeGame();
  EXPECT_EQ(PlaceOf(game, "/Test"), std::nullopt);
  for (const auto* const given : { "", "7", "{", R"({"place": -1})" }) {
    SCOPED_TRACE(given);
    auto route = GameRoute {};
    route.Arrive(FromSceneStart({ .path = "/Test", .given = given }));
    EXPECT_EQ(route.Present().scene, "/Test");
    EXPECT_EQ(route.Present().brought, json::object());
    EXPECT_FALSE(route.Win(game.next_levels, json::object()));
    EXPECT_FALSE(route.Next().has_value());
  }
}

} // namespace
