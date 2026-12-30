//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include <Oxygen/Player/GameContent.h>
#include <Oxygen/Player/GameRoute.h>
#include <Oxygen/Replay/Recording.h>

namespace oxygen::player {

namespace {

  constexpr auto kBrought = "brought";
  constexpr auto kLoads = "loads";
  constexpr auto kPlace = "place";

} // namespace

auto GameRoute::Arrive(Stop stop) -> void
{
  present_ = std::move(stop);
  next_.reset();
  if (!present_.loads.empty()) {
    next_ = Stop {
      .scene = present_.loads,
      .brought = present_.brought,
      .loads = {},
      .place = present_.place,
    };
  }
}

auto GameRoute::Win(
  const std::span<const Level> next_levels, nlohmann::json brought) -> bool
{
  if (!present_.place || *present_.place >= next_levels.size()) {
    return false;
  }
  const auto& level = next_levels[*present_.place];
  const auto has_loading_screen = !level.loading_screen.empty();
  next_ = Stop {
    .scene = has_loading_screen ? level.loading_screen : level.scene,
    .brought = std::move(brought),
    .loads = has_loading_screen ? level.scene : std::string {},
    .place = *present_.place + 1U,
  };
  return true;
}

auto PlaceOf(const GameContent& game, const std::string& scene)
  -> std::optional<std::size_t>
{
  if (scene == game.scene) {
    return 0U;
  }
  const auto found = std::ranges::find(game.next_levels, scene, &Level::scene);
  if (found == game.next_levels.end()) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(found - game.next_levels.begin()) + 1U;
}

auto ToSceneStart(const GameRoute::Stop& stop) -> replay::SceneStart
{
  auto given = nlohmann::json::object();
  given[kBrought] = stop.brought;
  if (!stop.loads.empty()) {
    given[kLoads] = stop.loads;
  }
  if (stop.place) {
    given[kPlace] = *stop.place;
  }
  return { .path = stop.scene, .given = given.dump() };
}

auto FromSceneStart(const replay::SceneStart& start) -> GameRoute::Stop
{
  auto stop = GameRoute::Stop {};
  stop.scene = start.path;
  const auto given = nlohmann::json::parse(start.given, nullptr, false);
  if (!given.is_object()) {
    return stop;
  }
  if (const auto it = given.find(kBrought);
    it != given.end() && it->is_object()) {
    stop.brought = *it;
  }
  if (const auto it = given.find(kLoads);
    it != given.end() && it->is_string()) {
    stop.loads = it->get<std::string>();
  }
  if (const auto it = given.find(kPlace);
    it != given.end() && it->is_number_unsigned()) {
    stop.place = it->get<std::size_t>();
  }
  return stop;
}

} // namespace oxygen::player
