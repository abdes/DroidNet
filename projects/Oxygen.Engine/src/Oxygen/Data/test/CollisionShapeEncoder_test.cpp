//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Data/CollisionShapeEncoder.h

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Content/Loaders/PhysicsAssetLoader.h>
#include <Oxygen/Cooker/testing/Descriptors.h>
#include <Oxygen/Cooker/testing/ProductLoad.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/CollisionShapeEncoder.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Testing/GTest.h>

namespace {

namespace data = oxygen::data;
namespace physics = oxygen::data::pak::physics;
using data::CollisionShapeContent;
using data::EncodeCollisionShape;
using oxygen::content::loaders::LoadCollisionShapeDescriptor;
using oxygen::cooker::testing::CollisionShapeRefusal;
using oxygen::cooker::testing::LoadDescriptor;
using oxygen::cooker::testing::ReadDescriptorString;
using physics::ShapeType;

auto Wood() -> data::AssetKey
{
  return data::AssetKey::FromVirtualPath("/Game/Wood.opmat");
}

//! The references of a shape of the material Wood without cooked payloads.
auto WoodOnly() -> oxygen::Result<data::AssetReferences, std::string>
{
  return data::AssetReferences::Create({},
    {
      {
        .key = Wood(),
        .kind = data::KeyReferenceKind::kAsset,
        .expected_type = data::AssetType::kPhysicsMaterial,
      },
    });
}

//! A wooden shape `Prop` of `type`, with no parameters set.
auto Prop(const ShapeType type) -> CollisionShapeContent
{
  auto content = CollisionShapeContent {};
  content.record.header.name_offset = content.strings.Add("Prop");
  content.record.shape_type = type;
  content.record.material_asset_key = Wood();
  return content;
}

//! A sphere child of radius `radius`.
auto SphereChild(const float radius) -> physics::CompoundShapeChildDesc
{
  auto child = physics::CompoundShapeChildDesc {};
  child.shape_type = static_cast<uint32_t>(ShapeType::kSphere);
  child.radius = radius;
  return child;
}

//! A compound of two spheres, of radius 1 and 2.
auto TwoSpheres() -> CollisionShapeContent
{
  auto content = Prop(ShapeType::kCompound);
  content.children = { SphereChild(1.0F), SphereChild(2.0F) };
  return content;
}

NOLINT_TEST(CollisionShapeEncoderTest, ShapeReadsBackItsParameters)
{
  const auto references = WoodOnly();
  ASSERT_HAS_VALUE(references);
  auto content = Prop(ShapeType::kSphere);
  content.record.shape_params.sphere = { .radius = 0.5F };

  const auto bytes = EncodeCollisionShape(content);

  EXPECT_EQ(CollisionShapeRefusal(bytes), std::nullopt);
  const auto read
    = LoadDescriptor(bytes, *references, LoadCollisionShapeDescriptor);
  EXPECT_EQ(
    ReadDescriptorString(bytes, read.descriptor.header.name_offset), "Prop");
  EXPECT_EQ(read.descriptor.shape_type, ShapeType::kSphere);
  EXPECT_FLOAT_EQ(read.descriptor.shape_params.sphere.radius, 0.5F);
  EXPECT_TRUE(read.children.empty());
}

//! The children of a compound follow its record, in order.
NOLINT_TEST(CollisionShapeEncoderTest, CompoundReadsBackItsChildren)
{
  const auto references = WoodOnly();
  ASSERT_HAS_VALUE(references);

  const auto bytes = EncodeCollisionShape(TwoSpheres());

  EXPECT_EQ(CollisionShapeRefusal(bytes), std::nullopt);
  const auto read
    = LoadDescriptor(bytes, *references, LoadCollisionShapeDescriptor);
  ASSERT_EQ(read.children.size(), 2U);
  EXPECT_FLOAT_EQ(read.children.front().radius, 1.0F);
  EXPECT_FLOAT_EQ(read.children.back().radius, 2.0F);
}

//! The type and version are the format's, and a compound locates the children
//! it has, whatever the record says.
NOLINT_TEST(CollisionShapeEncoderTest, HeaderAndChildrenComeFromTheContent)
{
  auto content = TwoSpheres();
  content.record.header.asset_type
    = static_cast<uint8_t>(data::AssetType::kScene);
  content.record.header.version = 0U;
  content.record.shape_params.compound
    = { .child_count = 9U, .child_byte_offset = 1U };

  EXPECT_EQ(EncodeCollisionShape(content), EncodeCollisionShape(TwoSpheres()));
}

//! Whether a compound needs children is the reader's rule: the encoder lays
//! one out without any, and the reader refuses it.
NOLINT_TEST(
  CollisionShapeEncoderTest, CompoundWithoutChildrenIsTheReadersToRefuse)
{
  EXPECT_EQ(
    CollisionShapeRefusal(EncodeCollisionShape(Prop(ShapeType::kCompound))),
    data::CookedDefect::kInconsistent);
}

//! Only the record of a compound can locate children.
NOLINT_TEST(CollisionShapeEncoderTest, RefusesChildrenOfAnotherShape)
{
  auto content = Prop(ShapeType::kSphere);
  content.children = { SphereChild(1.0F) };

  EXPECT_THROW(
    static_cast<void>(EncodeCollisionShape(content)), std::invalid_argument);
}

} // namespace
