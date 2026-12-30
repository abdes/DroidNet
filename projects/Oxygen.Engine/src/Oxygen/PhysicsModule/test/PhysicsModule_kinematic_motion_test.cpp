//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include <glm/geometric.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/EngineTag.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Phase.h>
#include <Oxygen/Core/Time/Types.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Physics/Body/BodyDesc.h>
#include <Oxygen/Physics/Handles.h>
#include <Oxygen/Physics/Physics.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/PhysicsModule/ScenePhysics.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::engine::internal {
struct EngineTagFactory {
  static auto Get() noexcept -> EngineTag { return EngineTag {}; }
};
} // namespace oxygen::engine::internal

namespace oxygen::physics::test {
namespace {

  using Tag = engine::internal::EngineTagFactory;

  constexpr auto kTolerance = 1.0e-4F;

  //! A lift that game code moves, in the frames of the engine loop and with the
  //! real simulation.
  class KinematicMotionTest : public ::testing::Test {
  protected:
    auto SetUp() -> void override
    {
      auto physics = CreatePhysicsSystem(GetSelectedBackend());
      if (!physics.has_value()) {
        GTEST_SKIP() << "No physics backend available.";
      }
      module_ = std::make_unique<PhysicsModule>(
        engine::ModulePriority { 100U }, physics.move_value());
      scene_ = std::make_shared<scene::Scene>("KinematicMotionTest");
      frame_.SetScene(observer_ptr<scene::Scene> { scene_.get() });

      // The first frame of the scene.
      RunFrame(0U);
      lift_ = scene_->CreateNode("lift");
      scene_->Update();
      auto desc = body::BodySettings {};
      desc.type = body::BodyType::kKinematic;
      body_ = ScenePhysics::AttachRigidBody(
        observer_ptr<PhysicsModule> { module_.get() }, lift_, desc);
      ASSERT_HAS_VALUE(body_);
    }

    auto TearDown() -> void override
    {
      if (module_ != nullptr) {
        module_->OnShutdown();
      }
    }

    //! Runs a frame, and gives the height of the body after each step.
    auto RunFrame(const std::uint32_t steps) -> std::vector<float>
    {
      auto timing = engine::ModuleTimingData {};
      timing.fixed_delta_time
        = time::CanonicalDuration { std::chrono::milliseconds(16) };
      timing.fixed_steps_this_frame = steps;
      frame_.SetModuleTimingData(timing, Tag::Get());

      frame_.SetCurrentPhase(core::PhaseId::kFrameStart, Tag::Get());
      module_->OnFrameStart(observer_ptr<engine::FrameContext> { &frame_ });

      auto heights = std::vector<float> {};
      for (std::uint32_t step = 0U; step < steps; ++step) {
        frame_.SetCurrentPhase(core::PhaseId::kFixedSimulation, Tag::Get());
        co::Run(loop_, module_->OnFixedSimulation(observer_ptr { &frame_ }));
        if (step < rules_.size()) {
          MoveLiftTo(rules_.at(step));
        }
        frame_.SetCurrentPhase(core::PhaseId::kPhysicsStep, Tag::Get());
        co::Run(loop_, [&] -> co::Co<> {
          co_await module_->OnPhysicsStep(
            observer_ptr<engine::FrameContext> { &frame_ });
        });
        heights.push_back(BodyHeight());
      }
      return heights;
    }

    //! Moves the lift in the rules of each tick of a frame, and gives the
    //! height of its body after each.
    auto RunFrameWithRules(const std::vector<float>& heights)
      -> std::vector<float>
    {
      rules_ = heights;
      auto reached = RunFrame(static_cast<std::uint32_t>(heights.size()));
      rules_.clear();
      return reached;
    }

    //! What game code does after the steps, and the scene reports.
    auto MoveLiftTo(const float height) -> void
    {
      EXPECT_TRUE(
        lift_.GetTransform().SetLocalPosition({ 0.0F, 0.0F, height }));
      scene_->Update();
      scene_->SyncObservers();
    }

    auto TeleportLiftTo(const float height) -> void
    {
      EXPECT_TRUE(lift_.GetTransform().Teleport(
        { 0.0F, 0.0F, height }, Quat { 1.0F, 0.0F, 0.0F, 0.0F }));
      scene_->Update();
      scene_->SyncObservers();
    }

    //! Puts a crate that does not fall into the way of the lift.
    auto AddCrate(const Vec3& position) -> std::optional<BodyId>
    {
      auto crate = scene_->CreateNode("crate");
      EXPECT_TRUE(crate.GetTransform().SetLocalPosition(position));
      scene_->Update();
      auto desc = body::BodySettings {};
      desc.type = body::BodyType::kDynamic;
      desc.gravity_factor = 0.0F;
      return ScenePhysics::AttachRigidBody(
        observer_ptr<PhysicsModule> { module_.get() }, crate, desc);
    }

    auto PositionOf(const BodyId body) -> Vec3
    {
      const auto position
        = module_->Bodies().GetBodyPosition(module_->GetWorldId(), body);
      EXPECT_TRUE(position.has_value());
      return position.value_or(Vec3 { 0.0F });
    }

    auto SpeedOfLift() -> float
    {
      const auto speed = module_->Bodies().GetLinearVelocity(
        module_->GetWorldId(), Present(body_));
      EXPECT_TRUE(speed.has_value());
      return glm::length(speed.value_or(Vec3 { 0.0F }));
    }

  private:
    static auto Present(const std::optional<BodyId>& body) -> BodyId
    {
      return body.value_or(kInvalidBodyId);
    }

    [[nodiscard]] auto BodyHeight() -> float
    {
      if (!body_.has_value()) {
        return 0.0F;
      }
      const auto position
        = module_->Bodies().GetBodyPosition(module_->GetWorldId(), *body_);
      EXPECT_TRUE(position.has_value());
      return position.value_or(Vec3 { 0.0F }).z;
    }

    std::shared_ptr<scene::Scene> scene_;
    std::unique_ptr<PhysicsModule> module_;
    engine::FrameContext frame_ {};
    co::testing::TestEventLoop loop_;
    scene::SceneNode lift_ {};
    std::optional<BodyId> body_;
    //! Where the rules put the lift in each tick of the frame.
    std::vector<float> rules_;
  };

} // namespace

NOLINT_TEST_F(KinematicMotionTest, MovesEquallyFarInEachStepOfAFrame)
{
  MoveLiftTo(0.3F);
  const auto heights = RunFrame(3U);

  ASSERT_EQ(heights.size(), 3U);
  EXPECT_NEAR(heights.at(0), 0.1F, kTolerance);
  EXPECT_NEAR(heights.at(1), 0.2F, kTolerance);
  EXPECT_NEAR(heights.at(2), 0.3F, kTolerance);
}

//! What the rules move is there at the end of the same tick, also when the
//! frame has several.
NOLINT_TEST_F(KinematicMotionTest, RulesMoveItInTheSameTick)
{
  const auto heights = RunFrameWithRules({ 0.1F, 0.4F, 0.2F });

  ASSERT_EQ(heights.size(), 3U);
  EXPECT_NEAR(heights.at(0), 0.1F, kTolerance);
  EXPECT_NEAR(heights.at(1), 0.4F, kTolerance);
  EXPECT_NEAR(heights.at(2), 0.2F, kTolerance);
  for (const auto height : RunFrame(2U)) {
    EXPECT_NEAR(height, 0.2F, kTolerance);
  }
}

NOLINT_TEST_F(KinematicMotionTest, StaysWhereItArrived)
{
  MoveLiftTo(0.3F);
  std::ignore = RunFrame(2U);

  for (const auto steps : { 0U, 1U, 3U, 2U }) {
    for (const auto height : RunFrame(steps)) {
      EXPECT_NEAR(height, 0.3F, kTolerance);
    }
  }
}

NOLINT_TEST_F(KinematicMotionTest, KeepsUpWhileItIsWritten)
{
  constexpr auto kRise = 0.06F;
  auto written = 0.0F;
  for (const auto steps : { 2U, 1U, 0U, 1U, 3U, 2U }) {
    written += kRise;
    MoveLiftTo(written);
    const auto heights = RunFrame(steps);
    if (!heights.empty()) {
      EXPECT_NEAR(heights.back(), written, kTolerance);
    }
  }
}

//! A crate stands halfway. The lift that is teleported to the other side has no
//! way, and the one that is moved there has.
NOLINT_TEST_F(KinematicMotionTest, TeleportedLiftPushesNobody)
{
  constexpr auto kHalfway = Vec3 { 0.0F, 0.1F, 2.0F };
  constexpr auto kOtherSide = 4.0F;
  const auto crate = AddCrate(kHalfway);
  ASSERT_HAS_VALUE(crate);

  // It is moved in the same frame, which does not count.
  MoveLiftTo(kHalfway.z);
  TeleportLiftTo(kOtherSide);
  for (const auto height : RunFrame(8U)) {
    EXPECT_NEAR(height, kOtherSide, kTolerance);
  }
  EXPECT_EQ(SpeedOfLift(), 0.0F);
  EXPECT_NEAR(glm::distance(PositionOf(*crate), kHalfway), 0.0F, kTolerance);

  MoveLiftTo(0.0F);
  std::ignore = RunFrame(8U);
  EXPECT_GT(glm::distance(PositionOf(*crate), kHalfway), 0.1F);
}

} // namespace oxygen::physics::test
