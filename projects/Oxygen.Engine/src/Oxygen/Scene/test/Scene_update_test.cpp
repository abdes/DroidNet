//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <tuple>
#include <vector>

#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/geometric.hpp>
#include <glm/mat4x4.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/Detail/GraphData.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneFlags.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/test/SceneTest.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::observer_ptr;
using oxygen::Vec3;
using oxygen::scene::ISceneObserver;
using oxygen::scene::NodeHandle;
using oxygen::scene::PointLight;
using oxygen::scene::Scene;
using oxygen::scene::SceneFlag;
using oxygen::scene::SceneNode;
using oxygen::scene::SceneNodeFlags;
using oxygen::scene::SceneNodeImpl;
using oxygen::scene::testing::FlagsOf;
using oxygen::scene::testing::Present;
using oxygen::scene::testing::SceneTest;

namespace {

constexpr auto kAllFlags = std::array {
  SceneNodeFlags::kVisible,
  SceneNodeFlags::kStatic,
  SceneNodeFlags::kCastsShadows,
  SceneNodeFlags::kReceivesShadows,
  SceneNodeFlags::kRayCastingSelectable,
  SceneNodeFlags::kIgnoreParentTransform,
};

//! Counts how often it hears that a light changed.
class LightWatcher final : public ISceneObserver {
public:
  auto OnLightChanged(const NodeHandle& /*node*/) noexcept -> void override
  {
    ++changes;
  }

  int changes { 0 };
};

auto IsShown(const SceneNode& node) -> bool
{
  return FlagsOf(node).GetEffectiveValue(SceneNodeFlags::kVisible);
}

class SceneUpdateTest : public SceneTest {
protected:
  [[nodiscard]] auto AddChild(SceneNode& parent) const -> SceneNode
  {
    auto child = scene_->CreateChildNode(parent, "child");
    EXPECT_TRUE(child.has_value());
    return child.value_or(SceneNode {});
  }
};

NOLINT_TEST_F(SceneUpdateTest, NeedsNoUpdateUntilSomethingChanges)
{
  auto node = scene_->CreateNode("node");
  EXPECT_TRUE(scene_->NeedsUpdate());
  scene_->Update();
  EXPECT_FALSE(scene_->NeedsUpdate());

  ASSERT_TRUE(node.GetTransform().SetLocalPosition({ 1.0F, 0.0F, 0.0F }));
  EXPECT_TRUE(scene_->NeedsUpdate());
  scene_->Update();
  EXPECT_FALSE(scene_->NeedsUpdate());

  ASSERT_TRUE(node.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, false));
  EXPECT_TRUE(scene_->NeedsUpdate());
  scene_->Update();
  EXPECT_FALSE(scene_->NeedsUpdate());
}

NOLINT_TEST_F(SceneUpdateTest, HiddenNodeHidesAllBelowThatFollowIt)
{
  auto crane = scene_->CreateNode("crane");
  auto arm = AddChild(crane);
  auto hook = AddChild(arm);
  auto lamp = AddChild(arm);
  auto bulb = AddChild(lamp);
  ASSERT_TRUE(lamp.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, true));
  scene_->Update();

  ASSERT_TRUE(crane.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, false));
  EXPECT_TRUE(IsShown(crane)) << "nothing changes before the update";
  scene_->Update();

  EXPECT_FALSE(IsShown(crane));
  EXPECT_FALSE(IsShown(arm));
  EXPECT_FALSE(IsShown(hook));
  EXPECT_TRUE(IsShown(lamp)) << "it has its own value";
  EXPECT_TRUE(IsShown(bulb)) << "it follows the lamp";
}

//! The order of the changes does not matter: a child that changed first must
//! still get what its parent becomes.
NOLINT_TEST_F(SceneUpdateTest, ChildThatChangedBeforeItsParentFollowsIt)
{
  auto parent = scene_->CreateNode("parent");
  auto child = AddChild(parent);
  scene_->Update();

  ASSERT_TRUE(child.GetFlags().SetInherited(SceneNodeFlags::kVisible, true));
  ASSERT_TRUE(child.GetTransform().SetLocalPosition({ 0.0F, 1.0F, 0.0F }));
  ASSERT_TRUE(parent.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, false));
  ASSERT_TRUE(parent.GetTransform().SetLocalPosition({ 10.0F, 0.0F, 0.0F }));
  scene_->Update();

  EXPECT_FALSE(IsShown(child));
  EXPECT_EQ(child.GetTransform().GetWorldPosition(), Vec3(10.0F, 1.0F, 0.0F));
}

//! A node takes its inherited flags from its new parent, though nobody touched
//! them.
NOLINT_TEST_F(SceneUpdateTest, NodeTakesTheFlagsOfItsNewParent)
{
  auto shown = scene_->CreateNode("shown");
  auto hidden = scene_->CreateNode("hidden");
  auto node = AddChild(shown);
  ASSERT_TRUE(hidden.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, false));
  scene_->Update();
  ASSERT_TRUE(IsShown(node));

  ASSERT_TRUE(scene_->ReparentNode(node, hidden));
  scene_->Update();
  EXPECT_FALSE(IsShown(node));

  ASSERT_TRUE(scene_->MakeNodeRoot(node));
  scene_->Update();
  EXPECT_TRUE(IsShown(node)) << "a root takes the defaults of the scene";
}

NOLINT_TEST_F(SceneUpdateTest, ReplacedFlagsReachTheChildren)
{
  auto parent = scene_->CreateNode("parent");
  auto child = AddChild(parent);
  scene_->Update();
  ASSERT_TRUE(IsShown(child));

  const auto hidden = SceneNode::Flags {}.SetFlag(
    SceneNodeFlags::kVisible, SceneFlag {}.SetEffectiveValueBit(false));
  ASSERT_TRUE(parent.GetFlags().Replace(hidden));
  EXPECT_FALSE(IsShown(parent)) << "effective values count at once";
  scene_->Update();
  EXPECT_FALSE(IsShown(child));
}

NOLINT_TEST_F(SceneUpdateTest, ChangedNodeThatIsGoneIsForgotten)
{
  auto parent = scene_->CreateNode("parent");
  auto child = AddChild(parent);
  scene_->Update();

  ASSERT_TRUE(child.GetTransform().SetLocalPosition({ 1.0F, 0.0F, 0.0F }));
  ASSERT_TRUE(scene_->DestroyNode(child));
  scene_->Update();
  EXPECT_FALSE(scene_->NeedsUpdate());
}

NOLINT_TEST_F(SceneUpdateTest, WatchersHearOfALightThatIsHiddenByItsParent)
{
  LightWatcher watcher;
  auto group = scene_->CreateNode("group");
  auto lamp = AddChild(group);
  ASSERT_TRUE(lamp.GetLight<PointLight>().Attach());
  scene_->Update();
  ASSERT_TRUE(
    scene_->RegisterObserver(observer_ptr<ISceneObserver> { &watcher }));
  scene_->SyncObservers();
  watcher.changes = 0;

  scene_->Update();
  scene_->SyncObservers();
  EXPECT_EQ(watcher.changes, 0) << "nothing changed";

  ASSERT_TRUE(group.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, false));
  scene_->Update();
  scene_->SyncObservers();
  EXPECT_EQ(watcher.changes, 1);

  ASSERT_TRUE(
    scene_->UnregisterObserver(observer_ptr<ISceneObserver> { &watcher }));
}

//! Changes a scene at random, and compares each node with what the rules say.
class SceneRandomEditsTest : public SceneUpdateTest,
                             public ::testing::WithParamInterface<unsigned> {
protected:
  auto EditOnce() -> void
  {
    std::erase_if(
      nodes_, [](const SceneNode& node) -> bool { return !node.IsAlive(); });
    if (nodes_.size() < kFewest) {
      nodes_.push_back(scene_->CreateNode("root"));
    }
    auto node = Any();
    auto other = Any();
    const auto flag = kAllFlags.at(Draw(kAllFlags.size()));
    const auto yes = Draw(2U) != 0U;
    const auto amount = static_cast<float>(Draw(9U));

    switch (Draw(10U)) {
    case 0U:
      Keep(scene_->CreateChildNode(node, "child"));
      break;
    case 1U:
      node.GetTransform().SetLocalPosition({ amount, 1.0F, 0.0F });
      break;
    case 2U:
      node.GetTransform().SetLocalRotation(
        glm::angleAxis(amount, Vec3(0.0F, 0.0F, 1.0F)));
      break;
    case 3U:
    case 4U:
      node.GetFlags().SetLocalValue(flag, yes);
      break;
    case 5U:
      node.GetFlags().SetInherited(flag, true);
      break;
    case 6U:
      std::ignore = scene_->ReparentNode(node, other, yes);
      break;
    case 7U:
      std::ignore = scene_->MakeNodeRoot(node, yes);
      break;
    case 8U:
      if (nodes_.size() > kMost) {
        std::ignore = scene_->DestroyNodeHierarchy(node);
      }
      break;
    default:
      if (nodes_.size() <= kMost) {
        Keep(scene_->CreateChildNodeFrom(other, node, "clone"));
      }
      break;
    }
  }

  auto ExpectEachNodeFollowsTheRules() -> void
  {
    for (auto& node : nodes_) {
      if (node.IsAlive()) {
        ExpectFlagsFollowTheParent(node);
        ExpectPlaceFollowsTheParent(node);
      }
    }
  }

private:
  static constexpr std::size_t kFewest = 4U;
  static constexpr std::size_t kMost = 40U;

  auto Draw(const std::size_t count) -> std::size_t { return dice_() % count; }
  auto Any() -> SceneNode { return nodes_.at(Draw(nodes_.size())); }
  auto Keep(std::optional<SceneNode> node) -> void
  {
    ASSERT_HAS_VALUE(node);
    nodes_.push_back(*node);
  }

  static auto ExpectFlagsFollowTheParent(SceneNode& node) -> void
  {
    const auto flags = FlagsOf(node);
    const auto parent = node.GetParent();
    for (const auto flag : kAllFlags) {
      EXPECT_FALSE(flags.IsDirty(flag));
      if (!flags.IsInherited(flag)) {
        continue;
      }
      if (parent.has_value()) {
        EXPECT_EQ(flags.GetEffectiveValue(flag),
          FlagsOf(*parent).GetEffectiveValue(flag));
      } else if (SceneNodeImpl::kDefaultRootFlags.GetEffectiveValue(flag)) {
        EXPECT_TRUE(flags.GetEffectiveValue(flag));
      }
    }
  }

  static auto ExpectPlaceFollowsTheParent(SceneNode& node) -> void
  {
    const auto impl = node.GetImpl();
    ASSERT_HAS_VALUE(impl);
    EXPECT_FALSE(impl->get().IsTransformDirty());

    const auto place = node.GetTransform().GetWorldPosition();
    const auto local = node.GetTransform().GetLocalPosition();
    ASSERT_HAS_VALUE(place);
    ASSERT_HAS_VALUE(local);
    auto parent = node.GetParent();
    if (!parent.has_value()
      || FlagsOf(node).GetEffectiveValue(
        SceneNodeFlags::kIgnoreParentTransform)) {
      ExpectNear(*place, *local);
      return;
    }
    const auto matrix = parent->GetTransform().GetWorldMatrix();
    ASSERT_HAS_VALUE(matrix);
    ExpectNear(*place, Vec3(*matrix * glm::vec4(*local, 1.0F)));
  }

  static auto ExpectNear(const Vec3& actual, const Vec3& expected) -> void
  {
    constexpr float kTolerance = 1e-3F;
    EXPECT_LE(glm::distance(actual, expected),
      kTolerance * (1.0F + glm::length(expected)));
  }

  std::vector<SceneNode> nodes_;
  std::minstd_rand dice_ { GetParam() };
};

NOLINT_TEST_P(SceneRandomEditsTest, UpdateLeavesNothingBehind)
{
  constexpr int kUpdates = 250;
  constexpr int kEditsBetweenUpdates = 3;
  for (int update = 0; update < kUpdates; ++update) {
    SCOPED_TRACE(update);
    for (int edit = 0; edit <= update % kEditsBetweenUpdates; ++edit) {
      ASSERT_NO_FATAL_FAILURE(EditOnce());
    }
    scene_->Update();
    ASSERT_NO_FATAL_FAILURE(ExpectEachNodeFollowsTheRules());
    ASSERT_FALSE(HasFailure());
  }
}

INSTANTIATE_TEST_SUITE_P(
  Seeds, SceneRandomEditsTest, ::testing::Range(1U, 17U));

//! The flags wait for the next update when an edit makes a difference, and not
//! when it makes none. When all are replaced, the children inherit anew.
NOLINT_TEST_F(SceneUpdateTest, EachDifferenceOfTheFlagsIsNoted)
{
  auto house = scene_->CreateNode("house");
  auto lamp = Present(scene_->CreateChildNode(house, "lamp"));
  const auto waits = [](SceneNode& node) -> bool {
    return Present(node.GetImpl())
      .get()
      .GetComponent<oxygen::scene::detail::GraphData>()
      .WaitsForUpdate();
  };
  const auto is_noted = [&] -> bool {
    const auto result = waits(house);
    scene_->Update();
    return result;
  };
  scene_->Update();

  auto flags = house.GetFlags();
  EXPECT_TRUE(flags.SetLocalValue(SceneNodeFlags::kVisible, false));
  EXPECT_TRUE(is_noted());
  EXPECT_TRUE(flags.SetLocalValue(SceneNodeFlags::kVisible, false));
  EXPECT_FALSE(is_noted());
  EXPECT_TRUE(flags.SetInherited(SceneNodeFlags::kCastsShadows, true));
  EXPECT_TRUE(is_noted());
  EXPECT_TRUE(flags.SetInherited(SceneNodeFlags::kCastsShadows, true));
  EXPECT_FALSE(is_noted());

  EXPECT_TRUE(flags.Replace(FlagsOf(house)));
  EXPECT_FALSE(waits(house));
  EXPECT_TRUE(flags.Replace(SceneNodeImpl::kDefaultRootFlags));
  EXPECT_TRUE(waits(lamp));
  EXPECT_TRUE(is_noted());
}

} // namespace
