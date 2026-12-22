//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Data/PhysicsMaterialEncoder.h

#include <cstdint>
#include <optional>

#include <Oxygen/Content/Loaders/PhysicsAssetLoader.h>
#include <Oxygen/Cooker/testing/Descriptors.h>
#include <Oxygen/Cooker/testing/ProductLoad.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PhysicsMaterialEncoder.h>
#include <Oxygen/Testing/GTest.h>

namespace {

namespace data = oxygen::data;
namespace physics = oxygen::data::pak::physics;
using data::EncodePhysicsMaterial;
using data::PhysicsMaterialContent;
using oxygen::content::loaders::LoadPhysicsMaterialDescriptor;
using oxygen::cooker::testing::LoadDescriptor;
using oxygen::cooker::testing::PhysicsMaterialRefusal;
using oxygen::cooker::testing::ReadDescriptorString;

//! A slippery material `Ice`.
auto Ice() -> PhysicsMaterialContent
{
  auto content = PhysicsMaterialContent {};
  content.record.header.name_offset = content.strings.Add("Ice");
  content.record.static_friction = 0.05F;
  content.record.combine_mode_friction = physics::PhysicsCombineMode::kMax;
  return content;
}

NOLINT_TEST(PhysicsMaterialEncoderTest, MaterialReadsBack)
{
  const auto bytes = EncodePhysicsMaterial(Ice());

  EXPECT_EQ(PhysicsMaterialRefusal(bytes), std::nullopt);
  const auto read = LoadDescriptor(
    bytes, data::AssetReferences {}, LoadPhysicsMaterialDescriptor);
  EXPECT_EQ(ReadDescriptorString(bytes, read.header.name_offset), "Ice");
  EXPECT_FLOAT_EQ(read.static_friction, 0.05F);
  EXPECT_EQ(read.combine_mode_friction, physics::PhysicsCombineMode::kMax);
}

//! The type and version are the format's, whatever the record says.
NOLINT_TEST(PhysicsMaterialEncoderTest, HeaderIsTheFormats)
{
  auto content = Ice();
  content.record.header.asset_type
    = static_cast<uint8_t>(data::AssetType::kScene);
  content.record.header.version = 0U;

  EXPECT_EQ(EncodePhysicsMaterial(content), EncodePhysicsMaterial(Ice()));
}

} // namespace
