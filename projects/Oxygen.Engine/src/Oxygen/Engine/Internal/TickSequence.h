//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Tick.h>

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::engine::internal {

//! Counts the ticks of the game that is played, and gives each its seed.
class TickSequence {
public:
  //! The next tick of this scene. With another scene than last time, another
  //! game begins.
  /*!
   @param chosen_seed The seed of a game that begins; 0 draws one.
  */
  [[nodiscard]] auto Next(
    observer_ptr<const scene::Scene> scene, std::uint64_t chosen_seed) -> Tick;

  //! The next game with a scene has this seed, whatever is chosen for it.
  auto SetSeedOfNextGame(std::uint64_t seed) -> void;

private:
  struct Game {
    std::weak_ptr<const scene::Scene> scene;
    std::uint64_t seed { 0U };
    std::uint64_t ticks { 0U };
  };

  std::optional<Game> game_;
  std::uint64_t seed_of_next_game_ { 0U };
};

} // namespace oxygen::engine::internal
