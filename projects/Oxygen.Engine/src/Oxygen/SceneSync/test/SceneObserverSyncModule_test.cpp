//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <chrono>
#include <memory>
#include <string_view>
#include <utility>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Engine/ModuleManager.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/SceneSync/SceneObserverSyncModule.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scenesync::test {

namespace {

  constexpr auto kPlace = Vec3 { 4.0F, 0.0F, 0.0F };

  //! Waits for something in gameplay, and moves a crane when it has come.
  class PatientModule final : public engine::EngineModule {
    OXYGEN_TYPED(PatientModule)

  public:
    PatientModule(co::testing::TestEventLoop& loop, scene::SceneNode crane)
      : loop_(&loop)
      , crane_(std::move(crane))
    {
    }
    ~PatientModule() override = default;

    OXYGEN_MAKE_NON_COPYABLE(PatientModule)
    OXYGEN_MAKE_NON_MOVABLE(PatientModule)

    [[nodiscard]] auto GetName() const noexcept -> std::string_view override
    {
      return "PatientModule";
    }
    [[nodiscard]] auto GetPriority() const noexcept
      -> engine::ModulePriority override
    {
      return engine::ModulePriority { 100U };
    }
    [[nodiscard]] auto GetSupportedPhases() const noexcept
      -> engine::ModulePhaseMask override
    {
      return engine::MakeModuleMask<core::PhaseId::kGameplay>();
    }
    auto OnGameplay(observer_ptr<engine::FrameContext> /*context*/)
      -> co::Co<> override
    {
      co_await loop_->Sleep(std::chrono::milliseconds(5));
      EXPECT_TRUE(crane_.GetTransform().SetLocalPosition(kPlace));
    }

  private:
    observer_ptr<co::testing::TestEventLoop> loop_;
    scene::SceneNode crane_;
  };

  class MoveCounter final : public scene::ISceneObserver {
  public:
    auto OnTransformChanged(const scene::NodeHandle& /*node*/) noexcept
      -> void override
    {
      ++moves;
    }

    int moves { 0 };
  };

} // namespace

//! The modules of a phase run at the same time. What one of them changes after
//! the events of the phase were handed out goes out with the next phase, and
//! still counts in this frame.
NOLINT_TEST(SceneObserverSyncModuleTest, LateMoveOfAPhaseIsToldInTheNextOne)
{
  auto loop = co::testing::TestEventLoop {};
  auto listener = MoveCounter {};
  const auto scene = std::make_shared<scene::Scene>("harbour");
  const auto crane = scene->CreateNode("crane");
  scene->Update();
  ASSERT_TRUE(
    scene->RegisterObserver(observer_ptr<scene::ISceneObserver> { &listener }));
  auto frame = engine::FrameContext {};
  frame.SetScene(observer_ptr<scene::Scene> { scene.get() });
  auto modules = engine::ModuleManager { nullptr };
  ASSERT_TRUE(
    modules.RegisterModule(std::make_unique<PatientModule>(loop, crane)));
  ASSERT_TRUE(modules.RegisterModule(std::make_unique<SceneObserverSyncModule>(
    engine::kSceneObserverSyncModulePriority)));
  const auto run = [&](const core::PhaseId phase) -> void {
    co::Run(loop, [&] -> co::Co<> {
      co_await modules.ExecutePhase(phase, observer_ptr { &frame });
    });
  };

  run(core::PhaseId::kGameplay);
  EXPECT_EQ(listener.moves, 0);
  run(core::PhaseId::kSceneMutation);
  EXPECT_EQ(listener.moves, 1);
  scene->Update();
  EXPECT_EQ(crane.GetTransform().GetWorldPosition(), kPlace);
}

} // namespace oxygen::scenesync::test
