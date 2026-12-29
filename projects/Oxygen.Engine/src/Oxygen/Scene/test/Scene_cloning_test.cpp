//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "./SceneTest.h"
#include <glm/ext/vector_float3.hpp>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/ProceduralMeshes.h>
#include <Oxygen/Data/SceneIds.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scene/Camera/Orthographic.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Environment/LocalFogVolume.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/DirectionalLightResolver.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h>
// It completes the type that `Attach` takes.
#include <Oxygen/Scene/SceneInstanceComponent.h> // IWYU pragma: keep
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/SurfaceEffect.h>
#include <Oxygen/Scene/test/Helpers/Misuse.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::data::NodeId;
using oxygen::scene::AtmosphereLightSlot;
using oxygen::scene::DirectionalLight;
using oxygen::scene::NodeHandle;
using oxygen::scene::OrthographicCamera;
using oxygen::scene::PerspectiveCamera;
using oxygen::scene::PointLight;
using oxygen::scene::Scene;
using oxygen::scene::SceneNode;
using oxygen::scene::SceneNodeFlags;
using oxygen::scene::SpotLight;
using oxygen::scene::detail::TransformComponent;
using oxygen::scene::environment::LocalFogVolume;
using oxygen::scene::testing::ExpectMisuse;

namespace {

//------------------------------------------------------------------------------
// Base fixture for all scene cloning tests
//------------------------------------------------------------------------------
class SceneCloningTestBase : public oxygen::scene::testing::SceneTest {
protected:
  auto SetUp() -> void override
  {
    source_scene_ = std::make_shared<Scene>("SourceScene");
    target_scene_ = std::make_shared<Scene>("TargetScene");
  }

  auto TearDown() -> void override
  {
    source_scene_.reset();
    target_scene_.reset();
  }

  struct TransformValues {
    glm::vec3 position;
    glm::vec3 scale;
  };

  static auto SetTransformValues(SceneNode& node, const TransformValues& values)
    -> void
  {
    ASSERT_TRUE(node.GetTransform().SetLocalPosition(values.position));
    ASSERT_TRUE(node.GetTransform().SetLocalScale(values.scale));
  }

  static auto ExpectTransformValues(
    SceneNode& node, const TransformValues& expected) -> void
  {
    const auto impl_opt = node.GetImpl();
    ASSERT_HAS_VALUE(impl_opt);
    const auto& transform = impl_opt->get().GetComponent<TransformComponent>();
    EXPECT_EQ(transform.GetLocalPosition(), expected.position);
    EXPECT_EQ(transform.GetLocalScale(), expected.scale);
  }

  std::shared_ptr<Scene> source_scene_;
  std::shared_ptr<Scene> target_scene_;
};

//------------------------------------------------------------------------------
// Single Node Cloning Tests (root or child, no hierarchy)
//------------------------------------------------------------------------------
class SceneSingleNodeCloningTest : public SceneCloningTestBase { };

NOLINT_TEST_F(
  SceneSingleNodeCloningTest, CloneSingleNode_CreatesValidCloneWithNewName)
{
  // Arrange
  auto original = source_scene_->CreateNode("OriginalNode");
  ASSERT_TRUE(original.IsValid())
    << "Original node should be valid after creation.";

  // Act
  auto cloned = target_scene_->CreateNodeFrom(original, "ClonedNode");
  // Assert
  ASSERT_HAS_VALUE(cloned);
  TRACE_GCHECK_F(ExpectNodeWithName(*cloned, "ClonedNode"), "cloned-name");
  TRACE_GCHECK_F(ExpectNodeWithName(original, "OriginalNode"), "original-name");
}

NOLINT_TEST_F(SceneSingleNodeCloningTest,
  CloneSingleNodeWithinSameScene_ProducesIndependentNodes)
{
  // Arrange
  auto original = source_scene_->CreateNode("OriginalNode");
  ASSERT_TRUE(original.IsValid())
    << "Original node should be valid after creation.";

  // Act
  auto cloned = source_scene_->CreateNodeFrom(original, "ClonedNode");

  // Assert
  EXPECT_TRUE(original.IsValid())
    << "Original node should remain valid after cloning.";
  ASSERT_HAS_VALUE(cloned);
  EXPECT_TRUE(cloned->IsValid()) << "Cloned node should be valid.";
  EXPECT_NE(original.GetHandle(), cloned->GetHandle())
    << "Handles must differ for independent nodes.";
  TRACE_GCHECK_F(ExpectNodeWithName(original, "OriginalNode"), "original-name");
  TRACE_GCHECK_F(ExpectNodeWithName(*cloned, "ClonedNode"), "cloned-name");
}

NOLINT_TEST_F(SceneSingleNodeCloningTest,
  ClonesAreIndependent_ChangingOneDoesNotAffectOther)
{
  // Arrange
  auto original = source_scene_->CreateNode("OriginalNode");
  ASSERT_TRUE(original.IsValid());
  SetTransformValues(original,
    { .position = { 1.0F, 2.0F, 3.0F }, .scale = { 1.0F, 1.0F, 1.0F } });

  // Act
  auto cloned = target_scene_->CreateNodeFrom(original, "ClonedNode");
  ASSERT_HAS_VALUE(cloned);
  ASSERT_TRUE(cloned->IsValid());
  // Assert initial state
  TRACE_GCHECK_F(
    ExpectTransformValues(*cloned,
      { .position = { 1.0F, 2.0F, 3.0F }, .scale = { 1.0F, 1.0F, 1.0F } }),
    "initial-transform");

  // Change original, assert clone unchanged
  ASSERT_TRUE(original.SetName("ModifiedOriginal"));
  SetTransformValues(original,
    { .position = { 10.0F, 20.0F, 30.0F }, .scale = { 2.0F, 2.0F, 2.0F } });

  TRACE_GCHECK_F(ExpectNodeWithName(*cloned, "ClonedNode"), "clone-unchanged");
  TRACE_GCHECK_F(
    ExpectTransformValues(*cloned,
      { .position = { 1.0F, 2.0F, 3.0F }, .scale = { 1.0F, 1.0F, 1.0F } }),
    "clone-transform");

  // Change clone, assert original unchanged
  ASSERT_TRUE(cloned->SetName("ModifiedClone"));
  SetTransformValues(*cloned,
    { .position = { 100.0F, 200.0F, 300.0F }, .scale = { 3.0F, 3.0F, 3.0F } });

  TRACE_GCHECK_F(
    ExpectNodeWithName(original, "ModifiedOriginal"), "original-unchanged");
  TRACE_GCHECK_F(
    ExpectTransformValues(original,
      { .position = { 10.0F, 20.0F, 30.0F }, .scale = { 2.0F, 2.0F, 2.0F } }),
    "original-transform");
}

NOLINT_TEST_F(SceneSingleNodeCloningTest,
  CreateChildNodeFrom_ValidParentAndOriginal_CreatesChildClone)
{
  // Arrange
  auto parent = target_scene_->CreateNode("Parent");
  auto original = source_scene_->CreateNode("OriginalNode");
  ASSERT_TRUE(parent.IsValid());
  ASSERT_TRUE(original.IsValid());

  // Act
  auto child_clone_opt
    = target_scene_->CreateChildNodeFrom(parent, original, "ChildClone");
  // Assert
  ASSERT_HAS_VALUE(child_clone_opt);
  auto& child_clone = *child_clone_opt;

  TRACE_GCHECK_F(ExpectNodeWithName(child_clone, "ChildClone"), "child-name");
  EXPECT_FALSE(child_clone.IsRoot());
  EXPECT_TRUE(child_clone.HasParent());

  const auto parent_of_clone_opt = child_clone.GetParent();
  ASSERT_HAS_VALUE(parent_of_clone_opt);
  EXPECT_EQ(parent_of_clone_opt->GetHandle(), parent.GetHandle());

  const auto first_child_opt = parent.GetFirstChild();
  ASSERT_HAS_VALUE(first_child_opt);
  EXPECT_EQ(first_child_opt->GetHandle(), child_clone.GetHandle());
}

NOLINT_TEST_F(SceneSingleNodeCloningTest,
  CreateChildNodeFrom_CrossSceneCloning_PreservesComponentData)
{
  // Arrange
  auto parent = target_scene_->CreateNode("Parent");
  ASSERT_TRUE(parent.IsValid());

  auto original = source_scene_->CreateNode("OriginalNode");
  ASSERT_TRUE(original.IsValid());
  SetTransformValues(original,
    { .position = { 5.0F, 10.0F, 15.0F }, .scale = { 2.0F, 3.0F, 4.0F } });

  original.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, false);
  source_scene_->Update();

  // Act
  const auto child_clone_opt
    = target_scene_->CreateChildNodeFrom(parent, original, "ChildClone");
  // Assert
  ASSERT_HAS_VALUE(child_clone_opt);
  auto child_clone = *child_clone_opt;

  TRACE_GCHECK_F(
    ExpectTransformValues(child_clone,
      { .position = { 5.0F, 10.0F, 15.0F }, .scale = { 2.0F, 3.0F, 4.0F } }),
    "transform-preserved");

  const auto clone_impl_opt = child_clone.GetImpl();
  ASSERT_HAS_VALUE(clone_impl_opt);
  const auto& clone_flags = clone_impl_opt->get().GetFlags();
  EXPECT_EQ(clone_flags.GetEffectiveValue(SceneNodeFlags::kVisible), false);
}

NOLINT_TEST_F(SceneSingleNodeCloningTest,
  CreateChildNodeFrom_SameSceneCloning_ProducesIndependentChild)
{
  // Arrange
  auto parent = source_scene_->CreateNode("Parent");
  auto original = source_scene_->CreateNode("OriginalNode");
  ASSERT_TRUE(parent.IsValid());
  ASSERT_TRUE(original.IsValid());
  EXPECT_TRUE(original.IsRoot());

  // Act
  auto child_clone_opt
    = source_scene_->CreateChildNodeFrom(parent, original, "ChildClone");

  // Assert
  ASSERT_HAS_VALUE(child_clone_opt);
  auto& child_clone = *child_clone_opt;

  EXPECT_TRUE(original.IsValid());
  EXPECT_TRUE(child_clone.IsValid());
  EXPECT_NE(original.GetHandle(), child_clone.GetHandle());

  EXPECT_TRUE(original.IsRoot());
  EXPECT_FALSE(child_clone.IsRoot());

  const auto parent_of_clone_opt = child_clone.GetParent();
  ASSERT_HAS_VALUE(parent_of_clone_opt);
  EXPECT_EQ(parent_of_clone_opt->GetHandle(), parent.GetHandle());
}

NOLINT_TEST_F(SceneSingleNodeCloningTest,
  CreateChildNodeFrom_ClonedChildAndOriginalAreIndependent)
{
  // Arrange
  auto parent = target_scene_->CreateNode("Parent");
  auto original = source_scene_->CreateNode("OriginalNode");
  ASSERT_TRUE(parent.IsValid());
  ASSERT_TRUE(original.IsValid());
  SetTransformValues(original,
    { .position = { 1.0F, 2.0F, 3.0F }, .scale = { 1.0F, 1.0F, 1.0F } });

  // Act
  const auto child_clone_opt
    = target_scene_->CreateChildNodeFrom(parent, original, "ChildClone");
  // Assert
  ASSERT_HAS_VALUE(child_clone_opt);
  auto child_clone = *child_clone_opt;

  TRACE_GCHECK_F(
    ExpectTransformValues(child_clone,
      { .position = { 1.0F, 2.0F, 3.0F }, .scale = { 1.0F, 1.0F, 1.0F } }),
    "initial-clone");

  SetTransformValues(original,
    { .position = { 10.0F, 20.0F, 30.0F }, .scale = { 2.0F, 2.0F, 2.0F } });
  TRACE_GCHECK_F(
    ExpectTransformValues(child_clone,
      { .position = { 1.0F, 2.0F, 3.0F }, .scale = { 1.0F, 1.0F, 1.0F } }),
    "clone-unchanged");

  SetTransformValues(child_clone,
    { .position = { 100.0F, 200.0F, 300.0F }, .scale = { 3.0F, 3.0F, 3.0F } });
  TRACE_GCHECK_F(
    ExpectTransformValues(original,
      { .position = { 10.0F, 20.0F, 30.0F }, .scale = { 2.0F, 2.0F, 2.0F } }),
    "original-unchanged");
}

//------------------------------------------------------------------------------
// Hierarchy Cloning Tests (parent + children)
//------------------------------------------------------------------------------
class SceneHierarchyCloningTest : public SceneCloningTestBase { };

NOLINT_TEST_F(SceneHierarchyCloningTest,
  CloneHierarchy_NodesAreOrphaned_NoParentChildRelationship)
{
  // Arrange
  auto parent = source_scene_->CreateNode("Parent");
  auto child1_opt = source_scene_->CreateChildNode(parent, "Child1");
  auto child2_opt = source_scene_->CreateChildNode(parent, "Child2");

  ASSERT_HAS_VALUE(child1_opt);
  ASSERT_HAS_VALUE(child2_opt);
  auto& child1 = *child1_opt;
  auto& child2 = *child2_opt;

  EXPECT_TRUE(parent.GetFirstChild().has_value());
  EXPECT_TRUE(child1.GetParent().has_value());
  EXPECT_TRUE(child2.GetParent().has_value());

  // Act
  auto cloned_parent = target_scene_->CreateNodeFrom(parent, "ClonedParent");
  auto cloned_child1 = target_scene_->CreateNodeFrom(child1, "ClonedChild1");
  auto cloned_child2 = target_scene_->CreateNodeFrom(child2, "ClonedChild2");

  // Assert
  ASSERT_HAS_VALUE(cloned_parent);
  ASSERT_TRUE(cloned_parent->IsValid());
  ASSERT_HAS_VALUE(cloned_child1);
  ASSERT_TRUE(cloned_child1->IsValid());
  ASSERT_HAS_VALUE(cloned_child2);
  ASSERT_TRUE(cloned_child2->IsValid());

  EXPECT_FALSE(cloned_parent->GetFirstChild().has_value());
  EXPECT_FALSE(cloned_child1->GetParent().has_value());
  EXPECT_FALSE(cloned_child2->GetParent().has_value());

  EXPECT_TRUE(cloned_parent->IsRoot());
  EXPECT_TRUE(cloned_child1->IsRoot());
  EXPECT_TRUE(cloned_child2->IsRoot());
}

NOLINT_TEST_F(SceneHierarchyCloningTest,
  CreateChildNodeFrom_MultipleChildren_MaintainsParentChildHierarchy)
{
  // Arrange
  auto parent = target_scene_->CreateNode("Parent");
  auto original1 = source_scene_->CreateNode("Original1");
  auto original2 = source_scene_->CreateNode("Original2");
  ASSERT_TRUE(parent.IsValid());
  ASSERT_TRUE(original1.IsValid());
  ASSERT_TRUE(original2.IsValid());

  // Act
  auto child1_opt
    = target_scene_->CreateChildNodeFrom(parent, original1, "Child1");
  auto child2_opt
    = target_scene_->CreateChildNodeFrom(parent, original2, "Child2");

  // Assert
  ASSERT_HAS_VALUE(child1_opt);
  ASSERT_HAS_VALUE(child2_opt);
  auto& child1 = *child1_opt;
  auto& child2 = *child2_opt;

  const auto parent1_opt = child1.GetParent();
  const auto parent2_opt = child2.GetParent();
  ASSERT_HAS_VALUE(parent1_opt);
  ASSERT_HAS_VALUE(parent2_opt);
  EXPECT_EQ(parent1_opt->GetHandle(), parent.GetHandle());
  EXPECT_EQ(parent2_opt->GetHandle(), parent.GetHandle());

  auto children = target_scene_->GetChildren(parent);
  EXPECT_EQ(children.size(), 2);
  EXPECT_TRUE(
    std::ranges::find(children, child1.GetHandle()) != children.end());
  EXPECT_TRUE(
    std::ranges::find(children, child2.GetHandle()) != children.end());
}

//------------------------------------------------------------------------------
// Script node binding tests
//------------------------------------------------------------------------------
class SceneCloningScriptBindingTest : public SceneCloningTestBase {
protected:
  static auto Bind(SceneNode& node, const SceneNode& bound,
    const std::string_view name = "target") -> void
  {
    auto scripting = node.GetScripting();
    if (!node.HasScripting()) {
      ASSERT_TRUE(node.AttachScripting());
      ASSERT_TRUE(
        scripting.AddSlot(std::make_shared<const oxygen::data::ScriptAsset>(
          oxygen::data::AssetKey {},
          oxygen::data::pak::scripting::ScriptAssetDesc {})));
    }
    ASSERT_TRUE(
      scripting.BindNodeParameter(scripting.Slots().front(), name, bound));
  }

  static auto Bound(SceneNode& node) -> std::optional<NodeHandle>
  {
    return node.GetScripting().Slots().front().TryGetBoundNode("target");
  }
};

NOLINT_TEST_F(SceneCloningScriptBindingTest,
  CreateHierarchyFrom_InternalBinding_PointsToTheClone)
{
  // Arrange
  auto turret = source_scene_->CreateNode("Turret");
  const auto barrel = source_scene_->CreateChildNode(turret, "Barrel");
  ASSERT_HAS_VALUE(barrel);
  Bind(turret, *barrel);

  // Act
  auto cloned = source_scene_->CreateHierarchyFrom(turret, "Turret2");

  // Assert
  auto cloned_barrel = cloned.GetFirstChild();
  ASSERT_HAS_VALUE(cloned_barrel);
  EXPECT_EQ(Bound(cloned), cloned_barrel->GetHandle());
  EXPECT_NE(Bound(cloned), barrel->GetHandle());
}

NOLINT_TEST_F(SceneCloningScriptBindingTest,
  CreateHierarchyFrom_ExternalBindingInSameScene_IsKept)
{
  // Arrange
  auto other = source_scene_->CreateNode("Other");
  auto turret = source_scene_->CreateNode("Turret");
  Bind(turret, other);

  // Act
  auto cloned = source_scene_->CreateHierarchyFrom(turret, "Turret2");

  // Assert
  EXPECT_EQ(Bound(cloned), other.GetHandle());
}

NOLINT_TEST_F(SceneCloningScriptBindingTest,
  CreateHierarchyFrom_AcrossScenes_LeavesNoForeignHandle)
{
  // Arrange
  auto other = source_scene_->CreateNode("Other");
  auto turret = source_scene_->CreateNode("Turret");
  const auto barrel = source_scene_->CreateChildNode(turret, "Barrel");
  ASSERT_HAS_VALUE(barrel);
  Bind(turret, *barrel);
  Bind(turret, other, "outside");

  // Act
  auto cloned = target_scene_->CreateHierarchyFrom(turret, "Turret2");

  // Assert
  auto cloned_barrel = cloned.GetFirstChild();
  ASSERT_HAS_VALUE(cloned_barrel);
  EXPECT_EQ(Bound(cloned), cloned_barrel->GetHandle());
  const auto& slot = cloned.GetScripting().Slots().front();
  EXPECT_FALSE(slot.TryGetBoundNode("outside").has_value());
}

NOLINT_TEST_F(SceneCloningScriptBindingTest,
  CreateNodeFrom_AcrossScenes_DropsBindingToTheOriginal)
{
  // Arrange
  auto other = source_scene_->CreateNode("Other");
  auto turret = source_scene_->CreateNode("Turret");
  Bind(turret, other);

  // Act
  auto cloned = target_scene_->CreateNodeFrom(turret, "Turret2");

  // Assert
  ASSERT_HAS_VALUE(cloned);
  EXPECT_FALSE(Bound(*cloned).has_value());
}

//------------------------------------------------------------------------------
// Cameras, lights and local fog volumes
//------------------------------------------------------------------------------
class SceneCloningComponentTest : public SceneCloningTestBase { };

//! What is hidden later does not hide its clone, and the other way round.
NOLINT_TEST_F(SceneCloningComponentTest, CloneHasFlagsOfItsOwn)
{
  auto crate = source_scene_->CreateNode("crate");
  auto clone = source_scene_->CreateNodeFrom(crate, "crate clone");
  ASSERT_HAS_VALUE(clone);

  ASSERT_TRUE(crate.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, false));
  source_scene_->Update();

  const auto flags = crate.GetFlags().Get();
  const auto clone_flags = clone->GetFlags().Get();
  ASSERT_HAS_VALUE(flags);
  ASSERT_HAS_VALUE(clone_flags);
  EXPECT_FALSE(flags->GetEffectiveValue(SceneNodeFlags::kVisible));
  EXPECT_TRUE(clone_flags->GetEffectiveValue(SceneNodeFlags::kVisible));
}

//! Each kind of light is cloned with its values, and is independent.
NOLINT_TEST_F(SceneCloningComponentTest, LightsAreCloned)
{
  auto point_node = source_scene_->CreateNode("point");
  auto spot_node = source_scene_->CreateNode("spot");
  ASSERT_TRUE(point_node.GetLight<PointLight>().Attach({
    .range = 7.0F,
  }));
  ASSERT_TRUE(spot_node.GetLight<SpotLight>().Attach({
    .range = 8.0F,
  }));

  auto point_clone = target_scene_->CreateNodeFrom(point_node, "point clone");
  auto spot_clone = target_scene_->CreateNodeFrom(spot_node, "spot clone");
  ASSERT_HAS_VALUE(point_clone);
  ASSERT_HAS_VALUE(spot_clone);
  const auto cloned_point = point_clone->GetLightAs<PointLight>();
  const auto cloned_spot = spot_clone->GetLightAs<SpotLight>();
  ASSERT_HAS_VALUE(cloned_point);
  ASSERT_HAS_VALUE(cloned_spot);
  EXPECT_EQ(cloned_point->get().GetRange(), 7.0F);
  EXPECT_EQ(cloned_spot->get().GetRange(), 8.0F);

  ASSERT_TRUE(source_scene_->DestroyNode(point_node));
  const auto remaining = point_clone->GetLightAs<PointLight>();
  ASSERT_HAS_VALUE(remaining);
  EXPECT_EQ(remaining->get().GetRange(), 7.0F);
}

//! Both kinds of camera are cloned with their values.
NOLINT_TEST_F(SceneCloningComponentTest, CamerasAreCloned)
{
  auto perspective_node = source_scene_->CreateNode("perspective");
  auto orthographic_node = source_scene_->CreateNode("orthographic");
  ASSERT_TRUE(perspective_node.GetCamera<PerspectiveCamera>().Attach(
    { .far_plane = 321.0F }));
  ASSERT_TRUE(orthographic_node.GetCamera<OrthographicCamera>().Attach(
    { .near_plane = 0.5F, .far_plane = 77.0F }));

  auto first = target_scene_->CreateNodeFrom(perspective_node, "first");
  auto second = target_scene_->CreateNodeFrom(orthographic_node, "second");
  ASSERT_HAS_VALUE(first);
  ASSERT_HAS_VALUE(second);
  const auto cloned_perspective = first->GetCameraAs<PerspectiveCamera>();
  const auto cloned_orthographic = second->GetCameraAs<OrthographicCamera>();
  ASSERT_HAS_VALUE(cloned_perspective);
  ASSERT_HAS_VALUE(cloned_orthographic);
  EXPECT_EQ(cloned_perspective->get().GetFarPlane(), 321.0F);
  EXPECT_EQ(cloned_orthographic->get().GetExtents().at(5), 77.0F);
}

//! A hierarchy that contains a lamp and a fog volume is cloned whole.
//! An imported ship is an instance of its model. A copy is one too, and finds
//! its own parts.
NOLINT_TEST_F(SceneCloningComponentTest, CopyOfAnInstanceHasPartsOfItsOwn)
{
  // Arrange
  const auto mast_id = NodeId::Generate();
  auto ship = source_scene_->CreateNode("Ship");
  auto mast = source_scene_->CreateChildNode(ship, "Mast");
  ASSERT_HAS_VALUE(mast);
  auto crate = source_scene_->CreateNode("Crate");
  ASSERT_TRUE(ship.GetInstance().Attach({
    .source = nullptr,
    .requester = nullptr,
    .requester_nodes = nullptr,
    .changes = {},
    .nodes = { { mast_id, mast->GetHandle() } },
    .host_nodes = { *mast, crate },
    .host_lod_policies = {},
  }));
  auto quay = source_scene_->CreateNode("Quay");

  // Act
  const auto on_top = source_scene_->CreateHierarchyFrom(ship, "Ship2");
  const auto below
    = source_scene_->CreateChildHierarchyFrom(quay, ship, "Ship3");

  // Assert
  ASSERT_HAS_VALUE(below);
  const auto path = std::array { mast_id };
  for (auto copy : { on_top, *below }) {
    SCOPED_TRACE(copy.GetName());
    ASSERT_TRUE(copy.GetInstance().IsInstanceRoot());
    const auto found = copy.GetInstance().Find(path);
    ASSERT_HAS_VALUE(found);
    const auto mast_of_copy = copy.GetFirstChild();
    ASSERT_HAS_VALUE(mast_of_copy);
    EXPECT_EQ(found->GetHandle(), mast_of_copy->GetHandle());
  }
  const auto original = ship.GetInstance().Find(path);
  ASSERT_HAS_VALUE(original);
  EXPECT_EQ(original->GetHandle(), mast->GetHandle());
}

NOLINT_TEST_F(SceneCloningComponentTest, HierarchyWithLampAndFogIsCloned)
{
  auto post = source_scene_->CreateNode("post");
  auto lamp = source_scene_->CreateChildNode(post, "lamp");
  ASSERT_HAS_VALUE(lamp);
  ASSERT_TRUE(lamp->GetLight<PointLight>().Attach());
  ASSERT_TRUE(post.GetLocalFog().Attach({ .sort_priority = 5 }));

  auto clone = target_scene_->CreateHierarchyFrom(post, "post clone");
  const auto clone_impl = clone.GetImpl();
  ASSERT_HAS_VALUE(clone_impl);
  ASSERT_TRUE(clone_impl->get().HasComponent<LocalFogVolume>());
  EXPECT_EQ(
    clone_impl->get().GetComponent<LocalFogVolume>().GetSortPriority(), 5);
  auto cloned_lamp = clone.GetFirstChild();
  ASSERT_HAS_VALUE(cloned_lamp);
  EXPECT_TRUE(cloned_lamp->HasLight());
}

//! A frozen bot with a silhouette is copied as it is.
NOLINT_TEST_F(SceneCloningComponentTest, EffectsAndHighlightsAreCloned)
{
  auto lods = std::vector<std::shared_ptr<oxygen::data::Mesh>> {
    oxygen::data::GenerateMesh("Cube/bot", {}),
  };
  auto desc = oxygen::data::pak::geometry::GeometryAssetDesc {};
  desc.lod_count = 1U;
  const auto geometry = std::make_shared<const oxygen::data::GeometryAsset>(
    oxygen::data::AssetKey {}, desc, std::move(lods));
  const auto surface = geometry->Surfaces().surfaces.front().surface_id;
  constexpr auto kFrozen
    = oxygen::scene::SurfaceEffect { .tint = { 0.3F, 0.5F, 1.0F } };
  auto bot = source_scene_->CreateNode("bot");
  bot.GetRenderable().SetGeometry(geometry);
  ASSERT_TRUE(bot.GetRenderable().SetEffect(surface, kFrozen));
  ASSERT_TRUE(
    bot.GetHighlight().SetSilhouette(oxygen::Vec3 { 1.0F, 0.0F, 0.0F }));

  const auto clone = target_scene_->CreateHierarchyFrom(bot, "bot clone");
  EXPECT_EQ(clone.GetRenderable().GetEffect(surface), kFrozen);
  EXPECT_EQ(
    clone.GetHighlight().GetSettings(), bot.GetHighlight().GetSettings());
}

//! One light owns an atmosphere slot: a clone keeps it only where it is free.
NOLINT_TEST_F(SceneCloningComponentTest, ClonedSunKeepsOnlyAFreeAtmosphereSlot)
{
  auto node = source_scene_->CreateNode("sun");
  ASSERT_TRUE(node.GetLight<DirectionalLight>().Attach({
    .atmosphere_light_slot = AtmosphereLightSlot::kPrimary,
  }));

  auto same_scene = source_scene_->CreateNodeFrom(node, "second sun");
  auto other_scene = target_scene_->CreateNodeFrom(node, "sun");
  ASSERT_HAS_VALUE(same_scene);
  ASSERT_HAS_VALUE(other_scene);
  const auto original = node.GetLightAs<DirectionalLight>();
  const auto second = same_scene->GetLightAs<DirectionalLight>();
  const auto other = other_scene->GetLightAs<DirectionalLight>();
  ASSERT_HAS_VALUE(original);
  ASSERT_HAS_VALUE(second);
  ASSERT_HAS_VALUE(other);
  EXPECT_EQ(
    original->get().GetAtmosphereLightSlot(), AtmosphereLightSlot::kPrimary);
  EXPECT_EQ(second->get().GetAtmosphereLightSlot(), AtmosphereLightSlot::kNone);
  EXPECT_EQ(
    other->get().GetAtmosphereLightSlot(), AtmosphereLightSlot::kPrimary);
}

//------------------------------------------------------------------------------
// Error/Death Tests
//------------------------------------------------------------------------------
class SceneCloningErrorTest : public SceneCloningTestBase { };

NOLINT_TEST_F(
  SceneCloningErrorTest, CreateChildNodeFrom_InvalidParent_TriggersDeath)
{
  // Arrange
  auto original = source_scene_->CreateNode("OriginalNode");
  ASSERT_TRUE(original.IsValid());

  auto invalid_parent = target_scene_->CreateNode("ParentNode");
  target_scene_->DestroyNode(invalid_parent);
  EXPECT_FALSE(invalid_parent.IsValid());

  // Act: Attempt to clone from a destroyed node
  auto clone = target_scene_->CreateChildNodeFrom(
    invalid_parent, original, "ClonedChild");

  // Assert: Expect failure
  EXPECT_FALSE(clone.has_value());
}

NOLINT_TEST_F(
  SceneCloningErrorTest, CreateChildNodeFrom_ParentFromDifferentScene_IsMisuse)
{
  // Arrange
  auto parent_in_source = source_scene_->CreateNode("Parent");
  auto original = target_scene_->CreateNode("OriginalNode");
  ASSERT_TRUE(parent_in_source.IsValid());
  ASSERT_TRUE(original.IsValid());

  // Act & Assert
  ExpectMisuse(
    [&] -> bool {
      return target_scene_
        ->CreateChildNodeFrom(parent_in_source, original, "ChildClone")
        .has_value();
    },
    ".*does not belong to scene.*");
}

NOLINT_TEST_F(SceneCloningErrorTest, CreateChildNodeFrom_InvalidOriginal_Fails)
{
  // Arrange
  auto parent = target_scene_->CreateNode("Parent");
  ASSERT_TRUE(parent.IsValid());

  auto invalid_original = source_scene_->CreateNode("OriginalNode");
  source_scene_->DestroyNode(invalid_original);
  EXPECT_FALSE(invalid_original.IsValid());

  // Act: Attempt to clone from a destroyed node
  auto clone = target_scene_->CreateChildNodeFrom(
    parent, invalid_original, "ClonedChild");

  // Assert: Expect failure
  EXPECT_FALSE(clone.has_value());
}

} // namespace
