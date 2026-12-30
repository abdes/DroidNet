//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

#include <Oxygen/Player/GameContent.h>
#include <Oxygen/Replay/Recording.h>

namespace oxygen::player {

//! Where somebody is in a game of several scenes, and where they go next.
/*!
 It knows the way, and nothing of how scenes are loaded or shown. A level that
 is won leads to the next one, and a loading screen to the level behind it. All
 that a stop has is in the recording, so a game can go on from each of them.
*/
class GameRoute final {
public:
  //! One scene on the way, and what it has when it begins.
  struct Stop {
    //! Its virtual path.
    std::string scene;
    //! What the level before has given, as a JSON object.
    nlohmann::json brought = nlohmann::json::object();
    //! For a loading screen, the scene that is loaded while it is shown; empty
    //! for all others.
    std::string loads;
    //! How many levels are before it. A scene can come more than once, so its
    //! path does not say it. Nothing for a scene that is not in the game.
    std::optional<std::size_t> place;

    auto operator==(const Stop&) const -> bool = default;
  };

  //! Somebody is here now. A loading screen has its next stop already.
  auto Arrive(Stop stop) -> void;

  //! The present level is won: the next one comes, or its loading screen.
  //! False when it was the last one.
  auto Win(std::span<const Level> next_levels, nlohmann::json brought) -> bool;

  //! Goes to this stop, whatever came next before.
  auto GoTo(Stop stop) -> void { next_ = std::move(stop); }

  //! Nothing comes next any more.
  auto CallOff() -> void { next_.reset(); }

  //! Where somebody is, or was last. Its scene is empty before the first one.
  [[nodiscard]] auto Present() const noexcept -> const Stop&
  {
    return present_;
  }
  [[nodiscard]] auto Next() const noexcept -> const std::optional<Stop>&
  {
    return next_;
  }

private:
  Stop present_;
  std::optional<Stop> next_;
};

//! The first place of a scene in a game; nothing when it is not in it.
[[nodiscard]] auto PlaceOf(const GameContent& game, const std::string& scene)
  -> std::optional<std::size_t>;

//! How a recording has a stop.
[[nodiscard]] auto ToSceneStart(const GameRoute::Stop& stop)
  -> replay::SceneStart;
//! What a recording does not say, or says wrong, is as in a new stop.
[[nodiscard]] auto FromSceneStart(const replay::SceneStart& start)
  -> GameRoute::Stop;

} // namespace oxygen::player
