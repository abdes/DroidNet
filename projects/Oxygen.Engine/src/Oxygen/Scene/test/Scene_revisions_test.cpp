//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <random>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/trigonometric.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/ProceduralMeshes.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Detail/RenderableComponent.h>
#include <Oxygen/Scene/Environment/EnvironmentInterfaces.h>
#include <Oxygen/Scene/Environment/Fog.h>
#include <Oxygen/Scene/Environment/SkyLight.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Scene/Types/SurfaceEffect.h>
#include <Oxygen/Scene/test/SceneTest.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scene::testing {

namespace {

  using detail::RenderableComponent;
  using environment::Fog;
  using environment::SkyLight;

  auto MakeGeometry(const std::string& name)
    -> std::shared_ptr<const data::GeometryAsset>
  {
    auto desc = data::pak::geometry::GeometryAssetDesc {};
    desc.lod_count = 1;
    auto lods = std::vector<std::shared_ptr<data::Mesh>> {
      data::GenerateMesh("Cube/" + name, {}),
    };
    return std::make_shared<data::GeometryAsset>(
      data::AssetKey {}, desc, std::move(lods));
  }

  auto ShapeOf(const SceneNode& node) -> const RenderableComponent&
  {
    return Present(node.GetImpl()).get().GetComponent<RenderableComponent>();
  }

  auto LampOf(const SceneNode& node) -> const PointLight&
  {
    return Present(node.GetImpl()).get().GetComponent<PointLight>();
  }

  //! The numbers of what is on a node: a shape, and a lamp.
  struct NodeRevisions {
    LookRevision look;
    PlaceRevision place;
    LightRevision lamp;

    static auto Of(const SceneNode& node) -> NodeRevisions
    {
      return {
        .look = ShapeOf(node).GetLookRevision(),
        .place = ShapeOf(node).GetPlaceRevision(),
        .lamp = LampOf(node).GetRevision(),
      };
    }

    auto operator==(const NodeRevisions&) const -> bool = default;
  };

  //! The numbers for all of a kind.
  struct SceneRevisions {
    LookRevision looks;
    PlaceRevision places;
    StartRevision starts;
    LightRevision lamps;
    LightRevision suns;
    EnvironmentRevision fog;
    EnvironmentRevision sky_light;

    static auto Of(const Scene& scene) -> SceneRevisions
    {
      return {
        .looks = scene.GetLookRevision(),
        .places = scene.GetPlaceRevision(),
        .starts = scene.GetStartRevision(),
        .lamps = scene.GetLightRevision<PointLight>(),
        .suns = scene.GetLightRevision<DirectionalLight>(),
        .fog = scene.GetEnvironmentRevision<Fog>(),
        .sky_light = scene.GetEnvironmentRevision<SkyLight>(),
      };
    }

    auto operator==(const SceneRevisions&) const -> bool = default;
  };

  //! Remembers how many events of each kind there were.
  class Listener final : public ISceneObserver {
  public:
    struct Events {
      int moved { 0 };
      int teleported { 0 };
      int lights { 0 };
      int parents { 0 };
      int destroyed { 0 };

      auto operator==(const Events&) const -> bool = default;
    };

    auto OnTransformChanged(const NodeHandle& /*node*/) noexcept
      -> void override
    {
      ++events.moved;
    }
    auto OnTeleported(const NodeHandle& /*node*/) noexcept -> void override
    {
      ++events.teleported;
    }
    auto OnLightChanged(const NodeHandle& /*node*/) noexcept -> void override
    {
      ++events.lights;
    }
    auto OnParentChanged(const NodeHandle& /*node*/) noexcept -> void override
    {
      ++events.parents;
    }
    auto OnNodeDestroyed(const NodeHandle& /*node*/) noexcept -> void override
    {
      ++events.destroyed;
    }

    Events events;
  };

  auto PrintTo(const Listener::Events& events, std::ostream* const out) -> void
  {
    *out << "moved " << events.moved << ", teleported " << events.teleported
         << ", lights " << events.lights << ", parents " << events.parents
         << ", destroyed " << events.destroyed;
  }

  class SceneRevisionsTest : public SceneTest {
  protected:
    //! Puts a shape and a lamp on a node.
    auto Furnish(SceneNode& node) const -> void
    {
      node.GetRenderable().SetGeometry(geometry_);
      ASSERT_TRUE(node.GetLight<PointLight>().Attach());
    }
    [[nodiscard]] auto AddFurnished(const std::string& name) const -> SceneNode
    {
      auto node = scene_->CreateNode(name);
      Furnish(node);
      return node;
    }
    [[nodiscard]] auto AddFurnishedBelow(
      SceneNode& parent, const std::string& name) const -> SceneNode
    {
      auto node = Present(scene_->CreateChildNode(parent, name));
      Furnish(node);
      return node;
    }

    // NOLINTNEXTLINE(*-non-private-member-variables-in-classes)
    std::shared_ptr<const data::GeometryAsset> geometry_
      = MakeGeometry("Crate");
  };

  auto QuarterTurn() -> glm::quat
  {
    return glm::angleAxis(glm::radians(90.0F), glm::vec3 { 0.0F, 0.0F, 1.0F });
  }

} // namespace

NOLINT_TEST_F(SceneRevisionsTest, WhatTheUpdateHasNotSeenHasNone)
{
  const auto crate = AddFurnished("crate");
  EXPECT_EQ(NodeRevisions::Of(crate), NodeRevisions {});
  EXPECT_EQ(SceneRevisions::Of(*scene_), SceneRevisions {});

  scene_->Update();
  const auto seen = NodeRevisions::Of(crate);
  EXPECT_NE(seen.look, LookRevision {});
  EXPECT_NE(seen.place, PlaceRevision {});
  EXPECT_NE(seen.lamp, LightRevision {});
}

//! The crane turns, or is hidden, with a crate on it and a lamp on the crate.
NOLINT_TEST_F(SceneRevisionsTest, WhatIsBelowIsDifferentToo)
{
  auto crane = AddFurnished("crane");
  auto crate = AddFurnishedBelow(crane, "crate");
  const auto lamp = AddFurnishedBelow(crate, "lamp");
  const auto quay = AddFurnished("quay");
  scene_->Update();
  const auto on_quay = NodeRevisions::Of(quay);

  auto before = std::array {
    NodeRevisions::Of(crane),
    NodeRevisions::Of(crate),
    NodeRevisions::Of(lamp),
  };
  const auto nodes = std::array { crane, crate, lamp };
  ASSERT_TRUE(crane.GetTransform().SetLocalRotation(QuarterTurn()));
  scene_->Update();
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    const auto now = NodeRevisions::Of(nodes.at(i));
    EXPECT_EQ(now.look, before.at(i).look);
    EXPECT_NE(now.place, before.at(i).place);
    EXPECT_NE(now.lamp, before.at(i).lamp);
    before.at(i) = now;
  }

  ASSERT_TRUE(crane.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, false));
  scene_->Update();
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    const auto now = NodeRevisions::Of(nodes.at(i));
    EXPECT_NE(now.look, before.at(i).look);
    EXPECT_EQ(now.place, before.at(i).place);
    EXPECT_NE(now.lamp, before.at(i).lamp);
  }
  EXPECT_EQ(NodeRevisions::Of(quay), on_quay);
}

//! For physics the same place is an order. For who draws, nothing is different.
NOLINT_TEST_F(SceneRevisionsTest, SamePlaceAgainIsAnEventAndNoRevision)
{
  auto crate = AddFurnished("crate");
  ASSERT_TRUE(crate.GetTransform().SetLocalPosition({ 1.0F, 2.0F, 3.0F }));
  scene_->Update();
  const auto before = SceneRevisions::Of(*scene_);
  auto listener = Listener {};
  ASSERT_TRUE(
    scene_->RegisterObserver(observer_ptr<ISceneObserver> { &listener }));

  ASSERT_TRUE(crate.GetTransform().SetLocalPosition({ 1.0F, 2.0F, 3.0F }));
  scene_->Update();
  scene_->SyncObservers();
  EXPECT_EQ(listener.events, (Listener::Events { .moved = 1 }));
  EXPECT_EQ(SceneRevisions::Of(*scene_), before);
  ASSERT_TRUE(
    scene_->UnregisterObserver(observer_ptr<ISceneObserver> { &listener }));
}

//! A crate is hung on a crane with 1,000 parts, and taken off again.
NOLINT_TEST_F(SceneRevisionsTest, ParentIsNotDifferentWhenAChildComesOrGoes)
{
  constexpr std::size_t kParts = 1'000;
  auto crane = AddFurnished("crane");
  auto parts = std::vector<SceneNode> {};
  for (std::size_t i = 0; i < kParts; ++i) {
    parts.push_back(AddFurnishedBelow(crane, "part"));
  }
  auto crate = AddFurnished("crate");
  scene_->Update();
  const auto numbers = [&] -> std::vector<NodeRevisions> {
    auto all = std::vector { NodeRevisions::Of(crane) };
    for (const auto& part : parts) {
      all.push_back(NodeRevisions::Of(part));
    }
    return all;
  };
  const auto before = numbers();

  ASSERT_TRUE(scene_->ReparentNode(crate, crane));
  scene_->Update();
  EXPECT_EQ(numbers(), before);

  ASSERT_TRUE(scene_->MakeNodeRoot(crate));
  scene_->Update();
  EXPECT_EQ(numbers(), before);

  ASSERT_TRUE(scene_->ReparentNode(crate, crane));
  ASSERT_TRUE(scene_->DestroyNode(crate));
  scene_->Update();
  EXPECT_EQ(numbers(), before);
}

//! A bot glows a little less in each frame. Whoever draws its shadow does not
//! have to know.
NOLINT_TEST_F(SceneRevisionsTest, AnEffectIsNoOtherLook)
{
  constexpr auto kGlowing = SurfaceEffect { .glow = { 1.0F, 1.0F, 1.0F } };
  auto crate = AddFurnished("crate");
  const auto other = AddFurnished("other");
  scene_->Update();
  const auto before = NodeRevisions::Of(crate);
  const auto effect = ShapeOf(crate).GetEffectRevision();
  const auto of_other = ShapeOf(other).GetEffectRevision();
  const auto surface = geometry_->Surfaces().surfaces.front().surface_id;

  ASSERT_TRUE(crate.GetRenderable().SetEffect(surface, kGlowing));
  scene_->Update();
  EXPECT_EQ(NodeRevisions::Of(crate), before);
  EXPECT_NE(ShapeOf(crate).GetEffectRevision(), effect);
  EXPECT_EQ(ShapeOf(crate).GetEffectRevision(), scene_->GetEffectRevision());
  EXPECT_EQ(ShapeOf(other).GetEffectRevision(), of_other);

  const auto same = scene_->GetEffectRevision();
  ASSERT_TRUE(crate.GetRenderable().SetEffect(surface, kGlowing));
  scene_->Update();
  EXPECT_EQ(scene_->GetEffectRevision(), same) << "it had this already";
}

//! Each scene counts for itself, so a copy gets the numbers of its own scene.
NOLINT_TEST_F(SceneRevisionsTest, CopyIsNewInItsScene)
{
  auto crate = AddFurnished("crate");
  for (auto step = 0; step < 10; ++step) {
    ASSERT_TRUE(crate.GetTransform().Translate({ 1.0F, 0.0F, 0.0F }));
    scene_->Update();
  }
  ASSERT_GT(NodeRevisions::Of(crate).place.get(), 5U);

  const auto town = std::make_shared<Scene>("town");
  const auto copy = Present(town->CreateNodeFrom(crate, "copy"));
  EXPECT_EQ(NodeRevisions::Of(copy), NodeRevisions {});
  town->Update();
  EXPECT_EQ(NodeRevisions::Of(copy),
    (NodeRevisions {
      .look = town->GetLookRevision(),
      .place = town->GetPlaceRevision(),
      .lamp = town->GetLightRevision<PointLight>(),
    }));
  EXPECT_LT(NodeRevisions::Of(copy).place, NodeRevisions::Of(crate).place);
}

//! The player falls into the abyss, and is back at the checkpoint. The camera
//! follows, so its last pictures do not count.
NOLINT_TEST_F(SceneRevisionsTest, CameraStartsAnewWithWhatItFollows)
{
  auto player = scene_->CreateNode("player");
  auto head = Present(scene_->CreateChildNode(player, "head"));
  ASSERT_TRUE(head.GetCamera<PerspectiveCamera>().Attach());
  const auto start = [&] -> StartRevision {
    scene_->Update();
    return Present(head.GetCameraAs<PerspectiveCamera>())
      .get()
      .GetStartRevision();
  };
  const auto first = start();

  ASSERT_TRUE(player.GetTransform().SetLocalPosition({ 0.0F, 0.0F, -9.0F }));
  ASSERT_TRUE(head.GetCamera<PerspectiveCamera>().SetFieldOfView(0.5F));
  EXPECT_EQ(start(), first);

  const auto teleport = [](SceneNode& node) -> bool {
    return node.GetTransform().Teleport({ 3.0F, 0.0F, 0.0F }, QuarterTurn());
  };
  ASSERT_TRUE(teleport(player));
  const auto back = start();
  EXPECT_NE(back, first);
  EXPECT_EQ(start(), back);

  ASSERT_TRUE(teleport(head));
  const auto again = start();
  EXPECT_NE(again, back);

  // It does not follow any more.
  ASSERT_TRUE(head.GetFlags().SetLocalValue(
    SceneNodeFlags::kIgnoreParentTransform, true));
  ASSERT_TRUE(teleport(player));
  EXPECT_EQ(start(), again);
}

NOLINT_TEST_F(SceneRevisionsTest, OnlyThePersonGivesAnotherAuthoredRevision)
{
  auto sun = scene_->CreateNode("sun");
  ASSERT_TRUE(sun.GetLight<DirectionalLight>().Attach());
  ASSERT_TRUE(scene_->GetFog().Attach());
  const auto updated = [&] -> AuthoredRevision {
    scene_->Update();
    return scene_->GetAuthoredRevision();
  };
  EXPECT_EQ(updated(), AuthoredRevision {});

  ASSERT_TRUE(sun.GetTransform().SetLocalRotation(QuarterTurn()));
  EXPECT_EQ(updated(), AuthoredRevision {});

  auto turned = AuthoredRevision {};
  {
    const auto authoring = scene_->BeginAuthoring();
    {
      const auto inner = scene_->BeginAuthoring();
    }
    ASSERT_TRUE(sun.GetTransform().SetLocalRotation(QuarterTurn()));
    EXPECT_EQ(scene_->GetAuthoredRevision(), AuthoredRevision {});
    turned = updated();
    EXPECT_NE(turned, AuthoredRevision {});

    // Refused, and no difference.
    EXPECT_FALSE(scene_->GetFog().SetMaxOpacity(-1.0F));
    EXPECT_TRUE(scene_->GetFog().SetHoldout(false));
    EXPECT_EQ(updated(), turned);

    ASSERT_TRUE(scene_->GetFog().SetMaxOpacity(0.5F));
  }
  EXPECT_NE(updated(), turned) << "it was changed before the scope ended";

  const auto last = scene_->GetAuthoredRevision();
  ASSERT_TRUE(scene_->GetFog().SetMaxOpacity(0.25F));
  EXPECT_EQ(updated(), last);
}

//! Such an object may outlive the scene.
NOLINT_TEST_F(SceneRevisionsTest, SceneMayEndBeforeThePersonIsDone)
{
  auto town = std::make_shared<Scene>("town");
  const auto authoring = town->BeginAuthoring();
  town.reset();
}

namespace {

  //! A house with a room, both with a shape and a lamp, and a shed. The fog is
  //! outside.
  struct Village {
    std::shared_ptr<Scene> scene;
    SceneNode house;
    SceneNode room;
    SceneNode shed;
    std::shared_ptr<const data::GeometryAsset> other_geometry;
  };

  //! What is to be another one after an edit and an update.
  struct Different {
    bool looks { false };
    bool places { false };
    bool starts { false };
    bool lamps { false };
    bool suns { false };
    bool fog { false };
  };

  struct EditCase {
    std::string name;
    std::function<bool(Village&)> edit;
    Different different;
    Listener::Events events;
  };

  auto PrintTo(const EditCase& edit, std::ostream* const out) -> void
  {
    *out << edit.name;
  }

  auto SetFlag(SceneNode& node, const SceneNodeFlags flag, const bool value)
    -> bool
  {
    return node.GetFlags().SetLocalValue(flag, value);
  }

  auto EditCases() -> std::vector<EditCase>
  {
    constexpr auto kAll = Different {
      .looks = true,
      .places = true,
      .starts = true,
      .lamps = true,
    };
    return {
      {
        .name = "CreateNode",
        .edit = [](Village& at) -> bool {
          return at.scene->CreateNode("lantern").IsAlive();
        },
        .different = {},
        .events = {},
      },
      {
        .name = "CopyNode",
        .edit = [](Village& at) -> bool {
          return at.scene->CreateNodeFrom(at.room, "copy").has_value();
        },
        .different = kAll,
        .events = { .lights = 1 },
      },
      {
        .name = "CopyWithAllBelow",
        .edit = [](Village& at) -> bool {
          return at.scene->CreateHierarchyFrom(at.house, "copy").IsAlive();
        },
        .different = kAll,
        .events = { .lights = 2 },
      },
      {
        .name = "DestroyNode",
        .edit
        = [](Village& at) -> bool { return at.scene->DestroyNode(at.room); },
        .different = kAll,
        .events = { .lights = 1, .destroyed = 1 },
      },
      {
        .name = "DestroyWithAllBelow",
        .edit = [](Village& at) -> bool {
          return at.scene->DestroyNodeHierarchy(at.house);
        },
        .different = kAll,
        .events = { .lights = 2, .destroyed = 2 },
      },
      {
        .name = "AnotherParent",
        .edit = [](Village& at) -> bool {
          return at.scene->ReparentNode(at.room, at.shed, false);
        },
        .different = { .places = true, .lamps = true },
        .events = { .parents = 1 },
      },
      {
        .name = "NoParent",
        .edit = [](Village& at) -> bool {
          return at.scene->MakeNodeRoot(at.room, false);
        },
        .different = { .places = true, .lamps = true },
        .events = { .parents = 1 },
      },
      {
        .name = "Move",
        .edit = [](Village& at) -> bool {
          return at.house.GetTransform().SetLocalPosition({ 9.0F, 0.0F, 0.0F });
        },
        .different = { .places = true, .lamps = true },
        .events = { .moved = 1 },
      },
      {
        .name = "Teleport",
        .edit = [](Village& at) -> bool {
          return at.house.GetTransform().Teleport(
            { 9.0F, 0.0F, 0.0F }, QuarterTurn());
        },
        .different = { .places = true, .starts = true, .lamps = true },
        .events = { .teleported = 1 },
      },
      {
        .name = "TeleportToWhereItStands",
        .edit = [](Village& at) -> bool {
          return at.house.GetTransform().Teleport(
            { 1.0F, 0.0F, 0.0F }, glm::quat { 1.0F, 0.0F, 0.0F, 0.0F });
        },
        .different = { .starts = true },
        .events = { .teleported = 1 },
      },
      {
        .name = "IgnoreParent",
        .edit = [](Village& at) -> bool {
          return SetFlag(at.room, SceneNodeFlags::kIgnoreParentTransform, true);
        },
        .different = { .places = true, .lamps = true },
        .events = { .parents = 1 },
      },
      {
        .name = "Hide",
        .edit = [](Village& at) -> bool {
          return SetFlag(at.house, SceneNodeFlags::kVisible, false);
        },
        .different = { .looks = true, .lamps = true },
        .events = { .lights = 2 },
      },
      {
        .name = "CastNoShadows",
        .edit = [](Village& at) -> bool {
          return SetFlag(at.room, SceneNodeFlags::kCastsShadows, false);
        },
        .different = { .looks = true, .lamps = true },
        .events = { .lights = 1 },
      },
      {
        .name = "ReceiveNoShadows",
        .edit = [](Village& at) -> bool {
          return SetFlag(at.room, SceneNodeFlags::kReceivesShadows, false);
        },
        .different = { .looks = true },
        .events = {},
      },
      {
        .name = "NotSelectable",
        .edit = [](Village& at) -> bool {
          return SetFlag(at.room, SceneNodeFlags::kRayCastingSelectable, false);
        },
        .different = {},
        .events = {},
      },
      {
        .name = "ReplaceAllFlags",
        .edit = [](Village& at) -> bool {
          return at.house.GetFlags().Replace(SceneNode::Flags {});
        },
        .different = { .looks = true, .lamps = true },
        .events = { .lights = 2 },
      },
      {
        .name = "SetGeometry",
        .edit = [](Village& at) -> bool {
          at.room.GetRenderable().SetGeometry(at.other_geometry);
          return true;
        },
        .different = { .looks = true },
        .events = {},
      },
      {
        .name = "DetachGeometry",
        .edit
        = [](Village& at) -> bool { return at.room.GetRenderable().Detach(); },
        .different = { .looks = true, .places = true, .starts = true },
        .events = {},
      },
      {
        .name = "AttachGeometry",
        .edit = [](Village& at) -> bool {
          at.shed.GetRenderable().SetGeometry(at.other_geometry);
          return true;
        },
        .different = { .looks = true, .places = true, .starts = true },
        .events = {},
      },
      {
        .name = "EditLight",
        .edit = [](Village& at) -> bool {
          return at.room.GetLight<PointLight>().SetRange(3.0F);
        },
        .different = { .lamps = true },
        .events = { .lights = 1 },
      },
      {
        .name = "DetachLight",
        .edit = [](Village& at) -> bool { return at.room.DetachLight(); },
        .different = { .lamps = true },
        .events = { .lights = 1 },
      },
      {
        .name = "AnotherKindOfLight",
        .edit = [](Village& at) -> bool {
          return at.room.GetLight<DirectionalLight>().Replace({});
        },
        .different = { .lamps = true, .suns = true },
        .events = { .lights = 1 },
      },
      {
        .name = "EditFog",
        .edit = [](Village& at) -> bool {
          return at.scene->GetFog().SetMaxOpacity(0.5F);
        },
        .different = { .fog = true },
        .events = {},
      },
      {
        .name = "DetachFog",
        .edit = [](Village& at) -> bool { return at.scene->GetFog().Detach(); },
        .different = { .fog = true },
        .events = {},
      },
    };
  }

  class SceneEditTest : public SceneRevisionsTest,
                        public ::testing::WithParamInterface<EditCase> { };

} // namespace

//! Each edit gives exactly the events and revisions that it should.
NOLINT_TEST_P(SceneEditTest, GivesItsEventsAndRevisions)
{
  auto house = AddFurnished("house");
  auto room = AddFurnishedBelow(house, "room");
  auto shed = scene_->CreateNode("shed");
  ASSERT_TRUE(house.GetTransform().SetLocalPosition({ 1.0F, 0.0F, 0.0F }));
  ASSERT_TRUE(shed.GetTransform().SetLocalPosition({ 5.0F, 0.0F, 0.0F }));
  ASSERT_TRUE(scene_->GetFog().Attach());
  ASSERT_TRUE(scene_->GetSkyLight().Attach());
  scene_->Update();
  auto listener = Listener {};
  ASSERT_TRUE(
    scene_->RegisterObserver(observer_ptr<ISceneObserver> { &listener }));
  const auto before = SceneRevisions::Of(*scene_);

  auto village = Village {
    .scene = scene_,
    .house = house,
    .room = room,
    .shed = shed,
    .other_geometry = MakeGeometry("Other"),
  };
  ASSERT_TRUE(GetParam().edit(village));
  EXPECT_EQ(SceneRevisions::Of(*scene_), before) << "only the update counts";
  scene_->Update();
  scene_->SyncObservers();

  const auto after = SceneRevisions::Of(*scene_);
  const auto& different = GetParam().different;
  EXPECT_EQ(after.looks != before.looks, different.looks);
  EXPECT_EQ(after.places != before.places, different.places);
  EXPECT_EQ(after.starts != before.starts, different.starts);
  EXPECT_EQ(after.lamps != before.lamps, different.lamps);
  EXPECT_EQ(after.suns != before.suns, different.suns);
  EXPECT_EQ(after.fog != before.fog, different.fog);
  EXPECT_EQ(after.sky_light, before.sky_light);
  EXPECT_EQ(listener.events, GetParam().events);

  scene_->Update();
  EXPECT_EQ(SceneRevisions::Of(*scene_), after);
  ASSERT_TRUE(
    scene_->UnregisterObserver(observer_ptr<ISceneObserver> { &listener }));
}

INSTANTIATE_TEST_SUITE_P(Edits, SceneEditTest, ::testing::ValuesIn(EditCases()),
  [](const ::testing::TestParamInfo<EditCase>& info) -> std::string {
    return info.param.name;
  });

namespace {

  //! All that who draws a node can see of it, and its numbers.
  struct Seen {
    std::optional<
      std::tuple<const data::GeometryAsset*, bool, bool, bool, bool>>
      look;
    std::optional<std::tuple<float, bool, bool>> lamp;
    std::optional<std::tuple<std::array<std::uint32_t, 16>,
      std::array<std::uint32_t, 4>, std::array<std::uint32_t, 3>>>
      place;
    LookRevision look_revision;
    PlaceRevision place_revision;
    LightRevision lamp_revision;

    static auto Of(const SceneNode& node) -> Seen
    {
      auto seen = Seen {};
      const auto& impl = Present(node.GetImpl()).get();
      const auto& flags = impl.GetFlags();
      const auto shown = flags.GetEffectiveValue(SceneNodeFlags::kVisible);
      const auto casts = flags.GetEffectiveValue(SceneNodeFlags::kCastsShadows);
      const auto transform = node.GetTransform();
      seen.place = std::tuple {
        std::bit_cast<std::array<std::uint32_t, 16>>(
          Present(transform.GetWorldMatrix())),
        std::bit_cast<std::array<std::uint32_t, 4>>(
          Present(transform.GetWorldRotation())),
        std::bit_cast<std::array<std::uint32_t, 3>>(
          Present(transform.GetWorldScale())),
      };
      if (impl.HasComponent<RenderableComponent>()) {
        const auto& shape = ShapeOf(node);
        seen.look = std::tuple { shape.GetGeometry().get(), shown, casts,
          flags.GetEffectiveValue(SceneNodeFlags::kStatic),
          flags.GetEffectiveValue(SceneNodeFlags::kReceivesShadows) };
        seen.look_revision = shape.GetLookRevision();
        seen.place_revision = shape.GetPlaceRevision();
      }
      if (impl.HasComponent<PointLight>()) {
        const auto& lamp = LampOf(node);
        seen.lamp = std::tuple { lamp.GetLuminousFluxLm(), shown, casts };
        seen.lamp_revision = lamp.GetRevision();
      }
      return seen;
    }
  };

  using Picture = std::map<NodeHandle, Seen>;

  //! Changes a scene at random, one edit at a time.
  class SceneRandomRevisionsTest
    : public SceneRevisionsTest,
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
      const auto yes = Draw(2U) != 0U;
      const auto amount = static_cast<float>(1U + Draw(4U));
      switch (Draw(11U)) {
      case 0U:
        nodes_.push_back(Present(scene_->CreateChildNode(node, "child")));
        break;
      case 1U:
        node.GetTransform().SetLocalPosition({ amount, 0.0F, 0.0F });
        break;
      case 2U:
        node.GetTransform().SetLocalRotation(
          glm::angleAxis(amount, glm::vec3 { 0.0F, 0.0F, 1.0F }));
        break;
      case 3U:
        node.GetFlags().SetLocalValue(kFlags.at(Draw(kFlags.size())), yes);
        break;
      case 4U:
        node.GetFlags().SetInherited(kFlags.at(Draw(kFlags.size())), true);
        break;
      case 5U:
        std::ignore = scene_->ReparentNode(node, other, yes);
        break;
      case 6U:
        std::ignore = scene_->MakeNodeRoot(node, yes);
        break;
      case 7U:
        node.GetRenderable().SetGeometry(yes ? geometry_ : other_geometry_);
        break;
      case 8U:
        if (!node.GetLight<PointLight>().SetLuminousFluxLm(amount)) {
          node.GetLight<PointLight>().Attach({ .luminous_flux_lm = amount });
        }
        break;
      case 9U:
        if (yes) {
          node.DetachLight();
        } else {
          node.GetRenderable().Detach();
        }
        break;
      default:
        if (nodes_.size() > kMost) {
          std::ignore = scene_->DestroyNodeHierarchy(node);
        } else {
          nodes_.push_back(
            Present(scene_->CreateChildNodeFrom(other, node, "clone")));
        }
        break;
      }
    }

    [[nodiscard]] auto Look() const -> Picture
    {
      auto picture = Picture {};
      for (const auto& node : nodes_) {
        if (node.IsAlive()) {
          picture.emplace(node.GetHandle(), Seen::Of(node));
        }
      }
      return picture;
    }

    //! Another number exactly where something is different or new. The one for
    //! all is another one when one of them is, or is gone.
    static auto ExpectCounted(const Picture& before, const Picture& after,
      const SceneRevisions& all_before, const SceneRevisions& all_after) -> void
    {
      auto different = Different {};
      for (const auto& [node, now] : after) {
        const auto known = before.find(node);
        const auto was = known != before.end() ? known->second : Seen {};
        if (now.look.has_value()) {
          const bool is_new = !was.look.has_value();
          const bool look = is_new || now.look != was.look;
          const bool place = is_new || now.place != was.place;
          EXPECT_EQ(now.look_revision != was.look_revision, look);
          EXPECT_EQ(now.place_revision != was.place_revision, place);
          different.looks |= look;
          different.places |= place;
        }
        if (now.lamp.has_value()) {
          const bool lamp = now.lamp != was.lamp || now.place != was.place;
          EXPECT_EQ(now.lamp_revision != was.lamp_revision, lamp);
          different.lamps |= lamp;
        }
      }
      for (const auto& [node, was] : before) {
        const auto left = after.find(node);
        const auto now = left != after.end() ? left->second : Seen {};
        different.looks |= was.look.has_value() && !now.look.has_value();
        different.places |= was.look.has_value() && !now.look.has_value();
        different.lamps |= was.lamp.has_value() && !now.lamp.has_value();
      }
      EXPECT_EQ(all_after.looks != all_before.looks, different.looks);
      EXPECT_EQ(all_after.places != all_before.places, different.places);
      EXPECT_EQ(all_after.lamps != all_before.lamps, different.lamps);
    }

  private:
    static constexpr std::size_t kFewest = 4U;
    static constexpr std::size_t kMost = 30U;
    static constexpr auto kFlags = std::array {
      SceneNodeFlags::kVisible,
      SceneNodeFlags::kStatic,
      SceneNodeFlags::kCastsShadows,
      SceneNodeFlags::kReceivesShadows,
      SceneNodeFlags::kRayCastingSelectable,
      SceneNodeFlags::kIgnoreParentTransform,
    };

    auto Draw(const std::size_t count) -> std::size_t
    {
      return dice_() % count;
    }
    auto Any() -> SceneNode { return nodes_.at(Draw(nodes_.size())); }

    std::shared_ptr<const data::GeometryAsset> other_geometry_
      = MakeGeometry("Other");
    std::vector<SceneNode> nodes_;
    std::minstd_rand dice_ { GetParam() };
  };

} // namespace

NOLINT_TEST_P(SceneRandomRevisionsTest, ExactlyWhatDiffersIsCounted)
{
  constexpr int kEdits = 500;
  auto before = Picture {};
  for (int edit = 0; edit < kEdits; ++edit) {
    SCOPED_TRACE(edit);
    const auto all_before = SceneRevisions::Of(*scene_);
    ASSERT_NO_FATAL_FAILURE(EditOnce());
    scene_->Update();
    auto after = Look();
    ExpectCounted(before, after, all_before, SceneRevisions::Of(*scene_));
    ASSERT_FALSE(HasFailure());
    before = std::move(after);
  }
}

INSTANTIATE_TEST_SUITE_P(
  Seeds, SceneRandomRevisionsTest, ::testing::Range(1U, 17U));

} // namespace oxygen::scene::testing
