//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <memory>
#include <random>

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
    game_ = Game {
      .scene = scene != nullptr ? scene->weak_from_this()
                                : std::weak_ptr<const scene::Scene> {},
      .seed = chosen_seed != 0U ? chosen_seed : DrawSeed(),
    };
    LOG_F(INFO, "A game begins, with the seed {}", game_->seed);
  }
  ++game_->ticks;
  return {
    .number = game_->ticks,
    .random_seed = MakeSeedOfTick(game_->seed, game_->ticks),
  };
}

} // namespace oxygen::engine::internal
