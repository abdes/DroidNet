//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Config/PlatformConfig.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Host/ViewPublisher.h>
#include <Oxygen/Platform/Platform.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TestPathFinder.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>

namespace oxygen::host::testing {

//! A scene with a camera, and a publisher without a window. Its engine does not
//! run.
class PublisherTest : public ::testing::Test {
protected:
  PublisherTest()
  {
    graphics_->CreateCommandQueues(graphics::SingleQueueStrategy {});
    auto config = EngineConfig {};
    config.load_console_state = false;
    config.save_console_state = false;
    engine_ = std::make_shared<AsyncEngine>(
      platform_, graphics_, oxygen::testing::MakeTestPathFinder(), config);
    publisher_ = std::make_unique<ViewPublisher>(
      observer_ptr { engine_.get() }, graphics_, nullptr);
    camera_ = scene_->CreateNode("camera");
    EXPECT_TRUE(camera_.GetCamera<scene::PerspectiveCamera>().Attach());
    frame_.SetScene(observer_ptr { scene_.get() });
  }

  //! A view of the scene, in a part of the window of this size.
  [[nodiscard]] auto MakeView(const ViewId id, const float width = 320.0F,
    const float height = 200.0F) const -> vortex::CompositionView
  {
    auto view = View {};
    view.viewport = ViewPort {
      .top_left_x = 0.0F,
      .top_left_y = 0.0F,
      .width = width,
      .height = height,
      .min_depth = 0.0F,
      .max_depth = 1.0F,
    };
    return vortex::CompositionView::ForScene(id, view, camera_);
  }

  auto Publisher() -> ViewPublisher& { return *publisher_; }
  auto Engine() -> AsyncEngine& { return *engine_; }
  auto Frame() -> engine::FrameContext& { return frame_; }
  [[nodiscard]] auto GraphicsBackend() const
    -> const std::shared_ptr<vortex::testing::FakeGraphics>&
  {
    return graphics_;
  }

private:
  std::shared_ptr<Platform> platform_
    = std::make_shared<Platform>(PlatformConfig { .headless = true });
  std::shared_ptr<vortex::testing::FakeGraphics> graphics_
    = std::make_shared<vortex::testing::FakeGraphics>();
  std::shared_ptr<scene::Scene> scene_
    = std::make_shared<scene::Scene>("harbour");
  scene::SceneNode camera_;
  std::shared_ptr<AsyncEngine> engine_;
  std::unique_ptr<ViewPublisher> publisher_;
  engine::FrameContext frame_;
};

} // namespace oxygen::host::testing
