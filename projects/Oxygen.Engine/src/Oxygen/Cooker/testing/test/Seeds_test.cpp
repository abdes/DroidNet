//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <limits>
#include <set>
#include <string>
#include <vector>

#include <Oxygen/Base/Uuid.h>
#include <Oxygen/Cooker/testing/CookedPak.h>
#include <Oxygen/Cooker/testing/LooseCookedRoot.h>
#include <Oxygen/Cooker/testing/MaterialBuilder.h>
#include <Oxygen/Cooker/testing/Seeds.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/SourceKey.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::cooker::testing::BaseEntry;
using oxygen::cooker::testing::CookedPak;
using oxygen::cooker::testing::LooseCookedRoot;
using oxygen::cooker::testing::MaterialBuilder;
using oxygen::cooker::testing::SeedBytes;
using oxygen::cooker::testing::SourceKeyOf;
using oxygen::cooker::testing::UuidOf;

constexpr auto kSeedCount
  = uint32_t { std::numeric_limits<uint8_t>::max() } + 1U;

NOLINT_TEST(SeedsTest, SeedBytesRepeatTheSeed)
{
  EXPECT_EQ(SeedBytes(7U), std::vector(4U, std::byte { 7U }));
  EXPECT_EQ(SeedBytes(9U, 3U), std::vector(3U, std::byte { 9U }));
  EXPECT_TRUE(SeedBytes(9U, 0U).empty());
}

//! Every seed gives a valid identity of its own, whose text the product reads
//! back, and the same one each time.
NOLINT_TEST(SeedsTest, EverySeedIsAnIdentityOfItsOwn)
{
  auto texts = std::set<std::string> {};
  for (uint32_t value = 0U; value < kSeedCount; ++value) {
    const auto seed = static_cast<uint8_t>(value);
    const auto key = SourceKeyOf(seed);
    const auto text = to_string(key);

    EXPECT_TRUE(UuidOf(seed).IsValidV7()) << value;
    EXPECT_EQ(key.get(), UuidOf(seed)) << value;
    EXPECT_EQ(key, SourceKeyOf(seed)) << value;
    const auto read = oxygen::data::SourceKey::FromString(text);
    ASSERT_HAS_VALUE(read) << value;
    EXPECT_EQ(*read, key) << value;
    texts.insert(text);
  }
  EXPECT_EQ(texts.size(), kSeedCount);
}

//! The base entry of an asset without resources is the one the product
//! catalogs for it.
NOLINT_TEST(SeedsTest, BaseEntryIsTheProductsCatalogEntry)
{
  auto game = LooseCookedRoot { "Game" };
  const auto plain = MaterialBuilder { "Plain" };
  const auto key = game.Material("Materials/Plain.omat", plain);

  const auto entry
    = BaseEntry(key, oxygen::data::AssetType::kMaterial, plain.Bytes());

  const auto catalog = CookedPak { game }.Catalog();
  ASSERT_EQ(catalog.entries.size(), 1U);
  const auto& cataloged = catalog.entries.front();
  EXPECT_EQ(entry.asset_key, cataloged.asset_key);
  EXPECT_EQ(entry.asset_type, cataloged.asset_type);
  EXPECT_EQ(entry.descriptor_digest, cataloged.descriptor_digest);
  EXPECT_EQ(
    entry.transitive_resource_digest, cataloged.transitive_resource_digest);
}

} // namespace
