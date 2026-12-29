//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <concepts>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentMacros.h>
#include <Oxygen/Composition/ComponentStore.h>
#include <Oxygen/Composition/ObjectMetadata.h>
#include <Oxygen/Core/Types/Ray.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Camera/Orthographic.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Detail/GraphData.h>
#include <Oxygen/Scene/Detail/NodeData.h>
#include <Oxygen/Scene/Detail/RenderableComponent.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Environment/LocalFogVolume.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneInstanceComponent.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Traversal.h>
#include <Oxygen/Scene/test/SceneTest.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::Component;
using oxygen::ComponentError;
using oxygen::ComponentStore;
using oxygen::ObjectMetadata;
using oxygen::Ray;
using oxygen::ViewPort;
using oxygen::scene::ConstVisitedNode;
using oxygen::scene::DirectionalLight;
using oxygen::scene::NodeHandle;
using oxygen::scene::OrthographicCamera;
using oxygen::scene::PerspectiveCamera;
using oxygen::scene::PointLight;
using oxygen::scene::Scene;
using oxygen::scene::SceneInstanceComponent;
using oxygen::scene::SceneNode;
using oxygen::scene::SceneNodeFlags;
using oxygen::scene::SceneNodeImpl;
using oxygen::scene::ScriptingComponent;
using oxygen::scene::SpotLight;
using oxygen::scene::detail::GraphData;
using oxygen::scene::detail::NodeData;
using oxygen::scene::detail::RenderableComponent;
using oxygen::scene::detail::TransformComponent;
using oxygen::scene::environment::LocalFogVolume;
using oxygen::scene::testing::OpenScene;

namespace {

using Lights = std::unordered_map<NodeHandle, const PointLight*>;

auto MakeScene(const std::string& name) -> std::shared_ptr<Scene>
{
  return std::make_shared<Scene>(name);
}

//! What the scene answers when it is asked who has a light.
auto ListedLights(const Scene& scene) -> Lights
{
  Lights lights;
  scene.ForEachNodeWith<PointLight>(
    [&](const NodeHandle& node, const SceneNodeImpl& /*impl*/,
      const PointLight& light) -> void {
      EXPECT_TRUE(lights.emplace(node, &light).second);
    });
  return lights;
}

//! The same, by asking each of these nodes.
auto LightsOf(Scene& scene, const std::vector<SceneNode>& nodes) -> Lights
{
  Lights lights;
  for (const auto& node : nodes) {
    const auto impl = scene.TryGetNodeImpl(node.GetHandle());
    if (impl != nullptr && impl->HasComponent<PointLight>()) {
      lights.emplace(node.GetHandle(), &impl->GetComponent<PointLight>());
    }
  }
  return lights;
}

NOLINT_TEST(SceneComponentsTest, SceneFindsItsLightsAndNoOthers)
{
  const auto harbour = MakeScene("harbour");
  const auto town = MakeScene("town");
  auto crane = harbour->CreateNode("crane");
  auto quay = harbour->CreateNode("quay");
  auto crate = harbour->CreateNode("crate");
  auto house = town->CreateNode("house");
  EXPECT_TRUE(ListedLights(*harbour).empty());

  ASSERT_TRUE(crane.GetLight<PointLight>().Attach());
  ASSERT_TRUE(quay.GetLight<PointLight>().Attach());
  ASSERT_TRUE(house.GetLight<PointLight>().Attach());

  EXPECT_EQ(ListedLights(*harbour).size(), 2U);
  EXPECT_EQ(ListedLights(*harbour), LightsOf(*harbour, { crane, quay, crate }));
  EXPECT_EQ(ListedLights(*town), LightsOf(*town, { house }));
}

NOLINT_TEST(SceneComponentsTest, LightsAreRightAfterEachChange)
{
  const auto harbour = MakeScene("harbour");
  const auto town = MakeScene("town");
  auto crane = harbour->CreateNode("crane");
  auto lamp = harbour->CreateChildNode(crane, "lamp");
  ASSERT_HAS_VALUE(lamp);
  ASSERT_TRUE(lamp->GetLight<PointLight>().Attach());

  auto copy = harbour->CreateHierarchyFrom(crane, "copy");
  auto lamp_of_copy = copy.GetFirstChild();
  ASSERT_HAS_VALUE(lamp_of_copy);
  const std::vector nodes { crane, *lamp, copy, *lamp_of_copy };
  EXPECT_EQ(ListedLights(*harbour).size(), 2U);
  EXPECT_EQ(ListedLights(*harbour), LightsOf(*harbour, nodes));

  auto in_town = town->CreateNodeFrom(*lamp, "in town");
  ASSERT_HAS_VALUE(in_town);
  EXPECT_EQ(ListedLights(*town), LightsOf(*town, { *in_town }));
  EXPECT_EQ(ListedLights(*harbour).size(), 2U);

  ASSERT_TRUE(lamp->DetachLight());
  EXPECT_EQ(ListedLights(*harbour), LightsOf(*harbour, nodes));
  ASSERT_TRUE(harbour->DestroyNodeHierarchy(copy));
  EXPECT_TRUE(ListedLights(*harbour).empty());
}

//! Whoever draws them asks each whether it is shown, as its parent may hide it.
NOLINT_TEST(SceneComponentsTest, EachNodeWithALightIsVisitedOnce)
{
  const auto harbour = MakeScene("harbour");
  auto crane = harbour->CreateNode("crane");
  auto lamp = harbour->CreateChildNode(crane, "lamp");
  ASSERT_HAS_VALUE(lamp);
  auto quay = harbour->CreateNode("quay");
  ASSERT_TRUE(lamp->GetLight<PointLight>().Attach());
  ASSERT_TRUE(quay.GetLight<PointLight>().Attach());
  const auto shown = [&] -> std::unordered_map<NodeHandle, bool> {
    harbour->Update();
    std::unordered_map<NodeHandle, bool> visited;
    harbour->ForEachNodeWith<PointLight>(
      [&](const NodeHandle& handle, const SceneNodeImpl& node,
        const PointLight& light) -> void {
        EXPECT_EQ(&light, &node.GetComponent<PointLight>());
        EXPECT_TRUE(visited.emplace(handle, node.IsVisible()).second);
      });
    return visited;
  };
  const auto lamp_and_quay = [&](const bool lamp_is_shown) -> auto {
    return testing::UnorderedElementsAre(
      testing::Pair(lamp->GetHandle(), lamp_is_shown),
      testing::Pair(quay.GetHandle(), true));
  };

  EXPECT_THAT(shown(), lamp_and_quay(true));

  crane.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, false);
  EXPECT_THAT(shown(), lamp_and_quay(false));
}

//! There is only one of him.
class Operator final : public Component {
  OXYGEN_COMPONENT(Operator)
};

NOLINT_TEST(SceneComponentsTest, HierarchyThatCannotBeClonedLeavesNothing)
{
  const auto harbour = std::make_shared<OpenScene>("harbour");
  auto crane = harbour->CreateNode("crane");
  auto lamp = harbour->CreateChildNode(crane, "lamp");
  ASSERT_HAS_VALUE(lamp);
  ASSERT_TRUE(lamp->GetLight<PointLight>().Attach());
  auto cabin = harbour->CreateChildNode(*lamp, "cabin");
  ASSERT_HAS_VALUE(cabin);
  harbour->NodeToEdit(cabin->GetHandle()).AddComponent<Operator>();

  auto quay = harbour->CreateNode("quay");
  EXPECT_FALSE(
    harbour->CreateChildHierarchyFrom(quay, crane, "copy").has_value());
  EXPECT_FALSE(harbour->CreateNodeFrom(*cabin, "copy").has_value());

  EXPECT_EQ(harbour->GetNodeCount(), 4U);
  EXPECT_EQ(ListedLights(*harbour).size(), 1U);
  EXPECT_FALSE(quay.HasChildren());
}

NOLINT_TEST(SceneComponentsTest, SceneThatEndsLeavesTheOthersAsTheyWere)
{
  const auto town = std::make_shared<OpenScene>("town");
  auto house = town->CreateNode("house");
  ASSERT_TRUE(house.GetLight<PointLight>().Attach());
  const auto before = ListedLights(*town);
  const auto places = [](OpenScene& scene) -> std::size_t {
    return scene.GetNodeComponents()
      .TableOf<TransformComponent>()
      .Components()
      .Size();
  };

  auto harbour = std::make_shared<OpenScene>("harbour");
  auto crane = harbour->CreateNode("crane");
  ASSERT_TRUE(crane.GetLight<PointLight>().Attach());
  EXPECT_EQ(places(*harbour), 1U);
  EXPECT_EQ(places(*town), 1U);
  harbour.reset();

  EXPECT_EQ(places(*town), 1U);
  EXPECT_EQ(ListedLights(*town), before);
  EXPECT_TRUE(town->Contains(house));
}

//! A camera works with the place of its own node, whatever happens to others.
NOLINT_TEST(SceneComponentsTest, CameraKeepsItsOwnPlace)
{
  constexpr glm::vec3 kPosition { 3.0F, 4.0F, 5.0F };
  constexpr glm::vec2 kPoint { 20.0F, 70.0F };
  constexpr ViewPort kPicture { .width = 100.0F, .height = 100.0F };
  const auto see = [&](const Scene& scene, const SceneNode& node) -> Ray {
    return scene.GetNodeImplRef(node.GetHandle())
      .GetComponent<PerspectiveCamera>()
      .ScreenPointToRay(kPoint, kPicture);
  };
  const auto make_camera = [](Scene& scene) -> SceneNode {
    auto node = scene.CreateNode("camera");
    EXPECT_TRUE(node.GetCamera<PerspectiveCamera>().Attach());
    return node;
  };

  const auto alone = MakeScene("alone");
  auto camera_alone = make_camera(*alone);
  ASSERT_TRUE(camera_alone.GetTransform().SetLocalPosition(kPosition));
  alone->Update();

  const auto harbour = MakeScene("harbour");
  std::vector<SceneNode> crates;
  crates.reserve(1'000);
  for (int i = 0; i < 1'000; ++i) {
    crates.push_back(harbour->CreateNode("crate"));
  }
  auto camera = make_camera(*harbour);
  for (int i = 0; i < 500; ++i) {
    ASSERT_TRUE(harbour->DestroyNode(crates.at(i)));
  }
  for (int i = 0; i < 1'000; ++i) {
    auto crate = harbour->CreateNode("another");
    crate.GetTransform().SetLocalPosition({ 99.0F, 99.0F, 99.0F });
  }
  ASSERT_TRUE(camera.GetTransform().SetLocalPosition(kPosition));
  harbour->Update();

  EXPECT_EQ(see(*harbour, camera), see(*alone, camera_alone));
}

//! Two scenes number their nodes alike, and still never take one for another.
NOLINT_TEST(SceneComponentsTest, HandleOfAnotherSceneFindsNothing)
{
  const auto harbour = MakeScene("harbour");
  const auto town = MakeScene("town");
  const auto crane = harbour->CreateNode("crane");
  const auto house = town->CreateNode("house");
  ASSERT_EQ(crane.GetHandle().Index(), house.GetHandle().Index());

  EXPECT_NE(harbour->TryGetNodeImpl(crane.GetHandle()), nullptr);
  EXPECT_EQ(town->TryGetNodeImpl(crane.GetHandle()), nullptr);
  EXPECT_FALSE(town->GetNode(crane.GetHandle()).has_value());
}

NOLINT_TEST(SceneComponentsTest, NodeKeepsWhatItAlwaysHas)
{
  SceneNodeImpl node("node");

  EXPECT_THROW(node.RemoveComponent<GraphData>(), ComponentError);
  EXPECT_THROW(node.RemoveComponent<ObjectMetadata>(), ComponentError);
  EXPECT_THROW(node.ReplaceComponent<GraphData>(), ComponentError);
}

// The scene has to know when a place, a shape, flags, a light or a script
// changes. So nobody can put another one there, take it away, or assign to it
// or to the whole node.
template <typename T>
concept CanBeReplaced
  = requires(SceneNodeImpl& node) { node.ReplaceComponent<T>(); };
template <typename T>
concept CanBeRemoved
  = requires(SceneNodeImpl& node) { node.RemoveComponent<T>(); };
template <typename T>
concept CanBeAssigned
  = std::is_copy_assignable_v<T> || std::is_move_assignable_v<T>;
template <typename T>
concept OnlyChangedByTheScene
  = !CanBeReplaced<T> && !CanBeRemoved<T> && !CanBeAssigned<T>;
static_assert(OnlyChangedByTheScene<TransformComponent>);
static_assert(OnlyChangedByTheScene<RenderableComponent>);
static_assert(OnlyChangedByTheScene<NodeData>);
static_assert(OnlyChangedByTheScene<DirectionalLight>);
static_assert(OnlyChangedByTheScene<PointLight>);
static_assert(OnlyChangedByTheScene<SpotLight>);
static_assert(OnlyChangedByTheScene<ScriptingComponent>);
static_assert(OnlyChangedByTheScene<PerspectiveCamera>);
static_assert(OnlyChangedByTheScene<OrthographicCamera>);
static_assert(OnlyChangedByTheScene<LocalFogVolume>);
static_assert(OnlyChangedByTheScene<SceneInstanceComponent>);
static_assert(!CanBeAssigned<SceneNodeImpl>);

// What a scene and a node give out is only to read.
template <typename T>
concept GivesOutToWrite
  = requires(T& thing, const NodeHandle& handle, const SceneNode& node) {
      { thing.GetNodeImplRef(handle) } -> std::same_as<SceneNodeImpl&>;
    } || requires(T& thing, const NodeHandle& handle) {
      { *thing.TryGetNodeImpl(handle) } -> std::same_as<SceneNodeImpl&>;
    } || requires(T& thing, const SceneNode& node) {
      { thing.GetNodeImpl(node)->get() } -> std::same_as<SceneNodeImpl&>;
    } || requires(T& thing) {
      { thing.GetImpl()->get() } -> std::same_as<SceneNodeImpl&>;
    } || requires(T& thing) {
      { thing.GetNodeComponents() } -> std::same_as<ComponentStore&>;
    };
static_assert(!GivesOutToWrite<Scene>);
static_assert(!GivesOutToWrite<SceneNode>);
static_assert(
  std::is_const_v<decltype(ConstVisitedNode::node_impl)::element_type>);

NOLINT_TEST(SceneComponentsTest, NodeHasOneCameraAtMost)
{
  const auto harbour = MakeScene("harbour");
  auto node = harbour->CreateNode("node");
  ASSERT_TRUE(node.GetCamera<PerspectiveCamera>().Attach());

  EXPECT_FALSE(node.GetCamera<OrthographicCamera>().Attach());
  EXPECT_FALSE(node.GetCameraAs<OrthographicCamera>().has_value());

  EXPECT_TRUE(node.GetCamera<OrthographicCamera>().Replace({}));
  EXPECT_FALSE(node.GetCameraAs<PerspectiveCamera>().has_value());
  EXPECT_TRUE(node.GetCameraAs<OrthographicCamera>().has_value());
}

//! The power goes out: a walk finds the lamps, and each is turned off through
//! its node, so that the scene knows of every one.
NOLINT_TEST(SceneComponentsTest, AllLampsOfASceneAreTurnedOff)
{
  constexpr auto kLamps = 5U;
  const auto harbour = MakeScene("harbour");
  for (auto i = 0U; i < kLamps; ++i) {
    auto lamp = harbour->CreateNode("lamp");
    ASSERT_TRUE(lamp.GetLight<PointLight>().Attach());
    [[maybe_unused]] const auto crate = harbour->CreateNode("crate");
  }
  harbour->Update();
  const auto before = harbour->GetLightRevision<PointLight>();

  harbour->ForEachNodeWith<PointLight>(
    [&](const NodeHandle& handle, const SceneNodeImpl& /*node*/,
      const PointLight& /*lamp*/) -> void {
      const auto node = harbour->GetNode(handle);
      ASSERT_HAS_VALUE(node);
      EXPECT_TRUE(node->GetLight<PointLight>().SetAffectsWorld(false));
    });

  for (const auto& [handle, lamp] : ListedLights(*harbour)) {
    EXPECT_FALSE(lamp->Common().affects_world);
  }
  harbour->Update();
  EXPECT_EQ(
    harbour->GetLightRevision<PointLight>().get(), before.get() + kLamps);
}

} // namespace
