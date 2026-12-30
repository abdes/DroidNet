//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "EngineLoop_fixture.h"
#include "TicksOfFrames.h"
#include <glm/geometric.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Phase.h>
#include <Oxygen/Core/Tick.h>
#include <Oxygen/Core/Time/SimulationClock.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Physics/Body/BodyDesc.h>
#include <Oxygen/Physics/Events/PhysicsEvents.h>
#include <Oxygen/Physics/Handles.h>
#include <Oxygen/Physics/Shape.h>
#include <Oxygen/Physics/System/IBodyApi.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/PhysicsModule/ScenePhysics.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::observer_ptr;
using oxygen::Quat;
using oxygen::Vec3;
using oxygen::core::PhaseId;
using oxygen::engine::EngineModule;
using oxygen::engine::FrameContext;
using oxygen::engine::ModulePhaseMask;
using oxygen::engine::ModulePriority;
using oxygen::engine::test::kTicksAt144;
using oxygen::engine::test::kTicksAt25;
using oxygen::engine::test::kTicksAt60;
using oxygen::engine::test::TickSchedule;
using oxygen::engine::test::TicksOfFrames;
using oxygen::physics::PhysicsModule;
using oxygen::physics::ScenePhysics;
using oxygen::physics::body::BodyFlags;
using oxygen::physics::body::BodySettings;
using oxygen::physics::body::BodyType;
using oxygen::physics::events::PhysicsEventType;
using oxygen::scene::Scene;
using oxygen::scene::SceneNode;

constexpr auto kGameSeed = 7U;
constexpr auto kFiringTick = 30U;
constexpr auto kBulletSpeed = 60.0F;
//! Before physics, as scripts are.
constexpr auto kRulesPriority = ModulePriority { 100U };

struct Place {
  Vec3 position { 0.0F, 0.0F, 0.0F };
  Quat rotation { 1.0F, 0.0F, 0.0F, 0.0F };

  auto operator==(const Place&) const -> bool = default;
};

//! What the rules find at the beginning of a tick.
struct TickRecord {
  oxygen::engine::Tick tick;
  //! Where the bodies are, in the order in which they were made.
  std::vector<Place> bodies;
  float bullet_speed { 0.0F };

  auto operator==(const TickRecord&) const -> bool = default;
};

//! What became of a game.
struct GameRecord {
  std::vector<TickRecord> ticks;
  //! The tick of each time that the rules were told of the bullet hitting the
  //! barrel.
  std::vector<std::uint32_t> hits_told;
  //! How far a node was from its body at most, when the rules looked at both.
  float farthest_node { 0.0F };
};

//! A bullet hits a barrel with two crates on it. The barrel is gone, and the
//! crates fall. Beside it, the wind pushes a crate.
class BarrelGame final : public EngineModule {
  OXYGEN_TYPED(BarrelGame)

public:
  BarrelGame(const TicksOfFrames ticks, const std::uint32_t tick_count,
    const observer_ptr<PhysicsModule> physics, const observer_ptr<Scene> scene,
    const observer_ptr<GameRecord> record,
    std::function<oxygen::time::SimulationClock&()> clock)
    : schedule_(ticks)
    , tick_count_(tick_count)
    , physics_(physics)
    , scene_(scene)
    , record_(record)
    , clock_(std::move(clock))
  {
  }

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return "BarrelGame";
  }

  [[nodiscard]] auto GetPriority() const noexcept -> ModulePriority override
  {
    return kRulesPriority;
  }

  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> ModulePhaseMask override
  {
    return oxygen::engine::MakeModuleMask<PhaseId::kFrameStart,
      PhaseId::kFixedSimulation, PhaseId::kFixedSceneMutation>();
  }

  auto OnAttached(observer_ptr<oxygen::IAsyncEngine> /*engine*/) noexcept
    -> bool override
  {
    return true;
  }

  auto OnFrameStart(const observer_ptr<FrameContext> context) -> void override
  {
    context->SetScene(scene_);
    schedule_.PlanNextFrame(clock_());
  }

  //! The rules.
  auto OnFixedSimulation(const observer_ptr<FrameContext> context)
    -> oxygen::co::Co<> override
  {
    if (tick_ == 0U) {
      MakeThings();
    }
    if (tick_ < tick_count_) {
      Record(context->GetTick());
    }
    if (const auto hits = CountHitsOfBarrel(); hits > 0) {
      record_->hits_told.insert(record_->hits_told.end(), hits, tick_);
      is_barrel_to_go_ = !things_[kBarrel].is_gone;
    }
    if (tick_ == kFiringTick) {
      Fire();
    }
    PushCrateWithWind();
    ++tick_;
    co_return;
  }

  auto OnFixedSceneMutation(observer_ptr<FrameContext> /*context*/)
    -> oxygen::co::Co<> override
  {
    if (std::exchange(is_barrel_to_go_, false)) {
      CHECK_F(scene_->DestroyNode(things_[kBarrel].node),
        "the barrel must be there until it is hit");
      things_[kBarrel].is_gone = true;
    }
    co_return;
  }

private:
  enum : std::uint8_t {
    kBarrel = 0U,
    kBullet = 1U,
    kCrateInTheWind = 2U,
  };

  struct Thing {
    SceneNode node;
    oxygen::physics::BodyId body;
    bool is_gone { false };
  };

  auto MakeThings() -> void
  {
    constexpr auto kHalf = Vec3 { 0.5F, 0.5F, 0.5F };
    const auto box = BodySettings {
      .type = BodyType::kDynamic,
      .shape = oxygen::physics::BoxShape { .extents = kHalf },
    };
    const auto bullet = BodySettings {
      .type = BodyType::kDynamic,
      .flags = BodyFlags::kEnableContinuousCollisionDetection,
      .shape = oxygen::physics::SphereShape { .radius = 0.2F },
      .linear_damping = 0.0F,
      .gravity_factor = 0.0F,
    };

    Make("barrel", { 0.0F, 0.0F, 0.5F }, box);
    Make("bullet", { -10.0F, 0.0F, 0.6F }, bullet);
    Make("crate-in-the-wind", { 0.0F, 20.0F, 0.5F }, box);
    Make("crate-1", { 0.1F, 0.0F, 1.5F }, box);
    Make("crate-2", { -0.1F, 0.0F, 2.5F }, box);
    Make("ground", { 0.0F, 0.0F, -0.5F },
      BodySettings {
        .type = BodyType::kStatic,
        .shape
        = oxygen::physics::BoxShape { .extents = { 100.0F, 100.0F, 0.5F } },
      });
  }

  auto Make(const std::string& name, const Vec3& position,
    const BodySettings& settings) -> void
  {
    auto node = scene_->CreateNode(name);
    CHECK_F(node.GetTransform().SetLocalPosition(position));
    scene_->Update();
    const auto body = ScenePhysics::AttachRigidBody(physics_, node, settings);
    CHECK_F(body.has_value(), "'{}' must get its body", name);
    things_.push_back(Thing { .node = node, .body = *body });
  }

  auto Record(const oxygen::engine::Tick& tick) -> void
  {
    const auto world = physics_->GetWorldId();
    const auto& bodies = physics_->Bodies();
    auto record = TickRecord { .tick = tick };
    for (auto& thing : things_) {
      auto place = Place {};
      if (!thing.is_gone) {
        place.position = *bodies.GetBodyPosition(world, thing.body);
        place.rotation = *bodies.GetBodyRotation(world, thing.body);
        const auto node_position = thing.node.GetTransform().GetWorldPosition();
        record_->farthest_node = std::max(record_->farthest_node,
          node_position ? glm::distance(*node_position, place.position)
                        : std::numeric_limits<float>::infinity());
      }
      record.bodies.push_back(place);
    }
    record.bullet_speed
      = bodies.GetLinearVelocity(world, things_[kBullet].body)->x;
    record_->ticks.push_back(std::move(record));
  }

  auto CountHitsOfBarrel() -> std::ptrdiff_t
  {
    const auto barrel = things_[kBarrel].body;
    const auto bullet = things_[kBullet].body;
    return std::ranges::count_if(physics_->ConsumeSceneEvents(),
      [&](const PhysicsModule::ScenePhysicsEvent& event) -> bool {
        const auto& raw = event.raw_event;
        const auto is_ours = (raw.body_a == barrel && raw.body_b == bullet)
          || (raw.body_a == bullet && raw.body_b == barrel);
        return is_ours && event.type == PhysicsEventType::kContactBegin;
      });
  }

  auto Fire() -> void
  {
    const auto is_fired
      = physics_->Bodies()
          .SetLinearVelocity(physics_->GetWorldId(), things_[kBullet].body,
            { kBulletSpeed, 0.0F, 0.0F })
          .has_value();
    CHECK_F(is_fired);
  }

  auto PushCrateWithWind() -> void
  {
    const auto is_pushed
      = physics_->Bodies()
          .AddForce(physics_->GetWorldId(), things_[kCrateInTheWind].body,
            { 8.0F, 0.0F, 0.0F })
          .has_value();
    CHECK_F(is_pushed);
  }

  TickSchedule schedule_;
  std::uint32_t tick_count_;
  observer_ptr<PhysicsModule> physics_;
  observer_ptr<Scene> scene_;
  observer_ptr<GameRecord> record_;
  std::function<oxygen::time::SimulationClock&()> clock_;
  std::vector<Thing> things_;
  std::uint32_t tick_ { 0U };
  bool is_barrel_to_go_ { false };
};

//! Plays the game of the barrel, each time with another engine, simulation and
//! scene, as another machine would.
class TickTest : public oxygen::engine::test::EngineLoopTest {
protected:
  auto Play(const TicksOfFrames ticks, const std::uint32_t tick_count)
    -> GameRecord
  {
    TearDown();
    SetUp();

    auto record = GameRecord {};
    const auto scene = std::make_shared<Scene>("barrel");
    auto physics
      = std::make_unique<PhysicsModule>(oxygen::engine::kPhysicsModulePriority);
    AddModule(std::make_unique<BarrelGame>(ticks, tick_count,
      observer_ptr { physics.get() }, observer_ptr { scene.get() },
      observer_ptr { &record }, [this] -> oxygen::time::SimulationClock& {
        return Engine().GetSimulationClock();
      }));
    AddModule(std::move(physics));

    auto config = TickSchedule { ticks }.MakeConfig(tick_count);
    config.game_seed = kGameSeed;
    Run(config);
    // The modules leave before their scene does.
    DestroyEngine();
    EXPECT_EQ(record.ticks.size(), tick_count);
    return record;
  }
};

//! The first tick in which two games are not the same.
auto FindFirstDifference(const GameRecord& one, const GameRecord& other)
  -> std::optional<std::uint32_t>
{
  const auto [mine, theirs] = std::ranges::mismatch(one.ticks, other.ticks);
  if (mine == one.ticks.end() && theirs == other.ticks.end()) {
    return std::nullopt;
  }
  return static_cast<std::uint32_t>(mine - one.ticks.begin());
}

//! The first tick in which the bullet is slower than it was fired.
auto FindFirstTickAfterHit(const GameRecord& game)
  -> std::optional<std::uint32_t>
{
  for (auto tick = kFiringTick + 1U; tick < game.ticks.size(); ++tick) {
    if (game.ticks[tick].bullet_speed < 0.9F * kBulletSpeed) {
      return tick;
    }
  }
  return std::nullopt;
}

//! The same shot has the same result, however many pictures the machine makes:
//! the hit is told in the same tick, and all things are at the same places in
//! each of three seconds, bit for bit.
NOLINT_TEST_F(TickTest, GameIsTheSameAtAnyNumberOfPictures)
{
  constexpr auto kTicks = 180U;

  // Act
  const auto at_25 = Play(kTicksAt25, kTicks);
  const auto at_60 = Play(kTicksAt60, kTicks);
  const auto at_144 = Play(kTicksAt144, kTicks);

  // Assert
  EXPECT_EQ(at_25.hits_told, at_60.hits_told);
  EXPECT_EQ(at_144.hits_told, at_60.hits_told);
  EXPECT_EQ(FindFirstDifference(at_25, at_60), std::nullopt);
  EXPECT_EQ(FindFirstDifference(at_144, at_60), std::nullopt);
}

//! A hit is told once, at the beginning of the tick after it, also when both
//! ticks are in the same frame.
NOLINT_TEST_F(TickTest, HitIsToldOnceInTheNextTick)
{
  constexpr auto kTicks = 60U;

  // Act
  const auto game = Play(kTicksAt25, kTicks);

  // Assert
  const auto after_hit = FindFirstTickAfterHit(game);
  ASSERT_HAS_VALUE(after_hit);
  EXPECT_EQ(game.hits_told, std::vector { *after_hit });
}

//! Whoever asks a node where it is gets the place that the last step has given
//! to its body, also when nobody draws the scene.
NOLINT_TEST_F(TickTest, NodesAreWhereTheirBodiesAre)
{
  constexpr auto kTicks = 60U;
  constexpr auto kTolerance = 1.0e-4F;

  // Act
  const auto game = Play(kTicksAt25, kTicks);

  // Assert
  EXPECT_LT(game.farthest_node, kTolerance);
}

//! The same ticks give the same game when they run again.
NOLINT_TEST_F(TickTest, SameTicksGiveTheSameGameAgain)
{
  constexpr auto kTicks = 600U;

  // Act
  const auto first = Play(kTicksAt60, kTicks);
  const auto second = Play(kTicksAt60, kTicks);

  // Assert
  EXPECT_EQ(first.hits_told, second.hits_told);
  EXPECT_EQ(FindFirstDifference(first, second), std::nullopt);
}

//! Ticks are counted from the beginning of the game, and no two of them throw
//! the same dice.
NOLINT_TEST_F(TickTest, EachTickHasItsNumberAndItsSeed)
{
  constexpr auto kTicks = 100U;

  // Act
  const auto game = Play(kTicksAt144, kTicks);

  // Assert
  auto seeds = std::set<std::uint64_t> {};
  for (auto tick = 0U; tick < kTicks; ++tick) {
    EXPECT_EQ(game.ticks[tick].tick.number, tick + 1U);
    seeds.insert(game.ticks[tick].tick.random_seed);
  }
  EXPECT_EQ(seeds.size(), kTicks);
}

//! Moves a crate in gameplay and in scene mutation. At the beginning of each
//! phase, it notes how many moves a listener has heard of.
class CrateMover final : public EngineModule,
                         public oxygen::scene::ISceneObserver {
  OXYGEN_TYPED(CrateMover)

public:
  CrateMover(
    const observer_ptr<Scene> scene, const observer_ptr<std::vector<int>> heard)
    : scene_(scene)
    , crate_(scene->CreateNode("crate"))
    , heard_(heard)
  {
  }

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return "CrateMover";
  }

  [[nodiscard]] auto GetPriority() const noexcept -> ModulePriority override
  {
    return kRulesPriority;
  }

  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> ModulePhaseMask override
  {
    return oxygen::engine::MakeModuleMask<PhaseId::kFrameStart,
      PhaseId::kGameplay, PhaseId::kSceneMutation, PhaseId::kPublishViews>();
  }

  auto OnFrameStart(const observer_ptr<FrameContext> context) -> void override
  {
    context->SetScene(scene_);
    CHECK_F(scene_->RegisterObserver(observer_ptr { this }));
  }

  auto OnGameplay(observer_ptr<FrameContext> /*context*/)
    -> oxygen::co::Co<> override
  {
    heard_->push_back(moves_);
    MoveTo(1.0F);
    co_return;
  }

  auto OnSceneMutation(observer_ptr<FrameContext> /*context*/)
    -> oxygen::co::Co<> override
  {
    heard_->push_back(moves_);
    MoveTo(2.0F);
    co_return;
  }

  auto OnPublishViews(observer_ptr<FrameContext> /*context*/)
    -> oxygen::co::Co<> override
  {
    heard_->push_back(moves_);
    co_return;
  }

  auto OnShutdown() noexcept -> void override
  {
    static_cast<void>(scene_->UnregisterObserver(observer_ptr { this }));
  }

  auto OnTransformChanged(const oxygen::scene::NodeHandle& /*node*/) noexcept
    -> void override
  {
    ++moves_;
  }

private:
  auto MoveTo(const float height) -> void
  {
    CHECK_F(crate_.GetTransform().SetLocalPosition({ 0.0F, 0.0F, height }));
  }

  observer_ptr<Scene> scene_;
  SceneNode crate_;
  observer_ptr<std::vector<int>> heard_;
  int moves_ { 0 };
};

//! What a phase of the frame has changed is told before the next one begins.
NOLINT_TEST_F(TickTest, ChangesOfAPhaseAreToldBeforeTheNextOne)
{
  const auto scene = std::make_shared<Scene>("yard");
  std::vector<int> heard;
  AddModule(std::make_unique<CrateMover>(
    observer_ptr { scene.get() }, observer_ptr { &heard }));

  Run(oxygen::EngineConfig { .frame_count = 1U });
  DestroyEngine();

  EXPECT_EQ(heard, (std::vector<int> { 0, 1, 2 }));
}

} // namespace
