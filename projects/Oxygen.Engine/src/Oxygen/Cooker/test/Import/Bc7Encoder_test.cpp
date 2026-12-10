//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/bc7/Bc7Encoder.cpp

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include <Oxygen/Cooker/Import/Internal/bc7/Bc7Encoder.h>
#include <Oxygen/Cooker/Import/ScratchImage.h>
#include <Oxygen/Cooker/Import/TextureImportTypes.h>
#include <Oxygen/Cooker/test/Support/TestImages.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::Format;
using oxygen::TextureType;
using oxygen::content::import::Bc7Quality;
using oxygen::content::import::ScratchImage;
using oxygen::cooker::test::MakeImage;
using oxygen::cooker::test::TexelCoord;
using oxygen::cooker::test::TexelValue;
namespace bc7 = oxygen::content::import::bc7;

//===----------------------------------------------------------------------===//
// BC7 Encoder Parameters Tests
//===----------------------------------------------------------------------===//

NOLINT_TEST(Bc7EncoderParamsTest, FastHasExpectedValues)
{
  const auto params = bc7::Bc7EncoderParams::Fast();

  EXPECT_EQ(params.max_partitions, 16U);
  EXPECT_EQ(params.uber_level, 0U);
  EXPECT_FALSE(params.try_least_squares);
}

NOLINT_TEST(Bc7EncoderParamsTest, DefaultHasBalancedValues)
{
  const auto params = bc7::Bc7EncoderParams::Default();

  EXPECT_EQ(params.max_partitions, 64U);
  EXPECT_EQ(params.uber_level, 1U);
  EXPECT_TRUE(params.try_least_squares);
}

NOLINT_TEST(Bc7EncoderParamsTest, HighHasQualityValues)
{
  const auto params = bc7::Bc7EncoderParams::High();

  EXPECT_EQ(params.max_partitions, 64U);
  EXPECT_EQ(params.uber_level, 4U);
  EXPECT_TRUE(params.try_least_squares);
  EXPECT_FALSE(params.use_partition_filterbank);
}

NOLINT_TEST(Bc7EncoderParamsTest, FromQualityMapsCorrectly)
{
  EXPECT_EQ(
    bc7::Bc7EncoderParams::FromQuality(Bc7Quality::kFast).max_partitions,
    bc7::Bc7EncoderParams::Fast().max_partitions);
  EXPECT_EQ(bc7::Bc7EncoderParams::FromQuality(Bc7Quality::kDefault).uber_level,
    bc7::Bc7EncoderParams::Default().uber_level);
  EXPECT_EQ(bc7::Bc7EncoderParams::FromQuality(Bc7Quality::kHigh).uber_level,
    bc7::Bc7EncoderParams::High().uber_level);
}

//===----------------------------------------------------------------------===//
// BC7 Single Block Encoding Tests
//===----------------------------------------------------------------------===//

class Bc7EncodeBlockTest : public ::testing::Test {
protected:
  void SetUp() override { bc7::InitializeEncoder(); }
};

NOLINT_TEST_F(Bc7EncodeBlockTest, EncodeBlockProducesOutput)
{
  // Solid red 4x4 block
  std::array<std::byte, 64> pixels {};
  for (size_t i = 0; i < 16; ++i) {
    const size_t offset = i * 4;
    pixels.at(offset + 0) = std::byte { 255 }; // R
    pixels.at(offset + 1) = std::byte { 0 }; // G
    pixels.at(offset + 2) = std::byte { 0 }; // B
    pixels.at(offset + 3) = std::byte { 255 }; // A
  }

  std::array<std::byte, bc7::kBc7BlockSizeBytes> output {};
  const auto params = bc7::Bc7EncoderParams::Fast();

  const bool has_alpha = bc7::EncodeBlock(pixels, output, params);

  EXPECT_FALSE(has_alpha); // All alpha = 255

  // Check output is non-zero
  bool all_zero = true;
  for (const auto& byte : output) {
    if (byte != std::byte { 0 }) {
      all_zero = false;
      break;
    }
  }
  EXPECT_FALSE(all_zero);
}

NOLINT_TEST_F(Bc7EncodeBlockTest, EncodeBlockDetectsAlpha)
{
  // Block with partial transparency
  std::array<std::byte, 64> pixels {};
  for (size_t i = 0; i < 16; ++i) {
    const size_t offset = i * 4;
    pixels.at(offset + 0) = std::byte { 128 };
    pixels.at(offset + 1) = std::byte { 128 };
    pixels.at(offset + 2) = std::byte { 128 };
    pixels.at(offset + 3) = std::byte { 128 }; // 50% alpha
  }

  std::array<std::byte, bc7::kBc7BlockSizeBytes> output {};
  const auto params = bc7::Bc7EncoderParams::Fast();

  const bool has_alpha = bc7::EncodeBlock(pixels, output, params);

  EXPECT_TRUE(has_alpha);
}

//===----------------------------------------------------------------------===//
// BC7 Surface Encoding Tests
//===----------------------------------------------------------------------===//

class Bc7EncodeSurfaceTest : public ::testing::Test {
protected:
  void SetUp() override { bc7::InitializeEncoder(); }
};

NOLINT_TEST_F(Bc7EncodeSurfaceTest, EncodeSurface4x4ProducesValidOutput)
{
  // Create a 4x4 RGBA8 image
  std::vector<std::byte> pixels(std::size_t { 4 } * 4 * 4);
  for (size_t i = 0; i < pixels.size(); i += 4) {
    pixels.at(i + 0) = std::byte { 200 }; // R
    pixels.at(i + 1) = std::byte { 100 }; // G
    pixels.at(i + 2) = std::byte { 50 }; // B
    pixels.at(i + 3) = std::byte { 255 }; // A
  }

  auto source = ScratchImage::CreateFromData(
    4, 4, Format::kRGBA8UNorm, 16, std::move(pixels));
  ASSERT_TRUE(source.IsValid());

  const auto source_view = source.GetImage(0, 0);
  const auto params = bc7::Bc7EncoderParams::Fast();

  auto result = bc7::EncodeSurface(source_view, params);

  ASSERT_TRUE(result.IsValid());
  EXPECT_EQ(result.Meta().width, 4U);
  EXPECT_EQ(result.Meta().height, 4U);
  EXPECT_EQ(result.Meta().format, Format::kBC7UNorm);
  EXPECT_EQ(result.GetTotalSizeBytes(), bc7::kBc7BlockSizeBytes);
}

NOLINT_TEST_F(Bc7EncodeSurfaceTest, EncodeSurfaceNonMultiple4HandlesEdges)
{
  // Create a 5x5 RGBA8 image
  std::vector<std::byte> pixels(std::size_t { 5 } * 5 * 4);
  for (size_t i = 0; i < pixels.size(); i += 4) {
    pixels.at(i + 0) = std::byte { 128 };
    pixels.at(i + 1) = std::byte { 128 };
    pixels.at(i + 2) = std::byte { 128 };
    pixels.at(i + 3) = std::byte { 255 };
  }

  auto source = ScratchImage::CreateFromData(
    5, 5, Format::kRGBA8UNorm, 20, std::move(pixels));
  ASSERT_TRUE(source.IsValid());

  const auto source_view = source.GetImage(0, 0);
  const auto params = bc7::Bc7EncoderParams::Fast();

  auto result = bc7::EncodeSurface(source_view, params);

  ASSERT_TRUE(result.IsValid());
  EXPECT_EQ(result.Meta().width, 5U);
  EXPECT_EQ(result.Meta().height, 5U);
  EXPECT_EQ(result.Meta().format, Format::kBC7UNorm);

  // 5x5 requires 2x2 blocks = 4 blocks * 16 bytes = 64 bytes
  EXPECT_EQ(result.GetTotalSizeBytes(), 64U);
}

NOLINT_TEST_F(Bc7EncodeSurfaceTest, EncodeSurfaceInvalidFormatReturnsEmpty)
{
  // Create a float image (wrong format)
  std::vector<std::byte> pixels(std::size_t { 4 } * 4 * 16); // RGBA32Float
  auto source = ScratchImage::CreateFromData(
    4, 4, Format::kRGBA32Float, 64, std::move(pixels));
  ASSERT_TRUE(source.IsValid());

  const auto source_view = source.GetImage(0, 0);
  const auto params = bc7::Bc7EncoderParams::Fast();

  auto result = bc7::EncodeSurface(source_view, params);

  EXPECT_FALSE(result.IsValid());
}

//===----------------------------------------------------------------------===//
// BC7 Full Texture Encoding Tests
//===----------------------------------------------------------------------===//

class Bc7EncodeTextureTest : public ::testing::Test {
protected:
  void SetUp() override { bc7::InitializeEncoder(); }
};

NOLINT_TEST_F(Bc7EncodeTextureTest, EncodeTextureSingleMipSucceeds)
{
  std::vector<std::byte> pixels(std::size_t { 8 } * 8 * 4);
  for (auto& byte : pixels) {
    byte = std::byte { 128 };
  }

  auto source = ScratchImage::CreateFromData(
    8, 8, Format::kRGBA8UNorm, 32, std::move(pixels));
  ASSERT_TRUE(source.IsValid());

  auto result = bc7::EncodeTexture(source, bc7::Bc7EncoderParams::Fast());

  ASSERT_TRUE(result.IsValid());
  EXPECT_EQ(result.Meta().width, 8U);
  EXPECT_EQ(result.Meta().height, 8U);
  EXPECT_EQ(result.Meta().format, Format::kBC7UNorm);
  EXPECT_EQ(result.Meta().mip_levels, 1U);
}

//! Every depth slice of a volume is encoded, each as its own surface.
NOLINT_TEST_F(Bc7EncodeTextureTest, EncodeTextureEncodesEverySliceOfAVolume)
{
  const auto shade = [](const uint32_t z) -> TexelValue {
    return z == 0U ? TexelValue { 1.0F, 0.0F, 0.0F, 1.0F }
                   : TexelValue { 0.0F, 0.0F, 1.0F, 1.0F };
  };
  const auto volume = MakeImage(
    {
      .texture_type = TextureType::kTexture3D,
      .width = 4,
      .height = 4,
      .depth = 2,
      .format = Format::kRGBA8UNorm,
    },
    [&](const TexelCoord at) -> TexelValue { return shade(at.z); });
  const auto params = bc7::Bc7EncoderParams::Fast();

  const auto result = bc7::EncodeTexture(volume, params);

  ASSERT_TRUE(result.IsValid());
  EXPECT_EQ(result.Meta().depth, 2U);
  for (const uint32_t z : { 0U, 1U }) {
    const auto surface = bc7::EncodeSurface(
      volume.GetSlice({ .array_layer = 0, .mip_level = 0, .slice = z }),
      params);
    ASSERT_TRUE(surface.IsValid());
    const auto expected = surface.GetImage(0, 0).pixels;
    const auto actual
      = result.GetSlice({ .array_layer = 0, .mip_level = 0, .slice = z })
          .pixels;
    EXPECT_TRUE(std::ranges::equal(actual, expected)) << "slice " << z;
  }
}

NOLINT_TEST_F(Bc7EncodeTextureTest, EncodeTextureQualityPresetWorks)
{
  std::vector<std::byte> pixels(std::size_t { 4 } * 4 * 4);
  for (auto& byte : pixels) {
    byte = std::byte { 200 };
  }

  auto source = ScratchImage::CreateFromData(
    4, 4, Format::kRGBA8UNorm, 16, std::move(pixels));
  ASSERT_TRUE(source.IsValid());

  auto result = bc7::EncodeTexture(source, Bc7Quality::kDefault);

  ASSERT_TRUE(result.IsValid());
  EXPECT_EQ(result.Meta().format, Format::kBC7UNorm);
}

NOLINT_TEST_F(Bc7EncodeTextureTest, EncodeTextureQualityNoneReturnsEmpty)
{
  std::vector<std::byte> pixels(std::size_t { 4 } * 4 * 4, std::byte { 128 });
  auto source = ScratchImage::CreateFromData(
    4, 4, Format::kRGBA8UNorm, 16, std::move(pixels));
  ASSERT_TRUE(source.IsValid());

  auto result = bc7::EncodeTexture(source, Bc7Quality::kNone);

  EXPECT_FALSE(result.IsValid());
}

} // namespace
