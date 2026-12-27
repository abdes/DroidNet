//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include <benchmark/benchmark.h>
#include <glm/ext/scalar_constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewHelpers.h>
#include <Oxygen/Vortex/Shadows/Internal/SceneLocalShadows.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Shadows/Types/LocalShadowSettings.h>
#include <Oxygen/Vortex/Types/LightFlags.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fixtures/CasterScene.h>
#include <Oxygen/Vortex/test/Fixtures/TestLights.h>

namespace {

using oxygen::ResolvedView;
using oxygen::ViewId;
using oxygen::vortex::PreparedViewShadowInput;
using oxygen::vortex::ShapeIndex;
using oxygen::vortex::shadows::internal::SceneLocalShadows;
using oxygen::vortex::testing::CasterScene;
using oxygen::vortex::testing::TestLights;

//! Places in rows on a square ground.
class SquareGrid {
public:
  explicit SquareGrid(const std::int64_t count)
    : in_row_(static_cast<std::int64_t>(
        std::ceil(std::sqrt(static_cast<double>(count)))))
    , step_(kExtent / static_cast<float>(in_row_))
  {
  }

  [[nodiscard]] auto At(const std::int64_t index) const -> glm::vec2
  {
    const auto row = index / in_row_;
    const auto column = index % in_row_;
    return {
      static_cast<float>(column) * step_,
      static_cast<float>(row) * step_,
    };
  }

private:
  static constexpr auto kExtent = 2'000.0F; // m

  std::int64_t in_row_;
  float step_;
};

//! Local lights with shadows among crates, on a square ground.
class LitHarbour {
public:
  LitHarbour()
  {
    view_.view_id = ViewId { 1U };
    view_.resolved_view = oxygen::observer_ptr { &camera_ };
  }

  auto AddCrates(const std::int64_t count) -> void
  {
    const auto places = SquareGrid { count };
    for (auto i = std::int64_t { 0 }; i < count; ++i) {
      crates_.push_back(scene_.Add(glm::vec4 { places.At(i), 0.0F, 1.0F }));
    }
  }

  auto AddLights(const std::int64_t count) -> void
  {
    constexpr auto kHeight = 5.0F; // m
    const auto places = SquareGrid { count };
    for (auto i = std::int64_t { 0 }; i < count; ++i) {
      lights_.local_lights.push_back({
        .source_node = {},
        .position = glm::vec3 { places.At(i), kHeight },
        .range = 12.0F,
        .luminous_flux_lm = 100.0F,
        .flags = oxygen::vortex::kLocalLightFlagCastsShadows,
      });
    }
    lights_.revision
      = oxygen::vortex::LocalLightsRevision { lights_.local_lights.size() };
  }

  auto MoveCrates(const std::int64_t count) -> void
  {
    constexpr auto kStep = 0.1F;
    for (const auto crate :
      std::span { crates_ }.first(static_cast<std::size_t>(count))) {
      auto sphere = scene_.Shapes()[crate.get()].sphere;
      sphere.x += kStep;
      scene_.MoveTo(crate, sphere);
    }
  }

  //! What the shadows of a scene cost before anything is drawn.
  auto Prepare() -> void
  {
    auto sides_left = 0U;
    shadows_.Prepare(scene_.MakeInputs(lights_, { &view_, 1U }),
      oxygen::frame::SequenceNumber { ++frame_ },
      oxygen::vortex::LocalShadowSettings {}, sides_left);
    benchmark::DoNotOptimize(shadows_.FindView(view_.view_id).get());
  }
  auto EndFrame() -> void { scene_.SkipFrame(); }

private:
  static auto MakeCamera() -> ResolvedView
  {
    constexpr auto kPlace = glm::vec3 { 1'000.0F, 1'000.0F, 30.0F };
    auto params = ResolvedView::Params {};
    params.view_config.viewport = { .width = 1920.0F, .height = 1080.0F };
    params.near_plane = 0.1F;
    params.far_plane = 1'000.0F;
    params.view_matrix = glm::lookAtRH(kPlace,
      kPlace + glm::vec3 { 1.0F, 1.0F, -0.2F }, glm::vec3 { 0.0F, 0.0F, 1.0F });
    params.proj_matrix
      = oxygen::MakeReversedZPerspectiveProjectionRH_ZO(glm::pi<float>() / 3.0F,
        16.0F / 9.0F, params.near_plane, params.far_plane);
    params.camera_position = kPlace;
    return ResolvedView { params };
  }

  std::shared_ptr<oxygen::vortex::testing::FakeGraphics> gfx_
    = std::make_shared<oxygen::vortex::testing::FakeGraphics>();
  CasterScene scene_;
  TestLights lights_;
  std::vector<ShapeIndex> crates_;
  ResolvedView camera_ { MakeCamera() };
  PreparedViewShadowInput view_;
  SceneLocalShadows shadows_ {
    oxygen::observer_ptr<oxygen::Graphics> { gfx_.get() },
    scene_.Get(),
  };
  std::uint64_t frame_ { 0U };
};

//! The moving of the crates is not in the time.
auto PrepareLocalShadows(benchmark::State& state) -> void
{
  auto harbour = LitHarbour {};
  harbour.AddCrates(state.range(0));
  harbour.AddLights(state.range(1));
  harbour.Prepare();
  harbour.EndFrame();
  for ([[maybe_unused]] auto _ : state) {
    state.PauseTiming();
    harbour.MoveCrates(state.range(2));
    state.ResumeTiming();
    harbour.Prepare();
    state.PauseTiming();
    harbour.EndFrame();
    state.ResumeTiming();
  }
}

BENCHMARK(PrepareLocalShadows)
  ->ArgNames({ "shapes", "local lights", "moving" })
  ->Args({ 4'000, 144, 0 })
  ->Args({ 4'000, 144, 1 })
  ->Args({ 4'000, 144, 4'000 })
  ->Args({ 10'000, 1'000, 10'000 })
  ->Unit(benchmark::kMicrosecond);

} // namespace
