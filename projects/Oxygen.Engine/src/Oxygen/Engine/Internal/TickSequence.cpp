//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <memory>
#include <random>
#include <utility>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Tick.h>
#include <Oxygen/Engine/Internal/TickSequence.h>
#include <Oxygen/Scene/Scene.h>

namespace oxygen::engine::internal {

namespace {

  //! Never 0, which stands for no choice.
  auto DrawSeed() -> std::uint64_t
  {
    return std::uint64_t { std::random_device {}() } + 1U;
  }

  //! Seeds that have nothing to do with each other, though the numbers of the
  //! ticks do. This is the function SplitMix64.
  auto MakeSeedOfTick(const std::uint64_t seed, const std::uint64_t number)
    -> std::uint64_t
  {
    auto mixed = seed + (number * 0x9E3779B97F4A7C15ULL);
    mixed = (mixed ^ (mixed >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    mixed = (mixed ^ (mixed >> 27U)) * 0x94D049BB133111EBULL;
    return mixed ^ (mixed >> 31U);
  }

} // namespace

auto TickSequence::Next(const observer_ptr<const scene::Scene> scene,
  const std::uint64_t chosen_seed) -> Tick
{
  if (!game_ || game_->scene.lock().get() != scene.get()) {
    auto seed = chosen_seed;
    // While a scene is loaded, ticks run without one. That is no game.
    if (scene != nullptr && seed_of_next_game_ != 0U) {
      seed = std::exchange(seed_of_next_game_, 0U);
    }
    game_ = Game {
      .scene = scene != nullptr ? scene->weak_from_this()
                                : std::weak_ptr<const scene::Scene> {},
      .seed = seed != 0U ? seed : DrawSeed(),
    };
    LOG_F(INFO, "A game begins, with the seed {}", game_->seed);
  }
  ++game_->ticks;
  return {
    .number = game_->ticks,
    .random_seed = MakeSeedOfTick(game_->seed, game_->ticks),
    .game_seed = game_->seed,
  };
}

auto TickSequence::SetSeedOfNextGame(const std::uint64_t seed) -> void
{
  seed_of_next_game_ = seed;
}

} // namespace oxygen::engine::internal
