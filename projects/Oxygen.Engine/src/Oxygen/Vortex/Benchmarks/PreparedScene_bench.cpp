//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// What the CPU needs for the shapes of a scene in one frame. Each iteration is
// one frame. All shapes have three parts, and cast shadows. The GPU is a fake,
// so the time of a driver is not in it.

#include <cmath>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <tuple>
#include <vector>

#include <benchmark/benchmark.h>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/vec3.hpp>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Graphics/Common/Detail/DeferredReclaimer.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Resources/GeometryResidency.h>
#include <Oxygen/Vortex/Resources/MaterialResidency.h>
#include <Oxygen/Vortex/ScenePrep/PreparedScene.h>
#include <Oxygen/Vortex/ScenePrep/ViewDraws.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowCasterDependencies.h>
#include <Oxygen/Vortex/Types/ShadowCaster.h>
#include <Oxygen/Vortex/Upload/StagingProvider.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/Upload/UploadPolicy.h>
#include <Oxygen/Vortex/test/Fakes/AssetLoader.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fakes/TextureResidency.h>
#include <Oxygen/Vortex/test/ScenePrep/ScenePrepHelpers.h>

namespace oxygen::vortex::internal {
auto RendererTagFactory::Get() noexcept -> RendererTag
{
  return RendererTag {};
}
} // namespace oxygen::vortex::internal

namespace {
using oxygen::observer_ptr;
using oxygen::ResolvedView;
using oxygen::ViewId;
using oxygen::vortex::ShadowCaster;

constexpr auto kParts = 3U;

//! Shapes on a square that grows with their number, and what draws them.
class Harbour {
public:
  struct Size {
    std::int64_t shapes { 0 };
    std::int64_t views { 1 };
  };

  explicit Harbour(const Size size)
    : view_count_(static_cast<std::uint32_t>(size.views))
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
    meshes_ = std::make_unique<oxygen::vortex::resources::GeometryResidency>(
      gfx, observer_ptr { uploader_.get() }, observer_ptr { staging_.get() },
      observer_ptr { &loader_ });
    materials_ = std::make_unique<oxygen::vortex::resources::MaterialResidency>(
      gfx, observer_ptr { row_write_pass_.get() }, observer_ptr { &textures_ },
      observer_ptr { &loader_ });
    scene_ = std::make_shared<oxygen::scene::Scene>("Harbour");
    prepared_
      = std::make_unique<oxygen::vortex::sceneprep::PreparedScene>(gfx, scene_);
    AddCrates(size.shapes);
    WaitForMeshes();
  }

  ~Harbour()
  {
    // They retire their buffers, which the graphics has to let go.
    prepared_.reset();
    materials_.reset();
    row_write_pass_.reset();
    meshes_.reset();
    staging_.reset();
    uploader_.reset();
    gfx_->Flush();
    gfx_->GetDeferredReclaimer().OnRendererShutdown();
  }

  OXYGEN_MAKE_NON_COPYABLE(Harbour)
  OXYGEN_MAKE_NON_MOVABLE(Harbour)

  //! Starts the next frame, in which all that was sent has arrived.
  auto StartFrame() -> void
  {
    // The GPU has ended the last frame.
    std::ignore
      = gfx_->GetCommandQueue(oxygen::graphics::QueueRole::kGraphics)->Signal();
    ++frame_;
    const auto tag = oxygen::vortex::internal::RendererTagFactory::Get();
    const auto slot = Slot();
    uploader_->OnFrameStart(
      tag, oxygen::frame::SequenceNumber { frame_ }, slot);
    meshes_->OnFrameStart(tag, slot);
    materials_->OnFrameStart(tag, slot);
    prepared_->OnFrameStart(slot);
    gfx_->command_lists_.clear();
    gfx_->dispatch_log_.dispatches.clear();
  }

  //! What the renderer does with the shapes of a scene, for all of its views.
  auto Draw() -> void
  {
    prepared_->Prepare(oxygen::frame::SequenceNumber { frame_ });
    for (auto i = 0U; i < view_count_; ++i) {
      auto& view = prepared_->StartView(ViewId { i + 1U }, true);
      view.lods.Choose(prepared_->GetLodInputs(),
        {
          .position = camera_.CameraPosition(),
          .focal_length = camera_.FocalLengthPixels(),
        });
      prepared_->PrepareDraws(view,
        oxygen::vortex::sceneprep::ViewDepth { camera_ },
        {
          .meshes = observer_ptr { meshes_.get() },
          .materials = observer_ptr { materials_.get() },
        });
    }
    meshes_->EnsureFrameResources();
    if (!materials_->SendChanges()
      || !prepared_->SendChanges(*row_write_pass_)) {
      throw std::runtime_error("the rows cannot be sent");
    }
    for (auto i = 0U; i < view_count_; ++i) {
      benchmark::DoNotOptimize(CastersOf(i));
    }
  }

  auto MoveAll() -> void
  {
    constexpr auto kStep = 0.1F;
    way_ += kStep;
    for (auto& crate : crates_) {
      crate.node.GetTransform().SetLocalPosition(
        crate.place + glm::vec3 { way_, 0.0F, 0.0F });
    }
    scene_->Update();
  }

  [[nodiscard]] auto CastersOf(const std::uint32_t view)
    -> std::shared_ptr<const std::vector<ShadowCaster>>
  {
    return prepared_->ShadowCastersOf(ViewId { view + 1U });
  }

private:
  struct Crate {
    oxygen::scene::SceneNode node;
    glm::vec3 place;
  };

  [[nodiscard]] static auto MakeCamera() -> ResolvedView
  {
    constexpr auto kFieldOfView = 1.0F;
    constexpr auto kNear = 0.1F;
    constexpr auto kFar = 10'000.0F;
    constexpr auto kPosition = glm::vec3 { 0.0F, 0.0F, 20.0F };
    auto params = ResolvedView::Params {
      .view_matrix
      = glm::lookAtRH(kPosition, kPosition + glm::vec3 { 1.0F, 1.0F, 0.0F },
        glm::vec3 { 0.0F, 0.0F, 1.0F }),
      .proj_matrix = glm::perspectiveRH_ZO(kFieldOfView, 1.0F, kNear, kFar),
      .camera_position = kPosition,
      .near_plane = kNear,
      .far_plane = kFar,
    };
    params.view_config.viewport = { .width = 1000.0F, .height = 1000.0F };
    return ResolvedView { params };
  }

  [[nodiscard]] auto Slot() const -> oxygen::frame::Slot
  {
    return oxygen::frame::Slot { static_cast<std::uint32_t>(
      frame_ % oxygen::frame::kFramesInFlight.get()) };
  }

  auto AddCrates(const std::int64_t count) -> void
  {
    constexpr auto kSpacing = 16.0F;
    const auto geometry
      = oxygen::vortex::sceneprep::testing::MakeGeometryWithLODSubmeshes(
        { kParts });
    const auto in_row = static_cast<std::int64_t>(
      std::ceil(std::sqrt(static_cast<double>(count))));
    for (auto i = std::int64_t { 0 }; i < count; ++i) {
      const auto row = i / in_row;
      const auto column = i % in_row;
      auto crate = Crate {
        .node = scene_->CreateNode("Crate"),
        .place = glm::vec3 {
          static_cast<float>(column) * kSpacing,
          static_cast<float>(row) * kSpacing,
          0.0F,
        },
      };
      crate.node.GetRenderable().SetGeometry(geometry);
      crate.node.GetTransform().SetLocalPosition(crate.place);
      crates_.push_back(crate);
    }
    scene_->Update();
  }

  auto WaitForMeshes() -> void
  {
    // Asked for, then sent, then there.
    constexpr auto kFrames = 3U;
    for (auto i = 0U; i < kFrames; ++i) {
      StartFrame();
      Draw();
    }
    if (CastersOf(0U)->size() != crates_.size() * kParts) {
      throw std::runtime_error("some shapes are not drawn");
    }
  }

  std::uint32_t view_count_;
  std::shared_ptr<oxygen::vortex::testing::FakeGraphics> gfx_
    = std::make_shared<oxygen::vortex::testing::FakeGraphics>();
  std::unique_ptr<oxygen::vortex::upload::UploadCoordinator> uploader_;
  std::shared_ptr<oxygen::vortex::upload::StagingProvider> staging_;
  oxygen::vortex::testing::FakeAssetLoader loader_;
  oxygen::vortex::testing::FakeTextureResidency textures_;
  std::unique_ptr<oxygen::vortex::RowWritePass> row_write_pass_;
  std::unique_ptr<oxygen::vortex::resources::GeometryResidency> meshes_;
  std::unique_ptr<oxygen::vortex::resources::MaterialResidency> materials_;
  std::shared_ptr<oxygen::scene::Scene> scene_;
  std::unique_ptr<oxygen::vortex::sceneprep::PreparedScene> prepared_;
  std::vector<Crate> crates_;
  ResolvedView camera_ { MakeCamera() };
  std::uint64_t frame_ { 0U };
  float way_ { 0.0F };
};

auto DrawStillShapes(benchmark::State& state) -> void
{
  auto harbour = Harbour { {
    .shapes = state.range(0),
    .views = state.range(1),
  } };
  for ([[maybe_unused]] auto _ : state) {
    harbour.StartFrame();
    harbour.Draw();
  }
}

//! The update of the scene is not in the time.
auto DrawMovingShapes(benchmark::State& state) -> void
{
  auto harbour = Harbour { {
    .shapes = state.range(0),
    .views = state.range(1),
  } };
  for ([[maybe_unused]] auto _ : state) {
    state.PauseTiming();
    harbour.MoveAll();
    state.ResumeTiming();
    harbour.StartFrame();
    harbour.Draw();
  }
}

//! What the shadows add for each view when some casters are different, to find
//! which maps are outdated.
auto CompareCasters(benchmark::State& state) -> void
{
  using oxygen::vortex::ShadowCasterDependency;
  auto harbour = Harbour { { .shapes = state.range(0) } };
  const auto casters = harbour.CastersOf(0U);
  auto known = oxygen::vortex::shadows::internal::ShadowCasterDependencies {};
  auto found = std::vector<ShadowCasterDependency> {};
  for ([[maybe_unused]] auto _ : state) {
    known.Build(*casters, found);
    benchmark::DoNotOptimize(found.data());
  }
}

constexpr auto kLargeScene = 4'000;
constexpr auto kHugeWorld = 100'000;

BENCHMARK(DrawStillShapes)
  ->ArgNames({ "shapes", "views" })
  ->Args({ kLargeScene, 1 })
  ->Args({ kLargeScene, 2 })
  ->Args({ kHugeWorld, 1 })
  ->Unit(benchmark::kMicrosecond);

BENCHMARK(DrawMovingShapes)
  ->ArgNames({ "shapes", "views" })
  ->Args({ kLargeScene, 1 })
  ->Unit(benchmark::kMicrosecond);

BENCHMARK(CompareCasters)
  ->ArgName("shapes")
  ->Arg(kLargeScene)
  ->Unit(benchmark::kMicrosecond);

} // namespace
