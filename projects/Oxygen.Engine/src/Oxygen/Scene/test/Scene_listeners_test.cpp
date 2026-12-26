//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <functional>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include <glm/ext/quaternion_float.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/test/SceneTest.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scene::testing {

namespace {

  constexpr auto kUpright = glm::quat { 1.0F, 0.0F, 0.0F, 0.0F };

  //! Writes down what it hears, and may do something then.
  class Listener final : public ISceneObserver {
  public:
    explicit Listener(const Scene& scene)
      : scene_(&scene)
    {
    }

    auto OnTransformChanged(const NodeHandle& node) noexcept -> void override
    {
      Hear("moved", node);
    }
    auto OnTeleported(const NodeHandle& node) noexcept -> void override
    {
      Hear("teleported", node);
    }
    auto OnParentChanged(const NodeHandle& node) noexcept -> void override
    {
      Hear("parent", node);
    }
    auto OnLightChanged(const NodeHandle& node) noexcept -> void override
    {
      Hear("light", node);
    }
    auto OnNodeDestroyed(const NodeHandle& node) noexcept -> void override
    {
      Hear("destroyed", node);
    }

    //! What it heard since the last time.
    auto Heard() -> std::vector<std::string>
    {
      return std::exchange(heard_, {});
    }

    //! What it does the next time that it hears something.
    // NOLINTNEXTLINE(*-non-private-member-variables-in-classes)
    std::function<void()> then;

  private:
    auto Hear(const std::string& what, const NodeHandle& node) -> void
    {
      const auto known = scene_->GetNode(node);
      heard_.push_back(what + " " + (known ? known->GetName() : "?"));
      if (const auto act = std::exchange(then, nullptr)) {
        act();
      }
    }

    observer_ptr<const Scene> scene_;
    std::vector<std::string> heard_;
  };

  class SceneListenersTest : public SceneTest {
  protected:
    auto Listen(Listener& listener) -> bool
    {
      return scene_->RegisterObserver(
        observer_ptr<ISceneObserver> { &listener });
    }
    auto StopListening(Listener& listener) -> bool
    {
      return scene_->UnregisterObserver(
        observer_ptr<ISceneObserver> { &listener });
    }
    static auto Move(const SceneNode& node, const float x) -> void
    {
      EXPECT_TRUE(node.GetTransform().SetLocalPosition({ x, 0.0F, 0.0F }));
    }
    static auto Teleport(const SceneNode& node, const float x) -> void
    {
      EXPECT_TRUE(node.GetTransform().Teleport({ x, 0.0F, 0.0F }, kUpright));
    }
  };

  using ::testing::ElementsAre;
  using ::testing::IsEmpty;

} // namespace

NOLINT_TEST_F(SceneListenersTest, HearsOnceOfEachKindAndOfTheEnd)
{
  auto listener = Listener { *scene_ };
  auto crane = scene_->CreateNode("crane");
  auto lamp = scene_->CreateNode("lamp");
  ASSERT_TRUE(lamp.GetLight<PointLight>().Attach());
  ASSERT_TRUE(Listen(listener));

  for (const auto x : { 1.0F, 2.0F, 3.0F }) {
    ASSERT_TRUE(lamp.GetLight<PointLight>().SetRange(x));
    Move(lamp, x);
    ASSERT_TRUE(scene_->ReparentNode(lamp, crane));
    ASSERT_TRUE(scene_->MakeNodeRoot(lamp));
  }
  scene_->SyncObservers();
  EXPECT_THAT(
    listener.Heard(), ElementsAre("parent lamp", "moved lamp", "light lamp"));

  Move(lamp, 4.0F);
  Move(lamp, 5.0F);
  ASSERT_TRUE(scene_->DestroyNode(lamp));
  scene_->SyncObservers();
  // What is gone comes first, and is not found any more.
  EXPECT_THAT(
    listener.Heard(), ElementsAre("destroyed ?", "moved ?", "light ?"));
  scene_->SyncObservers();
  EXPECT_THAT(listener.Heard(), IsEmpty());
}

//! A teleport is no movement, whatever was moved before or after it.
NOLINT_TEST_F(SceneListenersTest, HearsOfATeleportAndNotOfAMove)
{
  auto listener = Listener { *scene_ };
  const auto lift = scene_->CreateNode("lift");
  const auto crate = scene_->CreateNode("crate");
  ASSERT_TRUE(Listen(listener));

  Move(lift, 1.0F);
  Move(crate, 1.0F);
  Teleport(lift, 5.0F);
  Move(lift, 6.0F);
  scene_->SyncObservers();
  EXPECT_THAT(listener.Heard(), ElementsAre("teleported lift", "moved crate"));

  Move(lift, 7.0F);
  scene_->SyncObservers();
  EXPECT_THAT(listener.Heard(), ElementsAre("moved lift"));

  // A place with a number that is not finite is none.
  constexpr auto kNoNumber = std::numeric_limits<float>::quiet_NaN();
  auto transform = lift.GetTransform();
  EXPECT_FALSE(transform.Teleport({ kNoNumber, 0.0F, 0.0F }, kUpright));
  EXPECT_FALSE(transform.SetLocalPosition({ 0.0F, kNoNumber, 0.0F }));
  EXPECT_FALSE(transform.SetLocalRotation({ kNoNumber, 0.0F, 0.0F, 0.0F }));
  EXPECT_FALSE(transform.Scale({ 1.0F, 1.0F, kNoNumber }));
  EXPECT_EQ(transform.GetLocalPosition(), Vec3(7.0F, 0.0F, 0.0F));
  scene_->SyncObservers();
  EXPECT_THAT(listener.Heard(), IsEmpty());
}

//! What is changed after the update, and what only the update finds.
NOLINT_TEST_F(SceneListenersTest, HearsOfALateChangeTheNextTime)
{
  auto listener = Listener { *scene_ };
  auto post = scene_->CreateNode("post");
  auto lamp = Present(scene_->CreateChildNode(post, "lamp"));
  ASSERT_TRUE(lamp.GetLight<PointLight>().Attach());
  scene_->Update();
  ASSERT_TRUE(Listen(listener));

  ASSERT_TRUE(post.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, false));
  scene_->SyncObservers();
  EXPECT_THAT(listener.Heard(), IsEmpty());
  scene_->Update();
  scene_->SyncObservers();
  EXPECT_THAT(listener.Heard(), ElementsAre("light lamp"));

  Move(post, 1.0F);
  EXPECT_EQ(lamp.GetTransform().GetWorldPosition(), Vec3(0.0F));
  scene_->SyncObservers();
  EXPECT_THAT(listener.Heard(), ElementsAre("moved post"));
  scene_->Update();
  EXPECT_EQ(lamp.GetTransform().GetWorldPosition(), Vec3(1.0F, 0.0F, 0.0F));
}

//! What a listener does is told the next time, also when it cannot wait.
NOLINT_TEST_F(SceneListenersTest, HearsOfItsOwnChangeTheNextTime)
{
  auto listener = Listener { *scene_ };
  const auto crane = scene_->CreateNode("crane");
  const auto crate = scene_->CreateNode("crate");
  ASSERT_TRUE(Listen(listener));
  listener.then = [&] -> void {
    Move(crate, 2.0F);
    scene_->SyncObservers();
  };

  Move(crane, 1.0F);
  scene_->SyncObservers();
  EXPECT_THAT(listener.Heard(), ElementsAre("moved crane"));
  scene_->SyncObservers();
  EXPECT_THAT(listener.Heard(), ElementsAre("moved crate"));
}

NOLINT_TEST_F(SceneListenersTest, WhoComesLateHearsWhatComesFromThenOn)
{
  auto early = Listener { *scene_ };
  auto late = Listener { *scene_ };
  const auto crane = scene_->CreateNode("crane");
  const auto crate = scene_->CreateNode("crate");
  ASSERT_TRUE(Listen(early));
  Move(crane, 1.0F);
  ASSERT_TRUE(Listen(late));
  EXPECT_FALSE(Listen(late));
  Move(crate, 1.0F);

  scene_->SyncObservers();
  EXPECT_THAT(early.Heard(), ElementsAre("moved crane", "moved crate"));
  EXPECT_THAT(late.Heard(), ElementsAre("moved crate"));
}

//! Listeners come and go while they are called.
NOLINT_TEST_F(SceneListenersTest, WhoIsCalledMayStartAndStopToListen)
{
  auto first = Listener { *scene_ };
  auto second = Listener { *scene_ };
  auto third = Listener { *scene_ };
  const auto crane = scene_->CreateNode("crane");
  const auto crate = scene_->CreateNode("crate");
  ASSERT_TRUE(Listen(first));
  ASSERT_TRUE(Listen(second));
  first.then = [&] -> void {
    EXPECT_TRUE(StopListening(first));
    EXPECT_FALSE(StopListening(first));
    EXPECT_TRUE(StopListening(second));
    EXPECT_TRUE(Listen(third));
  };

  Move(crane, 1.0F);
  Move(crate, 1.0F);
  scene_->SyncObservers();
  EXPECT_THAT(first.Heard(), ElementsAre("moved crane"));
  EXPECT_THAT(second.Heard(), IsEmpty());
  EXPECT_THAT(third.Heard(), IsEmpty());

  Move(crane, 2.0F);
  scene_->SyncObservers();
  EXPECT_THAT(first.Heard(), IsEmpty());
  EXPECT_THAT(third.Heard(), ElementsAre("moved crane"));
}

//! A scene is loaded in the background, and then shown.
NOLINT_TEST_F(SceneListenersTest, LoadedSceneTellsWhatHappenedMeanwhile)
{
  auto physics = Listener { *scene_ };
  auto late = Listener { *scene_ };
  const auto crane = scene_->CreateNode("crane");
  scene_->CollectMutationsStart();
  Move(crane, 1.0F);
  Teleport(crane, 2.0F);
  scene_->CollectMutationsEnd();

  ASSERT_TRUE(Listen(physics));
  scene_->SyncObservers();
  EXPECT_THAT(physics.Heard(), ElementsAre("teleported crane"));

  // The events of the loading were handed out.
  ASSERT_TRUE(Listen(late));
  scene_->SyncObservers();
  EXPECT_THAT(late.Heard(), IsEmpty());
}

} // namespace oxygen::scene::testing
