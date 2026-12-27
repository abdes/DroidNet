//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// What the CPU needs for the point and spot lights of a scene in one frame.
// Each iteration is one frame. The GPU is a fake, so the time of a driver is
// not in it.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <tuple>
#include <vector>

#include <benchmark/benchmark.h>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/Detail/DeferredReclaimer.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/Lighting/Internal/SceneLocalLights.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Upload/StagingProvider.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/Upload/UploadPolicy.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>

namespace {

using oxygen::observer_ptr;

//! A quay with local lights, every other one a spot light.
class Quay {
public:
  explicit Quay(const std::int64_t light_count)
  {
    constexpr auto kAlignment = 16U;
    gfx_->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
    const auto gfx = observer_ptr<oxygen::Graphics> { gfx_.get() };
    uploader_ = std::make_unique<oxygen::vortex::upload::UploadCoordinator>(
      gfx, oxygen::vortex::upload::DefaultUploadPolicy());
    staging_ = uploader_->CreateRingBufferStaging(
      oxygen::frame::kFramesInFlight, kAlignment);
    row_write_pass_
      = std::make_unique<oxygen::vortex::RowWritePass>(gfx, *staging_, nullptr);
    lights_
      = std::make_unique<oxygen::vortex::lighting::internal::SceneLocalLights>(
        gfx, scene_);
    AddLights(light_count);
    // All of them are sent once.
    LightFrame();
  }

  ~Quay()
  {
    // They retire their buffers, which the graphics has to let go.
    lights_.reset();
    row_write_pass_.reset();
    staging_.reset();
    uploader_.reset();
    gfx_->Flush();
    gfx_->GetDeferredReclaimer().OnRendererShutdown();
  }

  OXYGEN_MAKE_NON_COPYABLE(Quay)
  OXYGEN_MAKE_NON_MOVABLE(Quay)

  //! What the lighting service does with the local lights in one frame, before
  //! a view is lit.
  auto LightFrame() -> void
  {
    // The GPU has ended the last frame.
    std::ignore
      = gfx_->GetCommandQueue(oxygen::graphics::QueueRole::kGraphics)->Signal();
    ++frame_;
    const auto sequence = oxygen::frame::SequenceNumber { frame_ };
    const auto slot = oxygen::frame::Slot {
      static_cast<std::uint32_t>(frame_ % oxygen::frame::kFramesInFlight.get()),
    };
    uploader_->OnFrameStart(
      oxygen::vortex::internal::RendererTagFactory::Get(), sequence, slot);
    lights_->OnFrameStart(slot);
    gfx_->command_lists_.clear();
    gfx_->dispatch_log_.dispatches.clear();

    lights_->Prepare();
    if (!lights_->SendChanges(*row_write_pass_)) {
      throw std::runtime_error("the rows cannot be sent");
    }
    benchmark::DoNotOptimize(lights_->Lights().active.data());
  }

  auto Move(const std::int64_t count) -> void
  {
    constexpr auto kStep = 0.1F;
    way_ += kStep;
    for (auto& light :
      std::span { nodes_ }.first(static_cast<std::size_t>(count))) {
      light.GetTransform().SetLocalPosition({ way_, 0.0F, 0.0F });
    }
    scene_->Update();
  }

private:
  auto AddLights(const std::int64_t count) -> void
  {
    for (auto i = std::int64_t { 0 }; i < count; ++i) {
      auto light = scene_->CreateNode("Local light");
      const auto added = i % 2 == 0
        ? light.GetLight<oxygen::scene::PointLight>().Attach()
        : light.GetLight<oxygen::scene::SpotLight>().Attach();
      if (!added) {
        throw std::runtime_error("a node takes no light");
      }
      nodes_.push_back(light);
    }
    scene_->Update();
  }

  std::shared_ptr<oxygen::vortex::testing::FakeGraphics> gfx_
    = std::make_shared<oxygen::vortex::testing::FakeGraphics>();
  std::unique_ptr<oxygen::vortex::upload::UploadCoordinator> uploader_;
  std::shared_ptr<oxygen::vortex::upload::StagingProvider> staging_;
  std::unique_ptr<oxygen::vortex::RowWritePass> row_write_pass_;
  std::shared_ptr<oxygen::scene::Scene> scene_
    = std::make_shared<oxygen::scene::Scene>("Quay");
  std::unique_ptr<oxygen::vortex::lighting::internal::SceneLocalLights> lights_;
  std::vector<oxygen::scene::SceneNode> nodes_;
  std::uint64_t frame_ { 0U };
  float way_ { 0.0F };
};

auto PrepareStillLights(benchmark::State& state) -> void
{
  auto quay = Quay { state.range(0) };
  for ([[maybe_unused]] auto _ : state) {
    quay.LightFrame();
  }
}

//! The update of the scene is not in the time.
auto PrepareMovingLights(benchmark::State& state) -> void
{
  auto quay = Quay { state.range(0) };
  for ([[maybe_unused]] auto _ : state) {
    state.PauseTiming();
    quay.Move(state.range(1));
    state.ResumeTiming();
    quay.LightFrame();
  }
}

constexpr auto kHarbour = 1'000;
constexpr auto kCity = 10'000;

BENCHMARK(PrepareStillLights)
  ->ArgName("local lights")
  ->Arg(kHarbour)
  ->Arg(kCity)
  ->Unit(benchmark::kMicrosecond);

BENCHMARK(PrepareMovingLights)
  ->ArgNames({ "local lights", "moving" })
  ->Args({ kHarbour, 1 })
  ->Args({ kHarbour, kHarbour })
  ->Args({ kCity, 1 })
  ->Args({ kCity, kCity })
  ->Unit(benchmark::kMicrosecond);

} // namespace
