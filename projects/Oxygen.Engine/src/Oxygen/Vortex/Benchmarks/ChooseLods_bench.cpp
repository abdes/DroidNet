//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Each iteration is one frame of one view, whose camera moves a little. All
// shapes have 8 LODs.

#include <cmath>
#include <cstdint>
#include <random>

#include <benchmark/benchmark.h>
#include <glm/vec4.hpp>

#include <Oxygen/Scene/Types/RenderablePolicies.h>
#include <Oxygen/Vortex/ScenePrep/LodInputs.h>
#include <Oxygen/Vortex/ScenePrep/ShownLods.h>
#include <Oxygen/Vortex/ScenePrep/ViewStages.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>

namespace {
using oxygen::vortex::ShapeIndex;
using oxygen::vortex::sceneprep::LodInputs;
using oxygen::vortex::sceneprep::ShownLods;

//! Shapes on a square that grows with their number, as in a larger world.
auto MakeShapes(const std::uint32_t count) -> LodInputs
{
  constexpr auto kSpacing = 16.0F;
  constexpr auto kLodCount = 8U;
  const auto side = kSpacing * std::sqrt(static_cast<float>(count));
  const auto borders = oxygen::scene::MakeLodBorders(
    oxygen::scene::ScreenSpaceErrorPolicy {
      .enter_finer_sse = { 200.0F, 100.0F, 50.0F, 25.0F, 12.0F, 6.0F, 3.0F },
      .exit_coarser_sse = { 180.0F, 90.0F, 45.0F, 22.0F, 10.0F, 5.0F, 2.0F },
    },
    kLodCount);
  auto random = std::mt19937 { 1U }; // NOLINT(*-msc51-cpp)
  auto place = std::uniform_real_distribution { 0.0F, side };
  auto radius = std::uniform_real_distribution { 0.5F, 3.0F };
  auto shapes = LodInputs {};
  for (auto i = 0U; i < count; ++i) {
    const auto x = place(random);
    const auto y = place(random);
    shapes.Put(ShapeIndex { i }, { x, y, 0.0F, radius(random) }, borders);
  }
  return shapes;
}

auto ChooseLods(benchmark::State& state) -> void
{
  constexpr auto kStep = 0.15F;
  constexpr auto kFocalLength = 900.0F;
  const auto shapes = MakeShapes(static_cast<std::uint32_t>(state.range(0)));
  auto view = ShownLods {};
  auto x = 0.0F;
  for ([[maybe_unused]] auto _ : state) {
    oxygen::vortex::sceneprep::ChooseLods(shapes,
      {
        .position = { x, 0.0F, 2.0F },
        .focal_length = kFocalLength,
      },
      view);
    benchmark::DoNotOptimize(view.At(ShapeIndex { 0U }));
    benchmark::ClobberMemory();
    x += kStep;
  }
  state.SetItemsProcessed(state.iterations() * state.range(0));
}

constexpr auto kLargeScene = 4'000;
constexpr auto kHugeWorld = 100'000;

BENCHMARK(ChooseLods)
  ->Arg(kLargeScene)
  ->Arg(kHugeWorld)
  ->Unit(benchmark::kMicrosecond);

} // namespace
