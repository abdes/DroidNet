//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "Fixtures/PhysicsLoaderTestFixtures.h"

#include <Oxygen/Base/Sha256.h>
#include <Oxygen/Content/Loaders/PhysicsResourceLoader.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PhysicsResource.h>
#include <Oxygen/Testing/GTest.h>

using testing::NotNull;

using oxygen::content::loaders::LoadPhysicsResource;

namespace {

//! The defect `load` is refused with, or nothing when it does not throw.
auto DefectOf(auto&& load) -> std::optional<oxygen::data::CookedDefect>
{
  try {
    load();
  } catch (const oxygen::data::CookedFormatError& error) {
    return error.Defect();
  }
  return std::nullopt;
}

class PhysicsResourceLoaderHappyPathTest
  : public oxygen::content::testing::PhysicsResourceFixtureBase { };

class PhysicsResourceLoaderValidationTest
  : public oxygen::content::testing::PhysicsResourceFixtureBase { };

NOLINT_TEST_F(
  PhysicsResourceLoaderHappyPathTest, LoadPhysicsResourceValidInputSucceeds)
{
  oxygen::data::pak::physics::PhysicsResourceDesc desc {};
  desc.data_offset = 256;
  desc.size_bytes = 96;
  desc.format
    = oxygen::data::pak::physics::PhysicsResourceFormat::kJoltShapeBinary;
  desc.content_hash = oxygen::base::ComputeSha256(
    std::vector<std::byte>(desc.size_bytes, std::byte { 0x7A }));
  WriteDescriptorAndData(desc, 0x7A);

  const auto resource = LoadPhysicsResource(MakeContext());

  ASSERT_THAT(resource, NotNull());
  EXPECT_EQ(resource->GetDataOffset(), 256U);
  EXPECT_EQ(resource->GetDataSize(), 96U);
  EXPECT_EQ(resource->GetFormat(),
    oxygen::data::pak::physics::PhysicsResourceFormat::kJoltShapeBinary);
  EXPECT_EQ(resource->GetContentHash(), desc.content_hash);
  EXPECT_THAT(resource->GetData(), ::testing::Each(static_cast<uint8_t>(0x7A)));
}

NOLINT_TEST_F(
  PhysicsResourceLoaderValidationTest, LoadPhysicsResourceTruncatedDescThrows)
{
  std::vector<std::byte> short_bytes(
    sizeof(oxygen::data::pak::physics::PhysicsResourceDesc) / 2,
    std::byte { 0 });
  auto packed_desc = desc_writer_.ScopedAlignment(1);
  const auto write_result = desc_writer_.WriteBlob(
    std::span<const std::byte>(short_bytes.data(), short_bytes.size()));
  ASSERT_TRUE(write_result);

  const auto defect
    = DefectOf([&] { (void)LoadPhysicsResource(MakeContext()); });
  ASSERT_HAS_VALUE(defect);
  EXPECT_EQ(*defect, oxygen::data::CookedDefect::kTruncated);
}

NOLINT_TEST_F(
  PhysicsResourceLoaderValidationTest, LoadPhysicsResourceDataReadFailureThrows)
{
  oxygen::data::pak::physics::PhysicsResourceDesc desc {};
  desc.data_offset = 64;
  desc.size_bytes = 8;
  desc.format
    = oxygen::data::pak::physics::PhysicsResourceFormat::kJoltShapeBinary;

  auto packed_desc = desc_writer_.ScopedAlignment(1);
  const auto desc_bytes = std::as_bytes(std::span(&desc, 1U));
  const auto desc_result = desc_writer_.WriteBlob(desc_bytes);
  ASSERT_TRUE(desc_result);

  const auto defect
    = DefectOf([&] { (void)LoadPhysicsResource(MakeContext()); });
  ASSERT_HAS_VALUE(defect);
  EXPECT_EQ(*defect, oxygen::data::CookedDefect::kSizeMismatch);
}

//! The physics engine does not check what it reads, so damaged data never
//! reaches it.
NOLINT_TEST_F(
  PhysicsResourceLoaderValidationTest, LoadPhysicsResourceDamagedDataThrows)
{
  oxygen::data::pak::physics::PhysicsResourceDesc desc {};
  desc.data_offset = 64;
  desc.size_bytes = 32;
  desc.content_hash = oxygen::base::ComputeSha256(
    std::vector<std::byte>(desc.size_bytes, std::byte { 0x7A }));
  WriteDescriptorAndData(desc, 0x7B);

  const auto defect
    = DefectOf([&] { (void)LoadPhysicsResource(MakeContext()); });
  ASSERT_HAS_VALUE(defect);
  EXPECT_EQ(*defect, oxygen::data::CookedDefect::kDigestMismatch);
}

} // namespace
