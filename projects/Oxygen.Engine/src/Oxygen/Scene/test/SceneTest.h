//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <glm/vec3.hpp>

#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneFlags.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scene::testing {

//! What has to be there. Ends the test when it is not.
template <typename T> [[nodiscard]] auto Present(std::optional<T> value) -> T
{
  if (!value.has_value()) {
    throw std::logic_error("the test expects a value here");
  }
  return *std::move(value);
}

//! Sets a value, sets it again, and then one that is not valid. After that,
//! what \p settings gives still has the first one.
template <typename Settings, typename Set, typename Value>
auto ExpectSets(const Settings& settings, const Set& set, const Value& value,
  const std::optional<Value>& invalid = std::nullopt) -> void
{
  const auto before = settings();
  EXPECT_TRUE(set(value));
  const auto after = settings();
  EXPECT_NE(after, before);
  EXPECT_TRUE(set(value));
  if (invalid) {
    EXPECT_FALSE(set(*invalid));
  }
  EXPECT_EQ(settings(), after);
}

//! Lets a test see and edit what a scene keeps to itself.
class OpenScene final : public Scene {
public:
  using Scene::GetNodeComponents;
  using Scene::NodeToEdit;
  using Scene::Scene;
};

//! A copy of the flags of a node that has to be there.
[[nodiscard]] inline auto FlagsOf(const SceneNode& node) -> SceneNode::Flags
{
  return Present(node.GetFlags().Get());
}

class SceneTest : public ::testing::Test {
public:
  std::shared_ptr<Scene> scene_;

protected:
  //=== Fixture management ===------------------------------------------------//

  void SetUp() override { scene_ = std::make_shared<Scene>("TestScene"); }
  void TearDown() override { scene_.reset(); }

  //=== Node Creation Helpers ===---------------------------------------------//

  [[nodiscard]] auto CreateNode(const std::string& name) const -> SceneNode
  {
    return scene_->CreateNode(name);
  }

  [[nodiscard]] auto CreateNode(
    const std::string& name, const SceneNode::Flags& flags) const -> SceneNode
  {
    return scene_->CreateNode(name, flags);
  }

  [[nodiscard]] auto CreateChildNode(SceneNode& parent,
    const std::string& name) const -> std::optional<SceneNode>
  {
    return scene_->CreateChildNode(parent, name);
  }

  [[nodiscard]] auto CreateChildNode(SceneNode& parent, const std::string& name,
    const SceneNode::Flags& flags) const -> std::optional<SceneNode>
  {
    return scene_->CreateChildNode(parent, name, flags);
  }

  [[nodiscard]] auto CreateNodeWithInvalidScene() const -> SceneNode
  {
    return {};
  }

  [[nodiscard]] auto CreateNodeWithInvalidHandle() const -> SceneNode
  {
    return SceneNode(scene_);
  }

  // Helper to create a to-be lazily invalidated node for testing. Creates a
  // node, stores its handle, then destroys it, and returns a new node with the
  // stored handle.
  [[nodiscard]] auto CreateLazyInvalidationNode(
    const std::string& name = "InvalidNode") const -> SceneNode
  {
    auto node = scene_->CreateNode(name);
    const auto handle = node.GetHandle();
    scene_->DestroyNode(node);
    return { scene_, handle };
  }

  //=== Node Creation with Flags ===------------------------------------------//

  //! Creates a node with specific visibility setting.
  [[nodiscard]] auto CreateVisibleNode(
    const std::string& name, bool visible = true) const -> SceneNode
  {
    const auto flags = SceneNode::Flags {}
                         .SetFlag(SceneNodeFlags::kVisible,
                           SceneFlag {}.SetEffectiveValueBit(visible))
                         .SetFlag(SceneNodeFlags::kStatic,
                           SceneFlag {}.SetEffectiveValueBit(false));
    return scene_->CreateNode(name, flags);
  }

  //! Creates an invisible node.
  [[nodiscard]] auto CreateInvisibleNode(const std::string& name) const
    -> SceneNode
  {
    return CreateVisibleNode(name, false);
  }

  //! Creates a static node.
  [[nodiscard]] auto CreateStaticNode(const std::string& name) const
    -> SceneNode
  {
    const auto flags = SceneNode::Flags {}
                         .SetFlag(SceneNodeFlags::kVisible,
                           SceneFlag {}.SetEffectiveValueBit(true))
                         .SetFlag(SceneNodeFlags::kStatic,
                           SceneFlag {}.SetEffectiveValueBit(true));
    return scene_->CreateNode(name, flags);
  }

  //! Creates a child node with specific visibility.
  [[nodiscard]] auto CreateVisibleChildNode(
    SceneNode& parent, const std::string& name, bool visible = true) const
    -> std::optional<SceneNode>
  {
    const auto flags = SceneNode::Flags {}
                         .SetFlag(SceneNodeFlags::kVisible,
                           SceneFlag {}.SetEffectiveValueBit(visible))
                         .SetFlag(SceneNodeFlags::kStatic,
                           SceneFlag {}.SetEffectiveValueBit(false));
    return scene_->CreateChildNode(parent, name, flags);
  }

  //! Creates an invisible child node.
  [[nodiscard]] auto CreateInvisibleChildNode(SceneNode& parent,
    const std::string& name) const -> std::optional<SceneNode>
  {
    return CreateVisibleChildNode(parent, name, false);
  }

  //=== Scene Graph Helpers ===-----------------------------------------------//

  auto DestroyNode(SceneNode& node) const -> bool
  {
    return scene_->DestroyNode(node);
  }

  auto DestroyNodeHierarchy(SceneNode& node) const -> bool
  {
    return scene_->DestroyNodeHierarchy(node);
  }

  //=== Assertion Helpers ===-------------------------------------------------//

  // NB: In order to ensure that a failure in a helper is properly propagated to
  // the test cases that called it, it is important to wrap any call to a helper
  // that includes EXPECT_* or ASSERT_* macros in a GCHECK_F or
  // TRACE_GCHECK_F macro.
  //
  // See Oxygen/Testing/GTest.h for details.

  //! Validates that a node is valid and has the expected name.
  static void ExpectNodeWithName(const SceneNode& node, const std::string& name)
  {
    EXPECT_TRUE(node.IsValid());
    EXPECT_EQ(node.GetName(), name);
  }

  //! Validates that a node has been lazy-invalidated (appears valid but object
  //! access fails).
  static void ExpectNodeLazyInvalidated(SceneNode& node)
  {
    // Node may appear valid, but after GetImpl() it should be invalidated
    if (node.IsValid()) {
      const auto obj_opt = node.GetImpl();
      EXPECT_FALSE(obj_opt.has_value());
      EXPECT_FALSE(node.IsValid());
    }
  }

  //! Validates that a node is not contained in the test scene.
  void ExpectNodeNotInScene(const SceneNode& node) const
  {
    EXPECT_FALSE(scene_->Contains(node));
  }

  //! Validates that the scene is empty.
  void ExpectSceneEmpty() const
  {
    EXPECT_TRUE(scene_->IsEmpty()) << "Scene should be empty";
    EXPECT_EQ(scene_->GetNodeCount(), 0) << "Scene node count should be zero";
  }

  //! Validates that the scene contains exactly the expected number of nodes.
  void ExpectSceneNodeCount(std::size_t expected_count) const
  {
    EXPECT_EQ(scene_->GetNodeCount(), expected_count);
    EXPECT_EQ(scene_->IsEmpty(), expected_count == 0);
  }

  //! Validates that a node is valid, has expected name, and is a root node.
  static void ExpectNodeValidAsRoot(SceneNode& node, const std::string& name)
  {
    ExpectNodeWithName(node, name);
    EXPECT_TRUE(node.IsRoot());
    EXPECT_FALSE(node.HasParent());
  }

  //! Validates that a node is valid, has expected parent, and is not a root.
  static void ExpectNodeValidWithParent(
    SceneNode& node, const SceneNode& expected_parent)
  {
    ASSERT_TRUE(node.IsValid());
    ASSERT_TRUE(expected_parent.IsValid());
    EXPECT_FALSE(node.IsRoot());
    EXPECT_TRUE(node.HasParent());

    EXPECT_EQ(
      Present(node.GetParent()).GetHandle(), expected_parent.GetHandle());
  }

  //! Validates that a node has no parent (is a root node).
  static void ExpectNodeIsRoot(SceneNode& node)
  {
    const auto parent_opt = node.GetParent();
    EXPECT_FALSE(parent_opt.has_value());
    EXPECT_TRUE(node.IsRoot());
  }

  //! Validates transform values for a node.
  static void ExpectTransformValues(SceneNode& node,
    const glm::vec3& expected_position, const glm::vec3& expected_scale)
  {
    const auto& transform
      = Present(node.GetImpl())
          .get()
          .GetComponent<scene::detail::TransformComponent>();
    EXPECT_EQ(transform.GetLocalPosition(), expected_position);
    EXPECT_EQ(transform.GetLocalScale(), expected_scale);
  }

  //=== Transform Helpers ===-------------------------------------------------//

  //! Sets up transform with specific values.
  void SetupNodeTransform(SceneNode& node,
    const detail::TransformComponent::Vec3& position,
    const detail::TransformComponent::Quat& rotation,
    const detail::TransformComponent::Vec3& scale) const
  {
    ASSERT_TRUE(
      node.GetTransform().SetLocalTransform(position, rotation, scale));
  }

  //! Gets transform component from node.
  auto GetTransformComponent(SceneNode& node) const
    -> const scene::detail::TransformComponent&
  {
    return Present(node.GetImpl())
      .get()
      .GetComponent<scene::detail::TransformComponent>();
  }

  //! Updates scene transforms to ensure cached world values are valid.
  void UpdateSceneTransforms() const { scene_->Update(); }

  //! Creates a node with a specific position.
  [[nodiscard]] auto CreateNodeWithPosition(
    const std::string& name, const glm::vec3& position) const -> SceneNode
  {
    auto node = CreateNode(name);
    SetNodePosition(node, position);
    return node;
  }

  //! Sets the local position of a node.
  static void SetNodePosition(SceneNode& node, const glm::vec3& position)
  {
    ASSERT_TRUE(node.GetTransform().SetLocalPosition(position));
  }

  //! Sets the local scale of a node.
  static void SetNodeScale(SceneNode& node, const glm::vec3& scale)
  {
    ASSERT_TRUE(node.GetTransform().SetLocalScale(scale));
  }

  //=== Common Scene Setups ==================================================//

  // Pattern: Parent -> Child
  struct SimpleParentChild {
    SceneNode parent;
    SceneNode child;
  };

  [[nodiscard]] auto CreateSimpleParentChild() const -> SimpleParentChild
  {
    auto parent = CreateNode("Parent");
    auto child = Present(CreateChildNode(parent, "Child"));
    return { .parent = parent, .child = child };
  }

  // Pattern: Parent -> Child1, Child2
  struct ParentWithTwoChildren {
    SceneNode parent;
    SceneNode child1;
    SceneNode child2;
  };

  [[nodiscard]] auto CreateParentWithTwoChildren() const
    -> ParentWithTwoChildren
  {
    auto parent = CreateNode("Parent");
    auto child1 = Present(CreateChildNode(parent, "Child1"));
    auto child2 = Present(CreateChildNode(parent, "Child2"));
    return { .parent = parent, .child1 = child1, .child2 = child2 };
  }

  // Pattern: Root -> Child -> Grandchild (3 generations)
  struct ThreeGenerationHierarchy {
    SceneNode root;
    SceneNode child;
    SceneNode grandchild;
  };

  [[nodiscard]] auto CreateThreeGenerationHierarchy() const
    -> ThreeGenerationHierarchy
  {
    auto root = CreateNode("Root");
    auto child = Present(CreateChildNode(root, "Child"));
    auto grandchild = Present(CreateChildNode(child, "Grandchild"));
    return { .root = root, .child = child, .grandchild = grandchild };
  }

  // Pattern: Root -> ParentA, ParentB (dual parent structure)
  struct DualParentStructure {
    SceneNode root;
    SceneNode parentA;
    SceneNode parentB;
  };

  [[nodiscard]] auto CreateDualParentStructure() const -> DualParentStructure
  {
    auto root = CreateNode("Root");
    auto parent_a = Present(CreateChildNode(root, "ParentA"));
    auto parent_b = Present(CreateChildNode(root, "ParentB"));
    return { .root = root, .parentA = parent_a, .parentB = parent_b };
  }

  // Pattern: Root -> ParentA -> Child, Root -> ParentB (with child under
  // ParentA)
  struct DualParentWithChild {
    SceneNode root;
    SceneNode parentA;
    SceneNode parentB;
    SceneNode child;
  };

  [[nodiscard]] auto CreateDualParentWithChild() const -> DualParentWithChild
  {
    auto dual = CreateDualParentStructure();
    auto child = Present(CreateChildNode(dual.parentA, "Child"));
    return {
      .root = dual.root,
      .parentA = dual.parentA,
      .parentB = dual.parentB,
      .child = child,
    };
  }

  // Pattern: NodeA -> NodeB -> NodeC -> NodeD -> NodeE (linear chain)
  struct LinearChain {
    std::vector<SceneNode> nodes;
  };

  [[nodiscard]] auto CreateLinearChain(const int depth = 5) const -> LinearChain
  {
    std::vector<SceneNode> nodes;
    auto current = CreateNode("NodeA");
    nodes.push_back(current);

    const std::vector<std::string> names = {
      "NodeB",
      "NodeC",
      "NodeD",
      "NodeE",
      "NodeF",
      "NodeG",
      "NodeH",
      "NodeI",
      "NodeJ",
    };
    for (int i = 1; i < depth && i < static_cast<int>(names.size()) + 1; ++i) {
      current = Present(
        CreateChildNode(current, names.at(static_cast<std::size_t>(i) - 1U)));
      nodes.push_back(current);
    }

    return { .nodes = std::move(nodes) };
  }
};

} // namespace oxygen::scene::testing
