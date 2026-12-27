//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <benchmark/benchmark.h>
#if defined(_DEBUG)
#  include <crtdbg.h>
#endif

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/ProceduralMeshes.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::scene {
namespace {

  constexpr std::size_t kShapes = 100'000;
  constexpr std::size_t kShapesPerGroup = 100;
  //! After these, the scene has all the memory that it needs.
  constexpr int kFirstFrames = 3;

#if defined(_DEBUG)
  //! Counts what all modules of the program take from the heap. Only the debug
  //! runtime can tell.
  /*!
   One for each update is no fault of the scene: a string of the debug runtime,
   here the label of the profiler, always takes a little.
  */
  class HeapCounter {
  public:
    HeapCounter()
      : previous_(_CrtSetAllocHook(&Count))
    {
      Taken() = 0;
    }
    ~HeapCounter() { _CrtSetAllocHook(previous_); }
    OXYGEN_MAKE_NON_COPYABLE(HeapCounter)
    OXYGEN_MAKE_NON_MOVABLE(HeapCounter)

    static auto Taken() noexcept -> std::int64_t&
    {
      static std::int64_t taken = 0;
      return taken;
    }

  private:
    // The runtime wants a `long`.
    // NOLINTBEGIN(google-runtime-int)
    static auto __cdecl Count(const int what, void* /*data*/,
      const std::size_t /*size*/, const int block_use, const long /*request*/,
      const unsigned char* /*file*/, const int /*line*/) -> int
    // NOLINTEND(google-runtime-int)
    {
      if (what != _HOOK_FREE && block_use != _CRT_BLOCK) {
        ++Taken();
      }
      return 1;
    }

    _CRT_ALLOC_HOOK previous_;
  };
#endif

  class Street {
  public:
    Street()
    {
      loguru::g_global_verbosity = loguru::Verbosity_ERROR;
      auto desc = data::pak::geometry::GeometryAssetDesc {};
      desc.lod_count = 1;
      const auto geometry
        = std::make_shared<data::GeometryAsset>(data::AssetKey {}, desc,
          std::vector<std::shared_ptr<data::Mesh>> {
            data::GenerateMesh("Cube/Crate", {}),
          });
      shapes_.reserve(kShapes);
      while (shapes_.size() < kShapes) {
        auto group = scene_->CreateNode("group");
        for (std::size_t i = 0; i < kShapesPerGroup; ++i) {
          auto shape = scene_->CreateChildNode(group, "shape");
          CHECK_F(shape.has_value());
          shape->GetRenderable().SetGeometry(geometry);
          shapes_.push_back(*shape);
        }
      }
      scene_->Update();
    }

    auto Move(const std::size_t count) -> void
    {
      position_ += 1.0F;
      for (std::size_t i = 0; i < count; ++i) {
        shapes_[i].GetTransform().SetLocalPosition({ position_, 0.0F, 0.0F });
      }
    }

    auto Update() -> void { scene_->Update(); }

  private:
    std::shared_ptr<Scene> scene_ = std::make_shared<Scene>("street");
    std::vector<SceneNode> shapes_;
    float position_ { 0.0F };
  };

  //! 100,000 shapes, of which some move in each frame. Only the update is
  //! measured, and not who moves them.
  void UpdateMovedShapes(benchmark::State& state)
  {
    const auto moved = static_cast<std::size_t>(state.range(0));
    auto street = Street {};
    for (int frame = 0; frame < kFirstFrames; ++frame) {
      street.Move(moved);
      street.Update();
    }

    [[maybe_unused]] std::int64_t taken = 0;
    for (auto _ : state) {
      street.Move(moved);
#if defined(_DEBUG)
      const auto heap = HeapCounter {};
#endif
      const auto begin = std::chrono::steady_clock::now();
      street.Update();
      const auto end = std::chrono::steady_clock::now();
#if defined(_DEBUG)
      taken += HeapCounter::Taken();
#endif
      state.SetIterationTime(
        std::chrono::duration<double>(end - begin).count());
    }
#if defined(_DEBUG)
    state.counters["heap"] = static_cast<double>(taken);
#endif
  }

  // NOLINTNEXTLINE(*-owning-memory, *-avoid-non-const-global-variables)
  BENCHMARK(UpdateMovedShapes)
    ->Arg(0)
    ->Arg(1'000)
    ->Arg(10'000)
    ->UseManualTime()
    ->Unit(benchmark::kMicrosecond);

} // namespace
} // namespace oxygen::scene
