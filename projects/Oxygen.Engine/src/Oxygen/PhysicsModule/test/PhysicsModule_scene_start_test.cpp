//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Base/Sha256.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Cooker/testing/PhysicsSidecarBuilder.h>
#include <Oxygen/Cooker/testing/SceneBuilder.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PhysicsResource.h>
#include <Oxygen/Data/PhysicsSceneAsset.h>
#include <Oxygen/Physics/Body/BodyDesc.h>
#include <Oxygen/Physics/Character/CharacterController.h>
#include <Oxygen/Physics/PhysicsError.h>
#include <Oxygen/Physics/Shape.h>
#include <Oxygen/PhysicsModule/CookedScenePhysics.h>
#include <Oxygen/PhysicsModule/ScenePhysics.h>
#include <Oxygen/PhysicsModule/test/PhysicsModule_test_fixture.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Serio/Testing/TestBytes.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::physics::test {

namespace {

  namespace pak = data::pak::physics;
  using cooker::testing::PhysicsSidecarBuilder;
  using cooker::testing::SceneBuilder;

  const auto kScene = data::AssetKey::FromVirtualPath("/Game/Yard.oscene");
  const auto kPhysics = data::AssetKey::FromVirtualPath("/Game/Yard.opscene");
  const auto kBox = data::AssetKey::FromVirtualPath("/Game/Box.ocshape");
  const auto kWood = data::AssetKey::FromVirtualPath("/Game/Wood.opmat");
  const auto kJointData = data::AssetKey::FromVirtualPath("/Game/Joint.data");
  const auto kCartData = data::AssetKey::FromVirtualPath("/Game/Cart.data");
  const auto kFlagData = data::AssetKey::FromVirtualPath("/Game/Flag.data");
  constexpr auto kHeight = 4.0F;

  auto Prepared(const pak::PhysicsResourceFormat format)
    -> std::shared_ptr<const data::PhysicsResource>
  {
    const auto bytes = std::vector<std::byte>(3U, std::byte { 9 });
    return std::make_shared<const data::PhysicsResource>(
      pak::PhysicsResourceDesc {
        .size_bytes = 3U,
        .format = format,
        .content_hash = base::ComputeSha256(bytes),
      },
      serio::testing::OwnedBytes(bytes));
  }

  //! A yard with one of everything. Everything stands on a table, away from the
  //! origin. The simulation is a fake one, which takes any prepared data.
  class SceneStartTest : public PhysicsModuleSyncTest {
  protected:
    auto SetUp() -> void override
    {
      PhysicsModuleSyncTest::SetUp();
      const auto dynamic = Body(pak::PhysicsBodyType::kDynamic);
      const auto wheel = Body(pak::PhysicsBodyType::kKinematic);
      bindings_.RigidBody(post_, kBox, kWood)
        .RigidBody(crate_, kBox, kWood, dynamic)
        .RigidBody(cart_, kBox, kWood, dynamic)
        .RigidBody(left_, kBox, kWood, wheel)
        .RigidBody(right_, kBox, kWood, wheel)
        .Collider(door_, kBox, kWood)
        .Character(guard_, kBox)
        .SoftBody(flag_, kFlagData, SoftBody())
        .Joint(post_, crate_, kJointData)
        .Vehicle(cart_, kCartData)
        .Wheel(cart_, { .node = left_ })
        .Wheel(cart_,
          {
            .node = right_,
            .side = pak::VehicleWheelSide::kRight,
          })
        .Aggregate(table_);
      BuildScene();
    }

    static auto Body(const pak::PhysicsBodyType type)
      -> pak::RigidBodyBindingRecord
    {
      auto record = pak::RigidBodyBindingRecord {};
      record.body_type = type;
      return record;
    }

    static auto SoftBody() -> pak::SoftBodyBindingRecord
    {
      auto record = pak::SoftBodyBindingRecord {};
      record.solver_iteration_count = 4U;
      return record;
    }

    //! Builds the scene as the instantiation does: the nodes in their order,
    //! and what is written is reported to who listens later.
    auto BuildScene() -> void
    {
      yard_scene_ = std::make_shared<scene::Scene>("Yard");
      yard_scene_->CollectMutationsStart();
      nodes_.clear();
      nodes_.push_back(yard_scene_->CreateNode("Table"));
      EXPECT_TRUE(nodes_.front().GetTransform().SetLocalPosition(
        { 0.0F, 0.0F, kHeight }));
      for (auto index = 1U; index < yard_.NodeCount(); ++index) {
        auto node = yard_scene_->CreateChildNode(nodes_.front(), "Thing");
        ASSERT_HAS_VALUE(node);
        EXPECT_TRUE(node->GetTransform().SetLocalPosition(
          { static_cast<float>(index), 0.0F, 0.0F }));
        nodes_.push_back(*node);
      }
    }

    //! The physics of the yard, with the prepared data `prepared`.
    auto Cooked(CookedScenePhysics::PreparedData prepared) const
      -> CookedScenePhysics
    {
      return CookedScenePhysics {
        std::make_shared<const data::PhysicsSceneAsset>(
          kPhysics, bindings_.Bytes(kScene, yard_.Bytes(), "Yard")),
        shapes_,
        std::move(prepared),
      };
    }

    static auto AllPreparedData() -> CookedScenePhysics::PreparedData
    {
      using Format = pak::PhysicsResourceFormat;
      return {
        { kJointData, Prepared(Format::kJoltConstraintBinary) },
        { kCartData, Prepared(Format::kJoltVehicleConstraintBinary) },
        { kFlagData, Prepared(Format::kJoltSoftBodySharedSettingsBinary) },
      };
    }

    auto Start(const CookedScenePhysics& physics)
      -> Result<void, ScenePhysicsFailure>
    {
      return module_->StartScenePhysics(*yard_scene_, nodes_, physics);
    }

    //! The physics does not start, for `reason`, and leaves nothing behind.
    //! Returns what the failure says.
    auto ExpectNoStart(const CookedScenePhysics& physics,
      const ScenePhysicsError reason) -> std::string
    {
      const auto started = Start(physics);
      ExpectNothingSimulated();
      if (!started.has_error()) {
        ADD_FAILURE() << "the physics has started";
        return {};
      }
      EXPECT_EQ(started.error().error, reason);
      return started.error().message;
    }

    auto ExpectNothingSimulated() -> void
    {
      EXPECT_TRUE(FakeState().bodies.empty());
      EXPECT_TRUE(FakeState().characters.empty());
      EXPECT_TRUE(FakeState().soft_bodies.empty());
      EXPECT_TRUE(FakeState().vehicles.empty());
      EXPECT_TRUE(FakeState().aggregates.empty());
    }

    [[nodiscard]] auto NodeOf(const cooker::testing::SceneNode node) const
      -> scene::NodeHandle
    {
      return nodes_.at(node.Index()).GetHandle();
    }

    [[nodiscard]] auto Module() const -> observer_ptr<PhysicsModule>
    {
      return observer_ptr { module_.get() };
    }

    SceneBuilder yard_ { "Yard" };
    cooker::testing::SceneNode table_ = yard_.Node("Table");
    cooker::testing::SceneNode post_ = yard_.Node("Post", table_);
    cooker::testing::SceneNode crate_ = yard_.Node("Crate", table_);
    cooker::testing::SceneNode cart_ = yard_.Node("Cart", table_);
    cooker::testing::SceneNode left_ = yard_.Node("Left", table_);
    cooker::testing::SceneNode right_ = yard_.Node("Right", table_);
    cooker::testing::SceneNode door_ = yard_.Node("Door", table_);
    cooker::testing::SceneNode guard_ = yard_.Node("Guard", table_);
    cooker::testing::SceneNode flag_ = yard_.Node("Flag", table_);
    PhysicsSidecarBuilder bindings_;
    CookedScenePhysics::Shapes shapes_ {
      { kBox, CookedScenePhysics::Shape {} },
    };
    std::shared_ptr<scene::Scene> yard_scene_;
    std::vector<scene::SceneNode> nodes_;
  };

} // namespace

NOLINT_TEST_F(SceneStartTest, CreatesEachKindOnItsNode)
{
  const auto started = Start(Cooked(AllPreparedData()));

  ASSERT_FALSE(started.has_error()) << started.error().message;
  EXPECT_EQ(FakeState().bodies.size(), 6U);
  for (const auto node : { post_, crate_, cart_, left_, right_, door_ }) {
    EXPECT_TRUE(ScenePhysics::GetRigidBody(Module(), NodeOf(node)).has_value());
  }
  EXPECT_TRUE(ScenePhysics::GetCharacter(Module(), NodeOf(guard_)).has_value());
  EXPECT_TRUE(FakeState().soft_bodies.contains(
    module_->GetAggregateIdForNode(NodeOf(flag_))));
  EXPECT_TRUE(FakeState().vehicles.contains(
    module_->GetAggregateIdForNode(NodeOf(cart_))));
  const auto group = module_->GetAggregateIdForNode(NodeOf(table_));
  ASSERT_TRUE(FakeState().aggregates.contains(group));
  EXPECT_EQ(FakeState().aggregates.at(group).size(), 5U);
}

//! The scene has not computed its places in the world yet.
NOLINT_TEST_F(SceneStartTest, BodiesStartWhereTheirNodesAreInTheWorld)
{
  ASSERT_FALSE(Start(Cooked(AllPreparedData())).has_error());

  const auto crate = ScenePhysics::GetRigidBody(Module(), NodeOf(crate_));
  ASSERT_HAS_VALUE(crate);
  EXPECT_EQ(FakeState().bodies.at(*crate).position,
    (Vec3 { static_cast<float>(crate_.Index()), 0.0F, kHeight }));
  const auto guard = ScenePhysics::GetCharacter(Module(), NodeOf(guard_));
  ASSERT_HAS_VALUE(guard);
  EXPECT_EQ(FakeState().characters.at(*guard).position,
    (Vec3 { static_cast<float>(guard_.Index()), 0.0F, kHeight }));
}

//! The groups come last, so everything else exists when this one fails.
NOLINT_TEST_F(SceneStartTest, NothingStaysWhenOnePartFails)
{
  bindings_.Aggregate(yard_.Node("Nothing below it", table_));
  BuildScene();

  ExpectNoStart(Cooked(AllPreparedData()), ScenePhysicsError::kRefused);
  EXPECT_GT(FakeState().vehicle_create_calls, 0U);
}

NOLINT_TEST_F(SceneStartTest, RefusesTheDataOfSomethingElse)
{
  auto prepared = AllPreparedData();
  prepared.at(kCartData) = prepared.at(kJointData);

  ExpectNoStart(Cooked(std::move(prepared)), ScenePhysicsError::kRefused);
}

NOLINT_TEST_F(SceneStartTest, RefusesASecondBodyOnANode)
{
  bindings_.Collider(crate_, kBox, kWood);

  ExpectNoStart(Cooked(AllPreparedData()), ScenePhysicsError::kRefused);
}

//! The simulation would take it, and the wheels would stay behind.
NOLINT_TEST_F(SceneStartTest, RefusesAWheelThatCannotMove)
{
  const auto wreck = yard_.Node("Wreck", table_);
  bindings_.RigidBody(wreck, kBox, kWood, Body(pak::PhysicsBodyType::kDynamic))
    .Vehicle(wreck, kCartData)
    .Wheel(wreck, { .node = left_ })
    .Wheel(wreck, { .node = post_, .side = pak::VehicleWheelSide::kRight });
  BuildScene();

  ExpectNoStart(Cooked(AllPreparedData()), ScenePhysicsError::kRefused);
}

NOLINT_TEST_F(SceneStartTest, RefusesADynamicBodyThatIsASurface)
{
  shapes_.at(kBox).desc.geometry = TriangleMeshShape {};

  ExpectNoStart(Cooked(AllPreparedData()), ScenePhysicsError::kRefused);
}

//! The message names the setting, so that its author finds it.
NOLINT_TEST_F(SceneStartTest, RefusalNamesTheWrongSetting)
{
  auto record = SoftBody();
  record.edge_compliance = -1.0F;
  bindings_.SoftBody(yard_.Node("Sail", table_), kFlagData, record);
  BuildScene();

  const auto message
    = ExpectNoStart(Cooked(AllPreparedData()), ScenePhysicsError::kRefused);

  EXPECT_THAT(message, ::testing::HasSubstr("edge_compliance"));
}

NOLINT_TEST_F(SceneStartTest, RefusesOtherNodesThanItsOwn)
{
  nodes_.pop_back();

  ExpectNoStart(Cooked(AllPreparedData()), ScenePhysicsError::kOtherScene);
}

NOLINT_TEST_F(SceneStartTest, TakesThePlaceOfTheSceneBefore)
{
  auto old_crate = scene_->CreateNode("OldCrate");
  ASSERT_HAS_VALUE(AttachBody(old_crate, body::BodyType::kDynamic));

  ASSERT_FALSE(Start(Cooked(AllPreparedData())).has_error());

  EXPECT_EQ(FakeState().bodies.size(), 6U);
  EXPECT_FALSE(
    ScenePhysics::GetRigidBody(Module(), old_crate.GetHandle()).has_value());
}

//! The frame that shows the scene hears what was written while it was built.
//! This moves neither the characters nor the bodies.
NOLINT_TEST_F(SceneStartTest, SceneIsStillWhereItWasBuiltInItsFirstFrame)
{
  ASSERT_FALSE(Start(Cooked(AllPreparedData())).has_error());

  yard_scene_->CollectMutationsEnd();
  SetActiveScene(yard_scene_);
  RunFrameStart();
  RunFixedSimulation();
  yard_scene_->SyncObservers();
  RunSceneMutation();
  yard_scene_->Update();

  EXPECT_EQ(FakeState().bodies.size(), 6U);
  EXPECT_EQ(FakeState().character_move_calls, 0U);
  const auto crate = nodes_.at(crate_.Index()).GetTransform();
  EXPECT_EQ(crate.GetWorldPosition(),
    (Vec3 { static_cast<float>(crate_.Index()), 0.0F, kHeight }));
}

//! A script can destroy them. The module must not do it again with the scene.
NOLINT_TEST_F(SceneStartTest, DestroyedVehicleAndSoftBodyAreForgotten)
{
  ASSERT_FALSE(Start(Cooked(AllPreparedData())).has_error());
  const auto world = module_->GetWorldId();
  const auto cart = module_->GetAggregateIdForNode(NodeOf(cart_));
  const auto flag = module_->GetAggregateIdForNode(NodeOf(flag_));

  EXPECT_TRUE(module_->DestroyVehicle(world, cart).has_value());
  EXPECT_TRUE(module_->DestroySoftBody(world, flag).has_value());

  EXPECT_FALSE(module_->HasAggregateForNode(NodeOf(cart_)));
  EXPECT_FALSE(module_->HasAggregateForNode(NodeOf(flag_)));
  EXPECT_TRUE(module_->DestroyVehicle(world, cart).has_error());
  // The frame has another scene, so the module leaves this one.
  RunFrameStart();
  ExpectNothingSimulated();
}

NOLINT_TEST_F(PhysicsModuleSyncTest, NewSceneAtTheAddressOfAnOldOneIsSeen)
{
  // Both scenes are made in the same place, one after the other.
  const auto place = std::make_shared<std::optional<scene::Scene>>();
  const auto make_scene = [&place]() -> std::shared_ptr<scene::Scene> {
    return { &place->emplace("Yard"),
      [place](scene::Scene* /*scene*/) -> void { (*place).reset(); } };
  };
  SetActiveScene(make_scene());
  auto crate = scene_->CreateNode("Crate");
  ASSERT_HAS_VALUE(AttachBody(crate, body::BodyType::kDynamic));

  SetActiveScene(nullptr);
  SetActiveScene(make_scene());
  RunFrameStart();

  EXPECT_TRUE(FakeState().bodies.empty());
  auto barrel = scene_->CreateNode("Barrel");
  EXPECT_TRUE(AttachBody(barrel, body::BodyType::kDynamic).has_value());
}

NOLINT_TEST_F(PhysicsModuleSyncTest, EventsOfASceneAreGoneWithIt)
{
  RunFrameStart();
  FakeState().pending_events.emplace_back();
  RunSceneMutation();
  FakeState().pending_events.emplace_back();

  SetActiveScene(std::make_shared<scene::Scene>("Next"));
  RunFrameStart();
  RunSceneMutation();

  EXPECT_TRUE(module_->ConsumeSceneEvents().empty());
}

NOLINT_TEST_F(PhysicsModuleSyncTest, GravityIsAConsoleVariable)
{
  auto commands = commands::CommandRegistry {};
  auto console = console::Console { observer_ptr { &commands } };
  module_->RegisterConsoleBindings(observer_ptr { &console });
  const auto apply = [&]() -> void {
    module_->ApplyConsoleCVars(
      observer_ptr<const console::Console> { &console });
  };
  // The fake starts with another one. A value that nobody set changes nothing.
  const auto at_first = FakeState().gravity;
  apply();
  EXPECT_EQ(FakeState().gravity, at_first);

  EXPECT_EQ(
    console.Execute("phys.gravity 2.0").status, commands::ExecutionStatus::kOk);
  apply();

  EXPECT_EQ(FakeState().gravity, 2.0F * space::move::Down);
}

NOLINT_TEST_F(SceneStartTest, StatisticsCountWhatIsSimulated)
{
  auto commands = commands::CommandRegistry {};
  auto console = console::Console { observer_ptr { &commands } };
  module_->RegisterCommands(observer_ptr { &commands });
  ASSERT_FALSE(Start(Cooked(AllPreparedData())).has_error());

  const auto stats = console.Execute("phys.stats");

  EXPECT_EQ(stats.status, commands::ExecutionStatus::kOk);
  EXPECT_THAT(stats.output, ::testing::HasSubstr("bodies: 6"));
  EXPECT_THAT(stats.output, ::testing::HasSubstr("characters: 1"));
  EXPECT_THAT(stats.output, ::testing::HasSubstr("vehicles: 1"));
  EXPECT_THAT(stats.output, ::testing::HasSubstr("soft bodies: 1"));
  EXPECT_THAT(stats.output, ::testing::HasSubstr("groups: 1"));
}

NOLINT_TEST_F(PhysicsModuleSyncTest, SecondCharacterOfANodeIsRefused)
{
  auto node = scene_->CreateNode("Guard");
  RunFrameStart();
  const auto module = observer_ptr { module_.get() };
  ASSERT_HAS_VALUE(ScenePhysics::AttachCharacter(
    module, node, character::CharacterSettings {}));

  const auto second = ScenePhysics::AttachCharacterDetailed(
    module, node, character::CharacterSettings {});

  ASSERT_TRUE(second.has_error());
  EXPECT_EQ(second.error(), PhysicsError::kAlreadyExists);
  EXPECT_EQ(FakeState().characters.size(), 1U);
}

NOLINT_TEST_F(PhysicsModuleSyncTest, SecondBodyOfANodeIsRefused)
{
  auto node = scene_->CreateNode("Crate");
  const auto first = AttachBody(node, body::BodyType::kDynamic);
  ASSERT_HAS_VALUE(first);

  const auto second = ScenePhysics::AttachRigidBodyDetailed(
    observer_ptr { module_.get() }, node, body::BodySettings {});

  ASSERT_TRUE(second.has_error());
  EXPECT_EQ(second.error(), PhysicsError::kAlreadyExists);
  EXPECT_EQ(FakeState().bodies.size(), 1U);
  EXPECT_EQ(ScenePhysics::GetRigidBody(
              observer_ptr { module_.get() }, node.GetHandle()),
    first);
}

} // namespace oxygen::physics::test
