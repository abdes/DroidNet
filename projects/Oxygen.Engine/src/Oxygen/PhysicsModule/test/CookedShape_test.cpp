//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <memory>
#include <variant>
#include <vector>

#include <Oxygen/Base/Sha256.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Meta/Physics/Backend.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/CollisionShapeAsset.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PhysicsResource.h>
#include <Oxygen/Physics/Shape.h>
#include <Oxygen/PhysicsModule/CookedShape.h>
#include <Oxygen/Serio/Testing/TestBytes.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::physics::test {

namespace {

  namespace pak = data::pak::physics;
  using Backend = core::meta::physics::PhysicsBackend;

  const auto kShape = data::AssetKey::FromVirtualPath("/Content/Hull.oshape");
  const auto kData = data::AssetKey::FromVirtualPath("/Content/Hull.data");

  auto MakePrepared(const pak::PhysicsResourceFormat format)
    -> data::CollisionShapeAsset::Payloads
  {
    const auto bytes = std::vector<std::byte>(3U, std::byte { 9 });
    return {
      {
        kData,
        std::make_shared<const data::PhysicsResource>(
          pak::PhysicsResourceDesc {
            .size_bytes = 3U,
            .format = format,
            .content_hash = base::ComputeSha256(bytes),
          },
          serio::testing::OwnedBytes(bytes)),
      },
    };
  }

  auto HullDesc() -> pak::CollisionShapeAssetDesc
  {
    auto desc = pak::CollisionShapeAssetDesc {};
    desc.shape_type = pak::ShapeType::kConvexHull;
    desc.cooked_shape_ref = {
      .payload_asset_key = kData,
      .payload_type = pak::ShapePayloadType::kConvex,
    };
    return desc;
  }

} // namespace

NOLINT_TEST(CookedShapeTest, ShapeKeepsItsFormAndItsPlace)
{
  auto desc = pak::CollisionShapeAssetDesc {};
  desc.shape_type = pak::ShapeType::kBox;
  desc.shape_params.box = { .half_extents = { 1.0F, 2.0F, 3.0F } };
  desc.local_position[2] = 4.0F;
  desc.local_rotation[2] = 1.0F;
  desc.local_rotation[3] = 0.0F;
  desc.local_scale[0] = 5.0F;
  desc.is_sensor = pak::kShapeIsSensorTrue;

  const auto shape = MakeShapeDesc(
    data::CollisionShapeAsset { kShape, desc, {} }, Backend::kJolt);
  ASSERT_HAS_VALUE(shape);
  const auto* const box = std::get_if<BoxShape>(&shape->geometry);
  ASSERT_NE(box, nullptr);
  EXPECT_EQ(box->extents, Vec3(1.0F, 2.0F, 3.0F));
  EXPECT_EQ(shape->local_position, Vec3(0.0F, 0.0F, 4.0F));
  EXPECT_EQ(shape->local_rotation, Quat(0.0F, 0.0F, 0.0F, 1.0F));
  EXPECT_EQ(shape->local_scale, Vec3(5.0F, 1.0F, 1.0F));
  EXPECT_TRUE(shape->is_sensor);
}

NOLINT_TEST(CookedShapeTest, HullTakesItsPreparedData)
{
  auto cooked = data::CollisionShapeAsset { kShape, HullDesc(), {} };
  auto missing = MakeShapeDesc(cooked, Backend::kJolt);
  ASSERT_TRUE(missing.has_error());
  EXPECT_EQ(missing.error(), CookedShapeError::kMissingData);

  cooked.SetPayloads(
    MakePrepared(pak::PhysicsResourceFormat::kJoltShapeBinary));
  const auto shape = MakeShapeDesc(cooked, Backend::kJolt);
  ASSERT_HAS_VALUE(shape);
  const auto* const hull = std::get_if<ConvexHullShape>(&shape->geometry);
  ASSERT_NE(hull, nullptr);
  EXPECT_EQ(hull->cooked_payload.payload_type, ShapePayloadType::kConvex);
  EXPECT_EQ(hull->cooked_payload.data, std::vector<std::uint8_t>(3U, 9U));
}

NOLINT_TEST(CookedShapeTest, DataOfAnotherPhysicsEngineIsRefused)
{
  auto cooked = data::CollisionShapeAsset { kShape, HullDesc(), {} };
  cooked.SetPayloads(
    MakePrepared(pak::PhysicsResourceFormat::kPhysXConvexMeshBinary));
  EXPECT_TRUE(MakeShapeDesc(cooked, Backend::kPhysX).has_value());
  const auto refused = MakeShapeDesc(cooked, Backend::kJolt);
  ASSERT_TRUE(refused.has_error());
  EXPECT_EQ(refused.error(), CookedShapeError::kWrongData);
}

NOLINT_TEST(CookedShapeTest, CompoundHasItsChildrenInPlace)
{
  auto desc = pak::CollisionShapeAssetDesc {};
  desc.shape_type = pak::ShapeType::kCompound;
  auto ball = pak::CompoundShapeChildDesc {};
  ball.shape_type
    = static_cast<decltype(ball.shape_type)>(pak::ShapeType::kSphere);
  ball.radius = 2.0F;
  ball.local_position[0] = 6.0F;
  auto hull = pak::CompoundShapeChildDesc {};
  hull.shape_type
    = static_cast<decltype(hull.shape_type)>(pak::ShapeType::kConvexHull);
  hull.payload_asset_key = kData;
  auto cooked = data::CollisionShapeAsset { kShape, desc, { ball, hull } };
  cooked.SetPayloads(
    MakePrepared(pak::PhysicsResourceFormat::kJoltShapeBinary));

  const auto shape = MakeShapeDesc(cooked, Backend::kJolt);
  ASSERT_HAS_VALUE(shape);
  const auto* const compound = std::get_if<CompoundShape>(&shape->geometry);
  ASSERT_NE(compound, nullptr);
  ASSERT_EQ(compound->children.size(), 2U);
  const auto& first = compound->children.front();
  ASSERT_TRUE(std::holds_alternative<SphereShape>(first.shape));
  EXPECT_EQ(std::get<SphereShape>(first.shape).radius, 2.0F);
  EXPECT_EQ(first.local_position, Vec3(6.0F, 0.0F, 0.0F));
  EXPECT_TRUE(
    std::holds_alternative<ConvexHullShape>(compound->children.back().shape));
}

} // namespace oxygen::physics::test
