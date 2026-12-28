//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Core/EngineTag.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Physics/Body/BodyDesc.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/PhysicsModule/ScenePhysics.h>
#include <Oxygen/PhysicsModule/test/Fakes/FakePhysicsSystem.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TestPathFinder.h>

namespace oxygen::engine::internal {
struct EngineTagFactory {
  static auto Get() noexcept -> EngineTag { return EngineTag {}; }
};
} // namespace oxygen::engine::internal

namespace oxygen::physics::test {

class PhysicsModuleSyncTest : public ::testing::Test {
protected:
  void SetUp() override
  {
    scene_ = std::make_shared<scene::Scene>("PhysicsModuleSyncTest");
    frame_.SetScene(observer_ptr<scene::Scene> { scene_.get() });

    engine::ModuleTimingData timing {};
    timing.fixed_delta_time
      = time::CanonicalDuration { std::chrono::milliseconds(16) };
    frame_.SetModuleTimingData(
      timing, engine::internal::EngineTagFactory::Get());

    auto fake_physics = std::make_unique<detail::FakePhysicsSystem>();
    fake_physics_
      = observer_ptr<detail::FakePhysicsSystem> { fake_physics.get() };
    module_ = std::make_unique<PhysicsModule>(
      engine::ModulePriority { 100U }, std::move(fake_physics));
  }

  void TearDown() override
  {
    if (module_) {
      module_->OnShutdown();
    }
  }

  auto RunPhase(core::PhaseId phase,
    co::Co<> (PhysicsModule::*phase_fn)(observer_ptr<engine::FrameContext>))
    -> void
  {
    frame_.SetCurrentPhase(phase, engine::internal::EngineTagFactory::Get());
    co::Run(loop_, [&]() -> co::Co<> {
      co_await (module_.get()->*phase_fn)(
        observer_ptr<engine::FrameContext> { &frame_ });
      co_return;
    });
  }

  auto SetStepsOfFrame(const std::uint32_t steps) -> void
  {
    auto timing = frame_.GetModuleTimingData();
    timing.fixed_steps_this_frame = steps;
    frame_.SetModuleTimingData(
      timing, engine::internal::EngineTagFactory::Get());
  }

  auto RunFrameStart() -> void
  {
    frame_.SetCurrentPhase(
      core::PhaseId::kFrameStart, engine::internal::EngineTagFactory::Get());
    module_->OnFrameStart(observer_ptr<engine::FrameContext> { &frame_ });
  }

  auto RunSceneMutation() -> void
  {
    RunPhase(core::PhaseId::kSceneMutation, &PhysicsModule::OnSceneMutation);
  }

  auto RunFixedSimulation() -> void
  {
    RunPhase(
      core::PhaseId::kFixedSimulation, &PhysicsModule::OnFixedSimulation);
  }

  [[nodiscard]] auto AttachBody(
    scene::SceneNode& node, const body::BodyType type) -> std::optional<BodyId>
  {
    RunFrameStart();
    scene_->Update();

    body::BodySettings desc {};
    desc.type = type;
    return ScenePhysics::AttachRigidBody(
      observer_ptr<PhysicsModule> { module_.get() }, node, desc);
  }

  //! A new frame begins with this scene.
  auto SetActiveScene(std::shared_ptr<scene::Scene> scene) -> void
  {
    frame_.SetCurrentPhase(
      core::PhaseId::kFrameStart, engine::internal::EngineTagFactory::Get());
    scene_ = std::move(scene);
    frame_.SetScene(observer_ptr<scene::Scene> { scene_.get() });
  }

  [[nodiscard]] auto FakeState() noexcept -> detail::BackendState&
  {
    return fake_physics_->State();
  }

  std::shared_ptr<scene::Scene> scene_;
  engine::FrameContext frame_;
  co::testing::TestEventLoop loop_;
  commands::CommandRegistry commands_;
  console::Console console_ {
    observer_ptr { &commands_ },
    oxygen::testing::MakeTestPathFinder(),
  };
  std::unique_ptr<PhysicsModule> module_;
  observer_ptr<detail::FakePhysicsSystem> fake_physics_;
};

} // namespace oxygen::physics::test
