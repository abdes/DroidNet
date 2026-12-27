//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <memory>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/CollisionShapeData.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/ResidencyPolicy.h>
#include <Oxygen/Content/test/Fakes/StubAssetLoader.h>
#include <Oxygen/Cooker/testing/DescriptorDefects.h>
#include <Oxygen/Cooker/testing/PhysicsSidecarBuilder.h>
#include <Oxygen/Cooker/testing/SceneBuilder.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/Asset.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PhysicsSceneAsset.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Physics/Shape.h>
#include <Oxygen/PhysicsModule/CookedScenePhysics.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::physics::test {

namespace {

  namespace pak = data::pak::physics;
  using cooker::testing::DescriptorDefects;
  using cooker::testing::PhysicsSidecarBuilder;
  using cooker::testing::SceneBuilder;

  const auto kScene = data::AssetKey::FromVirtualPath("/Game/Yard.oscene");
  const auto kPhysics = data::AssetKey::FromVirtualPath("/Game/Yard.opscene");
  const auto kBox = data::AssetKey::FromVirtualPath("/Game/Box.ocshape");
  const auto kWood = data::AssetKey::FromVirtualPath("/Game/Wood.opmat");
  const auto kHinge = data::AssetKey::FromVirtualPath("/Game/Hinge.data");
  constexpr auto kWoodFriction = 0.8F;

  //! Has one scene with its physics, and a wooden box when a test adds it.
  class YardLoader final : public content::testing::StubAssetLoader {
  public:
    using StubAssetLoader::StartLoadPhysicsSceneAsset;

    std::shared_ptr<data::PhysicsSceneAsset> physics;
    bool has_physics { true };
    bool has_box { true };
    bool has_wood { true };

    [[nodiscard]] auto FindPhysicsSidecarAssetKeyForScene(
      const data::Asset& scene) const -> std::optional<data::AssetKey> override
    {
      return has_physics && scene.GetAssetKey() == kScene
        ? std::optional { kPhysics }
        : std::nullopt;
    }

    void StartLoadPhysicsSceneAsset(
      const data::AssetKey& key, PhysicsSceneCallback on_complete) override
    {
      on_complete(key == kPhysics ? physics : nullptr);
    }

    [[nodiscard]] auto ReadCollisionShapeForAsset(
      const data::Asset& /*context_asset*/, const data::AssetKey& key) const
      -> std::optional<content::CollisionShapeData> override
    {
      if (!has_box || key != kBox) {
        return std::nullopt;
      }
      auto box = content::CollisionShapeData {};
      box.descriptor.shape_type = pak::ShapeType::kBox;
      box.descriptor.shape_params.box
        = { .half_extents = { 1.0F, 2.0F, 3.0F } };
      box.descriptor.material_asset_key = kWood;
      return box;
    }

    [[nodiscard]] auto ReadPhysicsMaterialAssetDescForAsset(
      const data::Asset& /*context_asset*/, const data::AssetKey& key) const
      -> std::optional<pak::PhysicsMaterialAssetDesc> override
    {
      if (!has_wood || key != kWood) {
        return std::nullopt;
      }
      auto wood = pak::PhysicsMaterialAssetDesc {};
      wood.static_friction = kWoodFriction;
      return wood;
    }
  };

  //! The physics of a crate and a post, joined when a test asks for it.
  class CookedScenePhysicsTest : public ::testing::Test {
  protected:
    CookedScenePhysicsTest()
    {
      bindings_.RigidBody(crate_, kBox, kWood).RigidBody(post_, kBox, kWood);
    }

    auto CookPhysics() -> std::vector<std::byte>
    {
      return bindings_.Bytes(kScene, yard_.Bytes(), "Yard");
    }

    auto Load(std::vector<std::byte> physics) -> ScenePhysicsLoad
    {
      loader_.physics
        = std::make_shared<data::PhysicsSceneAsset>(kPhysics, physics);
      return co::Run(loop_,
        LoadScenePhysics(observer_ptr<content::IAssetLoader> { &loader_ },
          yard_.Build(kScene), content::LoadRequest {}));
    }

    //! Expects that `physics` does not load, because of `error`.
    auto ExpectFailure(
      std::vector<std::byte> physics, const ScenePhysicsError error) -> void
    {
      const auto loaded = Load(std::move(physics));
      ASSERT_TRUE(loaded.has_error());
      EXPECT_EQ(loaded.error().error, error) << loaded.error().message;
      EXPECT_FALSE(loaded.error().message.empty());
    }

    co::testing::TestEventLoop loop_;
    SceneBuilder yard_ { "Yard" };
    cooker::testing::SceneNode crate_ = yard_.Node("Crate");
    cooker::testing::SceneNode post_ = yard_.Node("Post");
    PhysicsSidecarBuilder bindings_;
    YardLoader loader_;
  };

} // namespace

NOLINT_TEST_F(CookedScenePhysicsTest, LoadsShapesWithTheirMaterial)
{
  const auto loaded = Load(CookPhysics());

  ASSERT_HAS_VALUE(loaded);
  ASSERT_NE(*loaded, nullptr);
  EXPECT_EQ((*loaded)->Asset().GetAssetKey(), kPhysics);
  const auto shape = (*loaded)->FindShape(kBox);
  ASSERT_NE(shape, nullptr);
  const auto* const box = std::get_if<BoxShape>(&shape->desc.geometry);
  ASSERT_NE(box, nullptr);
  EXPECT_EQ(box->extents, (Vec3 { 1.0F, 2.0F, 3.0F }));
  ASSERT_HAS_VALUE(shape->material);
  EXPECT_FLOAT_EQ(shape->material->static_friction, kWoodFriction);
  EXPECT_EQ((*loaded)->FindShape(kWood), nullptr);
}

NOLINT_TEST_F(CookedScenePhysicsTest, SceneWithoutPhysicsIsNoFailure)
{
  loader_.has_physics = false;

  const auto loaded = Load(CookPhysics());

  ASSERT_HAS_VALUE(loaded);
  EXPECT_EQ(*loaded, nullptr);
}

NOLINT_TEST_F(CookedScenePhysicsTest, RefusesPhysicsOfAnotherScene)
{
  auto physics = CookPhysics();
  DescriptorDefects::SetSidecarScene(physics, kBox);

  ExpectFailure(std::move(physics), ScenePhysicsError::kOtherScene);
}

NOLINT_TEST_F(CookedScenePhysicsTest, RefusesPhysicsOfOtherNodes)
{
  auto physics = CookPhysics();
  DescriptorDefects::CorruptSidecarSceneLayout(physics);

  ExpectFailure(std::move(physics), ScenePhysicsError::kOtherScene);
}

NOLINT_TEST_F(CookedScenePhysicsTest, RefusesPhysicsOfAnotherNodeCount)
{
  auto physics = CookPhysics();
  DescriptorDefects::SetSidecarNodeCount(physics, 3U);

  ExpectFailure(std::move(physics), ScenePhysicsError::kOtherScene);
}

NOLINT_TEST_F(CookedScenePhysicsTest, RefusesPhysicsForAnotherBackend)
{
  bindings_.Backend(pak::PhysicsBackend::kPhysX);

  ExpectFailure(CookPhysics(), ScenePhysicsError::kOtherBackend);
}

NOLINT_TEST_F(CookedScenePhysicsTest, FailsWithoutAShape)
{
  loader_.has_box = false;

  ExpectFailure(CookPhysics(), ScenePhysicsError::kNotLoaded);
}

NOLINT_TEST_F(CookedScenePhysicsTest, FailsWithoutAMaterial)
{
  loader_.has_wood = false;

  ExpectFailure(CookPhysics(), ScenePhysicsError::kNotLoaded);
}

NOLINT_TEST_F(CookedScenePhysicsTest, FailsWithoutPreparedData)
{
  bindings_.Joint(crate_, post_, kHinge);

  ExpectFailure(CookPhysics(), ScenePhysicsError::kNotLoaded);
}

} // namespace oxygen::physics::test
