//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "AssetLoader_test.h"

#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Cooker/testing/LooseCookedRoot.h>
#include <Oxygen/Cooker/testing/Materialize.h>
#include <Oxygen/Cooker/testing/Seeds.h>
#include <Oxygen/Core/Meta/Data/ResourceIndex.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/LooseCookedIndexFormat.h>
#include <Oxygen/Data/PakFormat_core.h>
#include <Oxygen/Data/ResourceDescriptor.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::content::testing {
namespace {

  constexpr auto kMeterPath
    = std::string_view { "/Content/Textures/Meter.otex" };
  constexpr auto kMeterFile = std::string_view { "Textures/Meter.otex" };

  struct SourceRecipe {
    std::uint8_t identity {};
    std::uint32_t width {};
  };

  //! Writes a root with one texture recorded under `kMeterPath`.
  auto WriteSource(const std::filesystem::path& root, const SourceRecipe recipe)
    -> void
  {
    auto descriptor = cooker::testing::LooseCookedRoot::OnePixelTexture();
    descriptor.width = recipe.width;
    auto source
      = cooker::testing::LooseCookedRoot { "Content", recipe.identity };
    source.DescribeTexture(kMeterFile,
      source.AddTexture(cooker::testing::SeedBytes(1U), descriptor));
    cooker::testing::Materialize(source.Files(), root);
  }

  //! Runtime key of texture 1 in the mounted source opened from `root`.
  auto TextureKeyIn(IAssetLoader& loader, const std::filesystem::path& root)
    -> std::optional<ResourceKey>
  {
    for (const auto& source : loader.EnumerateMountedSources()) {
      if (std::filesystem::equivalent(source.source_path, root)) {
        return loader.MakeTextureResourceKey(
          source.source_key, data::pak::core::ResourceIndexT { 1U });
      }
    }
    return std::nullopt;
  }

  //! The newest mount recording a texture path wins, as it does for assets.
  NOLINT_TEST_F(AssetLoaderBasicTest, TexturePathResolvesInTheNewestMount)
  {
    // Arrange
    const auto first = TempDir() / "first";
    const auto second = TempDir() / "second";
    WriteSource(first, { .identity = 31U, .width = 1U });
    WriteSource(second, { .identity = 32U, .width = 2U });

    // Act
    asset_loader_->AddLooseCookedRoot(first);
    asset_loader_->AddLooseCookedRoot(second);
    const auto second_wins
      = asset_loader_->ResolveTextureResourceKey(kMeterPath);
    const auto expected_second = TextureKeyIn(*asset_loader_, second);
    asset_loader_->ClearMounts();
    asset_loader_->AddLooseCookedRoot(second);
    asset_loader_->AddLooseCookedRoot(first);
    const auto first_wins
      = asset_loader_->ResolveTextureResourceKey(kMeterPath);
    const auto expected_first = TextureKeyIn(*asset_loader_, first);

    // Assert
    ASSERT_TRUE(expected_second.has_value());
    ASSERT_TRUE(expected_first.has_value());
    EXPECT_EQ(second_wins, expected_second);
    EXPECT_EQ(first_wins, expected_first);
    EXPECT_FALSE(asset_loader_->ResolveTextureResourceKey(
      "/Content/Textures/Missing.otex"));
  }

  NOLINT_TEST_F(AssetLoaderBasicTest, TexturePathMustBeCanonical)
  {
    EXPECT_THROW(static_cast<void>(asset_loader_->ResolveTextureResourceKey(
                   "Content/Textures/Meter.otex")),
      std::invalid_argument);
  }

  //! A recorded descriptor that disagrees with its table, or that cannot be
  //! read, is an error rather than an absent texture.
  NOLINT_TEST_F(AssetLoaderBasicTest, TexturePathRejectsInvalidDescriptors)
  {
    using data::CookedDefect;
    using data::pak::core::ResourceIndexT;
    struct Case final {
      std::string_view name;
      std::vector<std::byte> descriptor;
      CookedDefect defect;
    };

    // Arrange
    auto textures = cooker::testing::LooseCookedRoot { "Content" };
    const auto row = textures.AddTexture(cooker::testing::SeedBytes(1U));
    const auto recorded = textures.TextureRow(row);
    const auto encode
      = [](const ResourceIndexT index,
          const data::pak::core::TextureResourceDesc& descriptor)
      -> std::vector<std::byte> {
      return data::EncodeTextureResourceDescriptor(
        { .index = index, .descriptor = descriptor });
    };
    auto stale = recorded;
    stale.width = 2U;
    auto foreign = encode(row, recorded);
    foreign.front() ^= std::byte { 0xFFU };
    const auto cases = std::vector<Case> {
      {
        .name = "stale",
        .descriptor = encode(row, stale),
        .defect = CookedDefect::kInconsistent,
      },
      {
        .name = "reserved_row",
        .descriptor = encode(ResourceIndexT { 0U }, recorded),
        .defect = CookedDefect::kOutOfBounds,
      },
      {
        .name = "row_past_the_table",
        .descriptor = encode(ResourceIndexT { 99U }, recorded),
        .defect = CookedDefect::kOutOfBounds,
      },
      {
        .name = "foreign",
        .descriptor = foreign,
        .defect = CookedDefect::kWrongMagic,
      },
    };

    for (const auto& test : cases) {
      SCOPED_TRACE(test.name);
      auto source = textures;
      source.AddFile(data::loose_cooked::FileKind::kTextureDescriptor,
        std::string(kMeterFile), test.descriptor, std::string(kMeterPath));
      const auto root = TempDir() / test.name;
      cooker::testing::Materialize(source.Files(), root);
      asset_loader_->ClearMounts();
      asset_loader_->AddLooseCookedRoot(root);

      // Act / Assert
      try {
        static_cast<void>(asset_loader_->ResolveTextureResourceKey(kMeterPath));
        ADD_FAILURE() << "the descriptor resolved";
      } catch (const data::CookedFormatError& error) {
        EXPECT_EQ(error.Defect(), test.defect);
      }
    }
  }

} // namespace

//! A refreshed source gets a fresh runtime key for the same texture path.
NOLINT_TEST_F(AssetLoaderBasicTest,
  TextureSourceIdentityRebindsToFreshRuntimeKeyAfterRefresh)
{
  const auto root = TempDir() / "source";
  WriteSource(root, { .identity = 1U, .width = 1U });
  asset_loader_->AddLooseCookedRoot(root);
  const auto source = asset_loader_->EnumerateMountedSources().front();
  const auto key = asset_loader_->MakeTextureResourceKey(
    source.source_key, data::pak::core::ResourceIndexT { 1U });
  ASSERT_TRUE(key);
  EXPECT_EQ(key, asset_loader_->ResolveTextureResourceKey(kMeterPath));
  EXPECT_FALSE(asset_loader_->MakeTextureResourceKey(
    source.source_key, data::pak::core::ResourceIndexT { 0U }));
  EXPECT_FALSE(asset_loader_->MakeTextureResourceKey(
    source.source_key, data::pak::core::ResourceIndexT { 2U }));
  asset_loader_->AddLooseCookedRoot(root);
  const auto refreshed = asset_loader_->MakeTextureResourceKey(
    source.source_key, data::pak::core::ResourceIndexT { 1U });
  ASSERT_TRUE(refreshed);
  EXPECT_NE(key, refreshed);
  EXPECT_EQ(refreshed, asset_loader_->ResolveTextureResourceKey(kMeterPath));
  asset_loader_->ClearMounts();
  EXPECT_FALSE(asset_loader_->MakeTextureResourceKey(
    source.source_key, data::pak::core::ResourceIndexT { 1U }));
}

} // namespace oxygen::content::testing
