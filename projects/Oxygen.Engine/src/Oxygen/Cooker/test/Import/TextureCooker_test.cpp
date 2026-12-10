//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/TextureCooker.cpp

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <span>
#include <stop_token>
#include <utility>
#include <vector>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Base/Sha256.h>
#include <Oxygen/Cooker/Import/Internal/TextureCooker.h>
#include <Oxygen/Cooker/Import/Internal/bc7/Bc7Encoder.h>
#include <Oxygen/Cooker/Import/ScratchImage.h>
#include <Oxygen/Cooker/Import/TextureImportDesc.h>
#include <Oxygen/Cooker/Import/TextureImportError.h>
#include <Oxygen/Cooker/Import/TextureImportPresets.h>
#include <Oxygen/Cooker/Import/TextureImportTypes.h>
#include <Oxygen/Cooker/Import/TexturePackingPolicy.h>
#include <Oxygen/Cooker/Import/TextureSourceAssembly.h>
#include <Oxygen/Cooker/test/Support/TestImages.h>
#include <Oxygen/Core/Types/ColorSpace.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Data/HalfFloat.h>
#include <Oxygen/Data/PakFormat.h>
#include <Oxygen/Serio/ByteBuffer.h>
#include <Oxygen/Serio/ByteReader.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::ColorSpace;
using oxygen::Format;
using oxygen::TextureType;
using oxygen::content::import::Bc7Quality;
using oxygen::content::import::CookedTexturePayload;
using oxygen::content::import::CookTexture;
using oxygen::content::import::D3D12PackingPolicy;
using oxygen::content::import::HdrHandling;
using oxygen::content::import::MipFilter;
using oxygen::content::import::MipPolicy;
using oxygen::content::import::ScratchImage;
using oxygen::content::import::ScratchImageMeta;
using oxygen::content::import::SliceIndex;
using oxygen::content::import::TextureImportDesc;
using oxygen::content::import::TextureImportError;
using oxygen::content::import::TextureIntent;
using oxygen::content::import::TextureSourceSet;
using oxygen::content::import::TightPackedPolicy;

//===----------------------------------------------------------------------===//
// Test Utilities
//===----------------------------------------------------------------------===//

using oxygen::content::import::ApplyPreset;
using oxygen::content::import::TexturePreset;
using oxygen::cooker::test::MakeBmp;
using oxygen::cooker::test::MakeImage;
using oxygen::cooker::test::TexelCoord;
using oxygen::cooker::test::TexelValue;

namespace bc7 = oxygen::content::import::bc7;

//! A buffer holding a copy of `bytes`.
[[nodiscard]] auto ToBuffer(const std::span<const std::byte> bytes)
  -> oxygen::serio::ByteBuffer
{
  return oxygen::serio::ByteBuffer::CopyOf(bytes).value();
}

//! Returns the test BMP image as a span of bytes.
[[nodiscard]] auto GetTestImageBytes() -> std::span<const std::byte>
{
  static const auto kTestBmp = MakeBmp(2, 2);
  return { kTestBmp.data(), kTestBmp.size() };
}

//! A 2x2 RGBA32Float image: red and green on its top row, blue and white
//! on its bottom row.
[[nodiscard]] auto MakeFloatImage2x2() -> ScratchImage
{
  constexpr auto kTexels = std::array {
    TexelValue { 1.0F, 0.0F, 0.0F, 1.0F },
    TexelValue { 0.0F, 1.0F, 0.0F, 1.0F },
    TexelValue { 0.0F, 0.0F, 1.0F, 1.0F },
    TexelValue { 1.0F, 1.0F, 1.0F, 1.0F },
  };
  return MakeImage({ .width = 2, .height = 2, .format = Format::kRGBA32Float },
    [&](const TexelCoord at) -> TexelValue {
      return kTexels.at((static_cast<std::size_t>(at.y) * 2U) + at.x);
    });
}

//===----------------------------------------------------------------------===//
// Validation Tests
//===----------------------------------------------------------------------===//

NOLINT_TEST(
  TextureCookerColorTransferTest, ConvertsDeclaredSourceToStoredEncoding)
{
  constexpr std::array<std::uint8_t, 4> source { 128, 64, 10, 192 };
  const auto decode = [](double value) -> double {
    return value <= .04045 ? value / 12.92
                           : std::pow((value + .055) / 1.055, 2.4);
  };
  const auto encode = [](double value) -> double {
    return value <= .0031308 ? value * 12.92
                             : (1.055 * std::pow(value, 1 / 2.4)) - .055;
  };
  for (const auto source_space : { ColorSpace::kLinear, ColorSpace::kSRGB }) {
    for (const auto output : {
           Format::kRGBA32Float,
           Format::kRGBA16Float,
           Format::kRGBA8UNorm,
           Format::kRGBA8UNormSRGB,
         }) {
      SCOPED_TRACE(static_cast<int>(source_space));
      SCOPED_TRACE(static_cast<int>(output));
      auto image = ScratchImage::Create(
        { .width = 1, .height = 1, .format = Format::kRGBA8UNorm });
      std::memcpy(
        image.GetMutablePixels(0, 0).data(), source.data(), source.size());
      auto desc = TextureImportDesc {};
      desc.intent = TextureIntent::kEmissive;
      desc.source_color_space = source_space;
      desc.output_format = output;
      desc.mip_policy = MipPolicy::kNone;
      const auto cooked
        = CookTexture(std::move(image), desc, TightPackedPolicy::Instance());
      ASSERT_HAS_VALUE(cooked) << static_cast<int>(cooked.error());
      EXPECT_EQ(cooked->desc.format, output);
      const auto header_read = oxygen::serio::CopyAt<
        oxygen::data::pak::render::TexturePayloadHeader>(
        cooked->payload.Bytes());
      ASSERT_HAS_VALUE(header_read);
      const auto& header = *header_read;
      const auto data = cooked->payload.Bytes().subspan(
        header.data_offset_bytes + cooked->layouts.at(0).offset_bytes);
      for (unsigned c = 0; c < 4; ++c) {
        const double normalized = static_cast<double>(source.at(c)) / 255;
        const double linear = c < 3 && source_space == ColorSpace::kSRGB
          ? decode(normalized)
          : normalized;
        const double expected = c < 3 && output == Format::kRGBA8UNormSRGB
          ? encode(linear)
          : linear;
        double actual = 0;
        double tolerance = 2e-6;
        if (output == Format::kRGBA32Float) {
          float value = NAN;
          std::memcpy(
            &value, data.subspan(static_cast<std::size_t>(c) * 4).data(), 4);
          actual = value;
        } else if (output == Format::kRGBA16Float) {
          std::uint16_t bits = 0;
          std::memcpy(
            &bits, data.subspan(static_cast<std::size_t>(c) * 2).data(), 2);
          actual = oxygen::data::HalfFloat { bits }.ToFloat();
          tolerance = (expected * .0006) + 0x1p-24;
        } else {
          actual
            = static_cast<double>(std::to_integer<unsigned>(data[c])) / 255;
          tolerance = (.5 / 255) + 1e-6;
        }
        EXPECT_NEAR(actual, expected, tolerance) << "channel=" << c;
      }
    }
  }
}

NOLINT_TEST(TextureCookerColorTransferTest, FiltersColorMipsInLinearLight)
{
  for (const auto source_space : { ColorSpace::kLinear, ColorSpace::kSRGB }) {
    for (const std::uint8_t dark :
      { std::uint8_t { 0 }, std::uint8_t { 128 } }) {
      const std::array<std::uint8_t, 16> pixels {
        dark,
        dark,
        dark,
        64,
        255,
        255,
        255,
        64,
        dark,
        dark,
        dark,
        64,
        255,
        255,
        255,
        64,
      };
      auto image = ScratchImage::Create(
        { .width = 2, .height = 2, .format = Format::kRGBA8UNorm });
      std::memcpy(
        image.GetMutablePixels(0, 0).data(), pixels.data(), pixels.size());
      auto desc = TextureImportDesc {};
      desc.intent = TextureIntent::kEmissive;
      desc.source_color_space = source_space;
      desc.output_format = Format::kRGBA32Float;
      desc.mip_filter = MipFilter::kBox;
      const auto cooked
        = CookTexture(std::move(image), desc, TightPackedPolicy::Instance());
      ASSERT_HAS_VALUE(cooked) << static_cast<int>(cooked.error());
      ASSERT_EQ(cooked->desc.mip_levels, 2U);
      const auto header_read = oxygen::serio::CopyAt<
        oxygen::data::pak::render::TexturePayloadHeader>(
        cooked->payload.Bytes());
      ASSERT_HAS_VALUE(header_read);
      const auto& header = *header_read;
      std::array<float, 4> actual {};
      std::memcpy(actual.data(),
        cooked->payload.Bytes()
          .subspan(
            header.data_offset_bytes + cooked->layouts.at(1).offset_bytes)
          .data(),
        sizeof(actual));
      const double code = static_cast<double>(dark) / 255;
      double linear = code;
      if (source_space != ColorSpace::kLinear) {
        linear = code <= .04045 ? code / 12.92
                                : std::pow((code + .055) / 1.055, 2.4);
      }
      const double expected = .5 * (linear + 1);
      for (unsigned c = 0; c < 3; ++c) {
        EXPECT_NEAR(actual.at(c), expected, 2e-6);
      }
      EXPECT_NEAR(actual.at(3), 64.0 / 255, 1e-7);
    }
  }
}

NOLINT_TEST(
  TextureCookerColorTransferTest, DarkColorMipsQuantizeOnlyAtFinalStorage)
{
  for (const unsigned size : { 2U, 4U }) {
    auto image = ScratchImage::Create(
      { .width = size, .height = size, .format = Format::kRGBA8UNorm });
    auto pixels = image.GetMutablePixels(0, 0);
    for (unsigned pixel = 0; pixel < size * size; ++pixel) {
      for (unsigned c = 0; c < 3; ++c) {
        pixels[(pixel * 4) + c]
          = std::byte { static_cast<unsigned char>(pixel == 0 ? 1 : 0) };
      }
      pixels[(pixel * 4) + 3] = std::byte { 128 };
    }
    auto desc = TextureImportDesc {};
    desc.intent = TextureIntent::kEmissive;
    desc.source_color_space = ColorSpace::kLinear;
    desc.mip_filter = MipFilter::kBox;
    desc.output_format = Format::kRGBA8UNormSRGB;
    const auto cooked
      = CookTexture(std::move(image), desc, TightPackedPolicy::Instance());
    ASSERT_HAS_VALUE(cooked) << static_cast<int>(cooked.error());
    ASSERT_EQ(cooked->desc.mip_levels, size == 2 ? 2 : 3);
    const auto header_read
      = oxygen::serio::CopyAt<oxygen::data::pak::render::TexturePayloadHeader>(
        cooked->payload.Bytes());
    ASSERT_HAS_VALUE(header_read);
    const auto& header = *header_read;
    for (unsigned mip = 1; mip < cooked->desc.mip_levels; ++mip) {
      const double linear
        = 1.0 / (255.0 * static_cast<double>(1U << (mip * 2)));
      const auto expected
        = static_cast<unsigned>(std::floor((255.0 * 12.92 * linear) + .5));
      EXPECT_GT(expected, 0U);
      const auto width = oxygen::MipExtent(size, mip);
      const auto& layout = cooked->layouts.at(mip);
      const auto data = cooked->payload.Bytes().subspan(
        header.data_offset_bytes + layout.offset_bytes);
      for (unsigned y = 0; y < width; ++y) {
        for (unsigned x = 0; x < width; ++x) {
          const auto pixel = data.subspan(
            (static_cast<std::size_t>(y) * layout.row_pitch_bytes)
            + (static_cast<std::size_t>(x) * 4));
          for (unsigned c = 0; c < 3; ++c) {
            EXPECT_EQ(std::to_integer<unsigned>(pixel[c]),
              x == 0 && y == 0 ? expected : 0U);
          }
          EXPECT_EQ(std::to_integer<unsigned>(pixel[3]), 128U);
        }
      }
    }
  }
}

NOLINT_TEST(TextureCookerValidationTest, RejectsZeroDimensions)
{
  TextureImportDesc desc;
  desc.width = 0;
  desc.height = 64;
  desc.output_format = Format::kRGBA8UNorm;

  auto result
    = CookTexture(GetTestImageBytes(), desc, TightPackedPolicy::Instance());

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kInvalidDimensions);
}

NOLINT_TEST(TextureCookerValidationTest, RejectsDepthFor2D)
{
  TextureImportDesc desc;
  desc.width = 64;
  desc.height = 64;
  desc.depth = 4; // Invalid for 2D
  desc.texture_type = TextureType::kTexture2DArray;
  desc.output_format = Format::kRGBA8UNorm;

  auto result
    = CookTexture(GetTestImageBytes(), desc, TightPackedPolicy::Instance());

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kDepthInvalidFor2D);
}

//! A format the cooker does not produce is refused as an invalid output
//! format.
NOLINT_TEST(TextureCookerValidationTest, RefusesAFormatTheCookerDoesNotProduce)
{
  auto desc = TextureImportDesc {};
  desc.output_format = Format::kBC1UNorm;

  const auto cooked
    = CookTexture(GetTestImageBytes(), desc, TightPackedPolicy::Instance());

  ASSERT_FALSE(cooked.has_value());
  EXPECT_EQ(cooked.error(), TextureImportError::kOutputFormatInvalid);
}

//===----------------------------------------------------------------------===//
// Decode Tests
//===----------------------------------------------------------------------===//

NOLINT_TEST(TextureCookerDecodeTest, FailsOnInvalidData)
{
  std::vector<std::byte> garbage(100, std::byte { 0xAB });

  TextureImportDesc desc;
  desc.width = 64;
  desc.height = 64;
  desc.output_format = Format::kRGBA8UNorm;

  auto result = CookTexture(garbage, desc, TightPackedPolicy::Instance());

  EXPECT_FALSE(result.has_value());
  EXPECT_TRUE(oxygen::content::import::IsDecodeError(result.error()));
}

//===----------------------------------------------------------------------===//
// Basic Cooking Tests
//===----------------------------------------------------------------------===//

NOLINT_TEST(TextureCookerBasicTest, CooksMinimalBmp)
{
  TextureImportDesc desc;
  desc.source_id = "test.bmp";
  desc.width = 2;
  desc.height = 2;
  desc.texture_type = TextureType::kTexture2DArray;
  desc.output_format = Format::kRGBA8UNorm;
  desc.mip_policy = MipPolicy::kNone;

  auto result
    = CookTexture(GetTestImageBytes(), desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(result) << "Error: " << static_cast<int>(result.error());

  const auto& payload = *result;
  EXPECT_EQ(payload.desc.width, 2U);
  EXPECT_EQ(payload.desc.height, 2U);
  EXPECT_EQ(payload.desc.format, Format::kRGBA8UNorm);
  EXPECT_EQ(payload.desc.mip_levels, 1U);
  EXPECT_FALSE(payload.payload.Empty());
  EXPECT_FALSE(oxygen::base::IsAllZero(payload.payload.Sha256()));
}

NOLINT_TEST(TextureCookerBasicTest, SetsPackingPolicyId)
{
  TextureImportDesc desc;
  desc.source_id = "test.bmp";
  desc.width = 2;
  desc.height = 2;
  desc.output_format = Format::kRGBA8UNorm;
  desc.mip_policy = MipPolicy::kNone;

  auto d3d12_result
    = CookTexture(GetTestImageBytes(), desc, D3D12PackingPolicy::Instance());
  auto tight_result
    = CookTexture(GetTestImageBytes(), desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(d3d12_result);
  ASSERT_HAS_VALUE(tight_result);
  EXPECT_EQ(d3d12_result->desc.packing_policy_id, "d3d12");
  EXPECT_EQ(tight_result->desc.packing_policy_id, "tight");
}

NOLINT_TEST(TextureCookerBasicTest, ContentHashIsDeterministic)
{
  TextureImportDesc desc;
  desc.source_id = "test.bmp";
  desc.width = 2;
  desc.height = 2;
  desc.output_format = Format::kRGBA8UNorm;
  desc.mip_policy = MipPolicy::kNone;

  auto result1
    = CookTexture(GetTestImageBytes(), desc, TightPackedPolicy::Instance());
  auto result2
    = CookTexture(GetTestImageBytes(), desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(result1);
  ASSERT_HAS_VALUE(result2);
  EXPECT_EQ(result1->payload.Sha256(), result2->payload.Sha256());
}

//! The content hash is the SHA-256 of the payload bytes, which hold no hash.
NOLINT_TEST(TextureCookerBasicTest, ContentHashIsTheSha256OfThePayload)
{
  TextureImportDesc desc;
  desc.source_id = "test.bmp";
  desc.width = 2;
  desc.height = 2;
  desc.output_format = Format::kRGBA8UNorm;
  desc.mip_policy = MipPolicy::kNone;

  auto result
    = CookTexture(GetTestImageBytes(), desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->payload.Sha256(),
    oxygen::base::ComputeSha256(result->payload.Bytes()));
}

//===----------------------------------------------------------------------===//
// D3D12 vs TightPacked Layout Tests
//===----------------------------------------------------------------------===//

NOLINT_TEST(TextureCookerLayoutTest, D3D12ProducesAlignedLayout)
{
  TextureImportDesc desc;
  desc.source_id = "test.bmp";
  desc.width = 2;
  desc.height = 2;
  desc.output_format = Format::kRGBA8UNorm;
  desc.mip_policy = MipPolicy::kNone;

  auto result
    = CookTexture(GetTestImageBytes(), desc, D3D12PackingPolicy::Instance());

  ASSERT_HAS_VALUE(result);
  ASSERT_EQ(result->layouts.size(), 1U);

  // D3D12 aligns row pitch to 256
  EXPECT_EQ(result->layouts.at(0).row_pitch_bytes % 256U, 0U);
}

NOLINT_TEST(TextureCookerLayoutTest, TightPackedMinimizesSize)
{
  TextureImportDesc desc;
  desc.source_id = "test.bmp";
  desc.width = 2;
  desc.height = 2;
  desc.output_format = Format::kRGBA8UNorm;
  desc.mip_policy = MipPolicy::kNone;

  auto d3d12_result
    = CookTexture(GetTestImageBytes(), desc, D3D12PackingPolicy::Instance());
  auto tight_result
    = CookTexture(GetTestImageBytes(), desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(d3d12_result);
  ASSERT_HAS_VALUE(tight_result);

  // Tight should be smaller or equal (never larger)
  EXPECT_LE(tight_result->payload.Size(), d3d12_result->payload.Size());
}

//===----------------------------------------------------------------------===//
// Mip Generation Tests
//===----------------------------------------------------------------------===//

NOLINT_TEST(TextureCookerMipTest, GeneratesFullMipChain)
{
  TextureImportDesc desc;
  desc.source_id = "test.bmp";
  desc.width = 2;
  desc.height = 2;
  desc.output_format = Format::kRGBA8UNorm;
  desc.mip_policy = MipPolicy::kFullChain;
  desc.mip_filter = MipFilter::kBox;

  auto result
    = CookTexture(GetTestImageBytes(), desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(result) << "Error: " << static_cast<int>(result.error());

  // 2x2 image should have 2 mip levels (2x2 -> 1x1)
  EXPECT_EQ(result->desc.mip_levels, 2U);
  EXPECT_EQ(result->layouts.size(), 2U);
}

NOLINT_TEST(TextureCookerMipTest, RespectsMaxMipLevels)
{
  TextureImportDesc desc;
  desc.source_id = "test.bmp";
  desc.width = 2;
  desc.height = 2;
  desc.output_format = Format::kRGBA8UNorm;
  desc.mip_policy = MipPolicy::kMaxCount;
  desc.max_mip_levels = 1;

  auto result
    = CookTexture(GetTestImageBytes(), desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->desc.mip_levels, 1U);
}

//===----------------------------------------------------------------------===//
// BC7 Encoding Tests
//===----------------------------------------------------------------------===//

NOLINT_TEST(TextureCookerBc7Test, ProducesBc7Output)
{
  TextureImportDesc desc;
  desc.source_id = "test.bmp";
  desc.width = 2;
  desc.height = 2;
  desc.output_format = Format::kBC7UNorm;
  desc.bc7_quality = Bc7Quality::kFast;
  desc.mip_policy = MipPolicy::kNone;

  auto result
    = CookTexture(GetTestImageBytes(), desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(result) << "Error: " << static_cast<int>(result.error());

  EXPECT_EQ(result->desc.format, Format::kBC7UNorm);
  // BC7 block is 16 bytes for 4x4 pixels; 2x2 rounds up to 1 block
  EXPECT_GE(result->payload.Size(), 16U);
}

NOLINT_TEST(TextureCookerBc7Test, FailsWithoutBc7Quality)
{
  TextureImportDesc desc;
  desc.source_id = "test.bmp";
  desc.width = 2;
  desc.height = 2;
  desc.output_format = Format::kBC7UNorm;
  desc.bc7_quality = Bc7Quality::kNone; // Invalid combination
  desc.mip_policy = MipPolicy::kNone;

  auto result
    = CookTexture(GetTestImageBytes(), desc, TightPackedPolicy::Instance());

  // Should fail validation
  EXPECT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kIntentFormatMismatch);
}

//===----------------------------------------------------------------------===//
// Normal Map Tests
//===----------------------------------------------------------------------===//

NOLINT_TEST(TextureCookerNormalMapTest, CooksNormalMap)
{
  TextureImportDesc desc;
  desc.source_id = "normal.bmp";
  desc.width = 2;
  desc.height = 2;
  desc.intent = TextureIntent::kNormalTS;
  desc.source_color_space = ColorSpace::kLinear;
  desc.output_format = Format::kRGBA8UNorm;
  desc.mip_policy = MipPolicy::kNone;
  desc.renormalize_normals_in_mips = true;

  auto result
    = CookTexture(GetTestImageBytes(), desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(result) << "Error: " << static_cast<int>(result.error());

  EXPECT_EQ(result->desc.format, Format::kRGBA8UNorm);
  EXPECT_FALSE(result->payload.Empty());
}

//===----------------------------------------------------------------------===//
// Multi-Source Assembly Tests
//===----------------------------------------------------------------------===//

NOLINT_TEST(TextureCookerMultiSourceTest, AssemblesArrayLayersAndMips)
{
  TextureSourceSet sources;
  sources.AddMipLevel(0, 0, ToBuffer(MakeBmp(2, 2)), "layer0_mip0.bmp");
  sources.AddMipLevel(0, 1, ToBuffer(MakeBmp(1, 1)), "layer0_mip1.bmp");
  sources.AddMipLevel(1, 0, ToBuffer(MakeBmp(2, 2)), "layer1_mip0.bmp");
  sources.AddMipLevel(1, 1, ToBuffer(MakeBmp(1, 1)), "layer1_mip1.bmp");

  TextureImportDesc desc;
  desc.source_id = "array_layers";
  desc.texture_type = TextureType::kTexture2DArray;
  desc.output_format = Format::kRGBA8UNorm;
  desc.mip_policy = MipPolicy::kNone;

  auto result = CookTexture(sources, desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(result) << "Error: " << static_cast<int>(result.error());
  EXPECT_EQ(result->desc.array_layers, 2U);
  EXPECT_EQ(result->desc.mip_levels, 2U);
  EXPECT_EQ(result->desc.format, Format::kRGBA8UNorm);
}

NOLINT_TEST(
  TextureCookerMultiSourceTest, RejectsMismatchedDimensionsAcrossLayers)
{
  TextureSourceSet sources;
  sources.AddMipLevel(0, 0, ToBuffer(MakeBmp(2, 2)), "layer0_mip0.bmp");
  sources.AddMipLevel(1, 0, ToBuffer(MakeBmp(1, 1)), "layer1_mip0.bmp");

  TextureImportDesc desc;
  desc.source_id = "array_layers_mismatch";
  desc.texture_type = TextureType::kTexture2D;
  desc.output_format = Format::kRGBA8UNorm;
  desc.mip_policy = MipPolicy::kNone;

  auto result = CookTexture(sources, desc, TightPackedPolicy::Instance());

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kDimensionMismatch);
}

NOLINT_TEST(TextureCookerMultiSourceTest, RejectsMissingMipLevel)
{
  TextureSourceSet sources;
  sources.AddMipLevel(0, 0, ToBuffer(MakeBmp(2, 2)), "layer0_mip0.bmp");
  sources.AddMipLevel(0, 1, ToBuffer(MakeBmp(1, 1)), "layer0_mip1.bmp");
  sources.AddMipLevel(1, 0, ToBuffer(MakeBmp(2, 2)), "layer1_mip0.bmp");

  TextureImportDesc desc;
  desc.source_id = "array_layers_missing_mip";
  desc.texture_type = TextureType::kTexture2D;
  desc.output_format = Format::kRGBA8UNorm;
  desc.mip_policy = MipPolicy::kNone;

  auto result = CookTexture(sources, desc, TightPackedPolicy::Instance());

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kSubresourceMissing);
}

NOLINT_TEST(TextureCookerMultiSourceTest, RejectsDuplicateCubeFace)
{
  TextureSourceSet sources;
  for (uint16_t layer = 0; layer < 6U; ++layer) {
    sources.AddArrayLayer(layer, ToBuffer(MakeBmp(2, 2)), "face.bmp");
  }
  sources.AddArrayLayer(2, ToBuffer(MakeBmp(2, 2)), "face_again.bmp");

  TextureImportDesc desc;
  desc.source_id = "cube_duplicate_face";
  desc.texture_type = TextureType::kTextureCube;
  desc.output_format = Format::kRGBA8UNorm;
  desc.mip_policy = MipPolicy::kNone;

  auto result = CookTexture(sources, desc, TightPackedPolicy::Instance());

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kSubresourceDuplicate);
}

NOLINT_TEST(TextureCookerMultiSourceTest, StopsWhenCancelled)
{
  TextureSourceSet sources;
  sources.AddArrayLayer(0, ToBuffer(MakeBmp(2, 2)), "layer0.bmp");
  sources.AddArrayLayer(1, ToBuffer(MakeBmp(2, 2)), "layer1.bmp");
  auto stop = std::stop_source {};
  stop.request_stop();

  TextureImportDesc desc;
  desc.source_id = "cancelled_array";
  desc.texture_type = TextureType::kTexture2DArray;
  desc.output_format = Format::kRGBA8UNorm;
  desc.mip_policy = MipPolicy::kNone;
  desc.stop_token = stop.get_token();

  auto result = CookTexture(sources, desc, TightPackedPolicy::Instance());

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kCancelled);
}

//===----------------------------------------------------------------------===//
// HDR Handling Tests
//===----------------------------------------------------------------------===//

NOLINT_TEST(TextureCookerHdrTest, KeepFloatOverridesLdrOutputFormat)
{
  ScratchImage image = MakeFloatImage2x2();

  TextureImportDesc desc;
  desc.source_id = "hdr_float";
  desc.intent = TextureIntent::kHdrEnvironment;
  desc.hdr_handling = HdrHandling::kKeepFloat;
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.bake_hdr_to_ldr = false;
  desc.mip_policy = MipPolicy::kNone;

  auto result
    = CookTexture(std::move(image), desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(result) << "Error: " << static_cast<int>(result.error());
  EXPECT_EQ(result->desc.format, Format::kRGBA32Float);
}

//! Test: RGBA16Float output stores only finite values and reports changes.
NOLINT_TEST(TextureCookerHdrTest, HalfOutputClampsOutOfRangeRadiance)
{
  constexpr auto kInf = std::numeric_limits<float>::infinity();
  const std::array<float, 8> source {
    100000.0F,
    kInf,
    std::numeric_limits<float>::quiet_NaN(),
    -2.0F, // alpha
    -0.5F,
    65504.0F,
    -kInf,
    0.25F, // alpha is never radiance
  };
  const auto cook = [&](const TextureIntent intent)
    -> oxygen::Result<CookedTexturePayload, TextureImportError> {
    auto image = ScratchImage::Create(
      { .width = 2, .height = 1, .format = Format::kRGBA32Float });
    std::memcpy(
      image.GetMutablePixels(0, 0).data(), source.data(), sizeof(source));
    auto desc = TextureImportDesc {};
    desc.source_id = "hot_sky";
    desc.intent = intent;
    desc.source_color_space = ColorSpace::kLinear;
    desc.output_format = Format::kRGBA16Float;
    desc.mip_policy = MipPolicy::kNone;
    return CookTexture(std::move(image), desc, TightPackedPolicy::Instance());
  };
  const auto decode
    = [](const CookedTexturePayload& cooked) -> std::array<float, 8> {
    const auto header
      = oxygen::serio::CopyAt<oxygen::data::pak::render::TexturePayloadHeader>(
        cooked.payload.Bytes())
          .value_or(oxygen::data::pak::render::TexturePayloadHeader {});
    std::array<std::uint16_t, 8> bits {};
    std::memcpy(bits.data(),
      cooked.payload.Bytes()
        .subspan(header.data_offset_bytes + cooked.layouts.at(0).offset_bytes)
        .data(),
      sizeof(bits));
    std::array<float, 8> values {};
    for (std::size_t i = 0; i < bits.size(); ++i) {
      values.at(i) = oxygen::data::HalfFloat { bits.at(i) }.ToFloat();
    }
    return values;
  };

  const auto radiance = cook(TextureIntent::kHdrEnvironment);
  ASSERT_HAS_VALUE(radiance) << static_cast<int>(radiance.error());
  EXPECT_EQ(decode(*radiance),
    (std::array { 65504.0F, 0.0F, 0.0F, -2.0F, 0.0F, 65504.0F, 0.0F, 0.25F }));
  EXPECT_EQ(radiance->half_narrowing.overflowed, 1U);
  EXPECT_EQ(radiance->half_narrowing.non_finite, 3U);
  EXPECT_EQ(radiance->half_narrowing.negative, 1U);
  EXPECT_FLOAT_EQ(radiance->half_narrowing.peak, 100000.0F);

  // Data keeps its sign; only the range and non-finite values change.
  const auto data = cook(TextureIntent::kData);
  ASSERT_HAS_VALUE(data) << static_cast<int>(data.error());
  EXPECT_EQ(decode(*data),
    (std::array { 65504.0F, 0.0F, 0.0F, -2.0F, -0.5F, 65504.0F, 0.0F, 0.25F }));
  EXPECT_EQ(data->half_narrowing.negative, 0U);
}

//===----------------------------------------------------------------------===//
// Maximum Size Tests
//===----------------------------------------------------------------------===//

//! An RGBA8 image of `width` by `height` whose left half is white and right
//! half black, with `mips` levels (only the first filled).
[[nodiscard]] auto MakeHalvesImage(const uint32_t width, const uint32_t height,
  const uint16_t mips = 1) -> ScratchImage
{
  return MakeImage(
    {
      .width = width,
      .height = height,
      .mip_levels = mips,
      .format = Format::kRGBA8UNorm,
    },
    [width](const TexelCoord at) -> TexelValue {
      const auto value = at.x < width / 2 ? 1.0F : 0.0F;
      return { value, value, value, 1.0F };
    });
}

[[nodiscard]] auto MakeDataDesc(const MipPolicy policy, const uint32_t max_size)
  -> TextureImportDesc
{
  auto desc = TextureImportDesc {};
  desc.intent = TextureIntent::kRoughness;
  desc.source_color_space = ColorSpace::kLinear;
  desc.output_format = Format::kRGBA8UNorm;
  desc.mip_policy = policy;
  desc.max_size = max_size;
  return desc;
}

//! A texture larger than the maximum size is stored at the largest halving
//! that fits, filtered, with the mip chain of that size; a texture that fits
//! keeps its size.
NOLINT_TEST(TextureCookerMaxSizeTest, LargerTexturesAreHalvedUntilTheyFit)
{
  struct Case final {
    MipPolicy policy;
    uint32_t max_size;
    uint32_t width;
    uint32_t height;
    uint32_t mips;
  };
  for (const auto& item : {
         Case {
           .policy = MipPolicy::kNone,
           .max_size = 2,
           .width = 2,
           .height = 1,
           .mips = 1,
         },
         Case {
           .policy = MipPolicy::kFullChain,
           .max_size = 2,
           .width = 2,
           .height = 1,
           .mips = 2,
         },
         Case {
           .policy = MipPolicy::kNone,
           .max_size = 3,
           .width = 2,
           .height = 1,
           .mips = 1,
         },
         Case {
           .policy = MipPolicy::kNone,
           .max_size = 8,
           .width = 8,
           .height = 4,
           .mips = 1,
         },
         Case {
           .policy = MipPolicy::kNone,
           .max_size = 0,
           .width = 8,
           .height = 4,
           .mips = 1,
         },
       }) {
    SCOPED_TRACE(item.max_size);
    SCOPED_TRACE(static_cast<int>(item.policy));
    const auto cooked = CookTexture(MakeHalvesImage(8, 4),
      MakeDataDesc(item.policy, item.max_size), TightPackedPolicy::Instance());
    ASSERT_HAS_VALUE(cooked) << static_cast<int>(cooked.error());
    EXPECT_EQ(cooked->desc.width, item.width);
    EXPECT_EQ(cooked->desc.height, item.height);
    EXPECT_EQ(cooked->desc.mip_levels, item.mips);
  }

  // The 2x1 result filters the halves: white on the left, black on the right.
  const auto cooked = CookTexture(MakeHalvesImage(8, 4),
    MakeDataDesc(MipPolicy::kNone, 2), TightPackedPolicy::Instance());
  ASSERT_HAS_VALUE(cooked);
  const auto header_read
    = oxygen::serio::CopyAt<oxygen::data::pak::render::TexturePayloadHeader>(
      cooked->payload.Bytes());
  ASSERT_HAS_VALUE(header_read);
  const auto& header = *header_read;
  const auto data = cooked->payload.Bytes().subspan(
    header.data_offset_bytes + cooked->layouts.at(0).offset_bytes);
  EXPECT_GT(std::to_integer<int>(data[0]), 200);
  EXPECT_LT(std::to_integer<int>(data[4]), 55);
}

//! A source that carries mips keeps them from the first that fits, without
//! filtering again.
NOLINT_TEST(TextureCookerMaxSizeTest, CarriedMipsAreKeptFromTheFirstThatFits)
{
  const auto cooked = CookTexture(MakeHalvesImage(8, 4, 4),
    MakeDataDesc(MipPolicy::kNone, 4), TightPackedPolicy::Instance());
  ASSERT_HAS_VALUE(cooked) << static_cast<int>(cooked.error());
  EXPECT_EQ(cooked->desc.width, 4U);
  EXPECT_EQ(cooked->desc.height, 2U);
  EXPECT_EQ(cooked->desc.mip_levels, 3U);
}

//===----------------------------------------------------------------------===//
// Working Format, Volume and Output Format Tests
//===----------------------------------------------------------------------===//

//! Reads into `bytes` the cooked bytes of the depth slice `at` of `cooked`,
//! rows at the layout's pitch.
auto ReadSlice(const CookedTexturePayload& cooked, const SliceIndex& at,
  std::span<const std::byte>& bytes) -> void
{
  const auto header
    = oxygen::serio::CopyAt<oxygen::data::pak::render::TexturePayloadHeader>(
      cooked.payload.Bytes());
  ASSERT_HAS_VALUE(header);
  const auto index
    = (static_cast<std::size_t>(at.array_layer) * cooked.desc.mip_levels)
    + at.mip_level;
  ASSERT_LT(index, cooked.layouts.size());
  const auto& layout = cooked.layouts.at(index);
  const auto depth = oxygen::MipExtent(cooked.desc.depth, at.mip_level);
  ASSERT_LT(at.slice, depth);
  const auto slice_bytes = layout.size_bytes / depth;
  bytes = cooked.payload.Bytes().subspan(
    header->data_offset_bytes + layout.offset_bytes + (at.slice * slice_bytes),
    slice_bytes);
}

//! The first byte of the depth slice `at` of `cooked`.
auto ExpectFirstByte(const CookedTexturePayload& cooked, const SliceIndex& at,
  const unsigned expected) -> void
{
  auto bytes = std::span<const std::byte> {};
  ASSERT_NO_FATAL_FAILURE(ReadSlice(cooked, at, bytes));
  EXPECT_EQ(std::to_integer<unsigned>(bytes[0]), expected);
}

//! A desc for linear data, stored as `output` without compression.
[[nodiscard]] auto MakeLinearDesc(const Format output) -> TextureImportDesc
{
  auto desc = TextureImportDesc {};
  desc.intent = TextureIntent::kData;
  desc.source_color_space = ColorSpace::kLinear;
  desc.output_format = output;
  desc.mip_filter = MipFilter::kBox;
  return desc;
}

//! A volume cooks every depth slice of every mip, and its mips halve its
//! depth, each slice the average of the two above it.
NOLINT_TEST(TextureCookerVolumeTest, CooksEverySliceOfEveryMip)
{
  auto volume = MakeImage(
    {
      .texture_type = TextureType::kTexture3D,
      .width = 2,
      .height = 2,
      .depth = 4,
      .format = Format::kRGBA8UNorm,
    },
    [](const TexelCoord at) -> TexelValue {
      const auto value = static_cast<float>(at.z * 64U) / 255.0F;
      return { value, value, value, 1.0F };
    });
  auto desc = MakeLinearDesc(Format::kRGBA8UNorm);
  desc.texture_type = TextureType::kTexture3D;

  const auto cooked
    = CookTexture(std::move(volume), desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(cooked) << static_cast<int>(cooked.error());
  EXPECT_EQ(cooked->desc.texture_type, TextureType::kTexture3D);
  EXPECT_EQ(cooked->desc.depth, 4U);
  ASSERT_EQ(cooked->desc.mip_levels, 3U);
  GCHECK_F(ExpectFirstByte(*cooked, { .mip_level = 0, .slice = 3 }, 192U));
  // (0 + 64) / 2
  GCHECK_F(ExpectFirstByte(*cooked, { .mip_level = 1, .slice = 0 }, 32U));
  // (128 + 192) / 2
  GCHECK_F(ExpectFirstByte(*cooked, { .mip_level = 1, .slice = 1 }, 160U));
  // (32 + 160) / 2
  GCHECK_F(ExpectFirstByte(*cooked, { .mip_level = 2, .slice = 0 }, 96U));
}

//! A grey decode is expanded to RGBA before processing: a grey normal map
//! has its green flipped in a full texel, not in the bytes of its neighbours.
NOLINT_TEST(TextureCookerWorkingFormatTest, GreyImageIsExpandedBeforeProcessing)
{
  auto grey = MakeImage({ .width = 2, .height = 2, .format = Format::kR8UNorm },
    [](TexelCoord) -> TexelValue { return { 64.0F / 255.0F }; });
  auto desc = MakeLinearDesc(Format::kRGBA8UNorm);
  desc.intent = TextureIntent::kNormalTS;
  desc.flip_normal_green = true;
  desc.mip_policy = MipPolicy::kNone;

  const auto cooked
    = CookTexture(std::move(grey), desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(cooked) << static_cast<int>(cooked.error());
  auto bytes = std::span<const std::byte> {};
  ASSERT_NO_FATAL_FAILURE(ReadSlice(*cooked, {}, bytes));
  const auto texel = bytes.subspan(12, 4); // (1, 1)
  EXPECT_EQ(std::to_integer<unsigned>(texel[0]), 64U);
  EXPECT_EQ(std::to_integer<unsigned>(texel[1]), 191U); // 255 - 64
  EXPECT_EQ(std::to_integer<unsigned>(texel[2]), 64U);
  EXPECT_EQ(std::to_integer<unsigned>(texel[3]), 255U);
}

//! A decoded format the cook stages cannot process is refused as such.
NOLINT_TEST(TextureCookerWorkingFormatTest, OtherFormatsAreUnsupported)
{
  auto half = ScratchImage::Create(
    { .width = 1, .height = 1, .format = Format::kRGBA16Float });
  ASSERT_TRUE(half.IsValid());

  const auto cooked = CookTexture(std::move(half),
    MakeLinearDesc(Format::kRGBA16Float), TightPackedPolicy::Instance());

  ASSERT_FALSE(cooked.has_value());
  EXPECT_EQ(cooked.error(), TextureImportError::kUnsupportedFormat);
}

//! The height map preset stores R16UNorm: red at 16 bits.
NOLINT_TEST(TextureCookerOutputTest, HeightMapPresetCooksToR16)
{
  auto height
    = MakeImage({ .width = 2, .height = 1, .format = Format::kRGBA8UNorm },
      [](const TexelCoord at) -> TexelValue {
        const auto value = at.x == 0U ? 0.0F : 128.0F / 255.0F;
        return { value, 1.0F, 1.0F, 1.0F };
      });
  auto desc = TextureImportDesc {};
  ApplyPreset(desc, TexturePreset::kHeightMap);
  desc.mip_policy = MipPolicy::kNone;

  const auto cooked
    = CookTexture(std::move(height), desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(cooked) << static_cast<int>(cooked.error());
  EXPECT_EQ(cooked->desc.format, Format::kR16UNorm);
  auto bytes = std::span<const std::byte> {};
  ASSERT_NO_FATAL_FAILURE(ReadSlice(*cooked, {}, bytes));
  ASSERT_GE(bytes.size(), sizeof(uint16_t) * 2);
  auto stored = std::array<uint16_t, 2> {};
  std::memcpy(stored.data(), bytes.data(), sizeof(stored));
  EXPECT_EQ(stored, (std::array<uint16_t, 2> { 0, 128U * 257U }));
}

//! An 8-bit colour texture reduced to its maximum size is filtered in float
//! but is not HDR: it is not tone-mapped, so a uniform grey keeps its value.
NOLINT_TEST(TextureCookerMaxSizeTest, ReducedLdrColourIsNotToneMapped)
{
  constexpr auto kGrey = 128.0F / 255.0F;
  auto albedo
    = MakeImage({ .width = 4, .height = 4, .format = Format::kRGBA8UNorm },
      [](TexelCoord) -> TexelValue { return { kGrey, kGrey, kGrey, 1.0F }; });
  auto desc = TextureImportDesc {};
  desc.intent = TextureIntent::kAlbedo;
  desc.source_color_space = ColorSpace::kSRGB;
  desc.output_format = Format::kRGBA8UNormSRGB;
  desc.hdr_handling = HdrHandling::kTonemapAuto;
  desc.mip_policy = MipPolicy::kNone;
  desc.max_size = 2;

  const auto cooked
    = CookTexture(std::move(albedo), desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(cooked) << static_cast<int>(cooked.error());
  EXPECT_EQ(cooked->desc.width, 2U);
  auto bytes = std::span<const std::byte> {};
  ASSERT_NO_FATAL_FAILURE(ReadSlice(*cooked, {}, bytes));
  ASSERT_GE(bytes.size(), 4U);
  EXPECT_NEAR(std::to_integer<int>(bytes[0]), 128, 1);
  EXPECT_EQ(std::to_integer<int>(bytes[3]), 255);
}

//! A 16-bit source cooked to a 16-bit format keeps the values 8 bits drop.
NOLINT_TEST(TextureCookerOutputTest, SixteenBitSourceKeepsItsPrecision)
{
  // 0x1234 of 65535: no 8-bit value is within half a 16-bit step of it.
  constexpr auto kFine = 4660.0F / 65535.0F;
  for (const auto output : { Format::kR16UNorm, Format::kRGBA16UNorm }) {
    auto source
      = MakeImage({ .width = 1, .height = 1, .format = Format::kRGBA16UNorm },
        [](TexelCoord) -> TexelValue { return { kFine, kFine, kFine, 1.0F }; });
    auto desc = MakeLinearDesc(output);
    desc.mip_policy = MipPolicy::kNone;

    const auto cooked
      = CookTexture(std::move(source), desc, TightPackedPolicy::Instance());

    ASSERT_HAS_VALUE(cooked) << static_cast<int>(cooked.error());
    EXPECT_EQ(cooked->desc.format, output);
    auto bytes = std::span<const std::byte> {};
    ASSERT_NO_FATAL_FAILURE(ReadSlice(*cooked, {}, bytes));
    ASSERT_GE(bytes.size(), sizeof(uint16_t));
    auto red = uint16_t { 0 };
    std::memcpy(&red, bytes.data(), sizeof(red));
    EXPECT_EQ(red, 0x1234U) << to_string(output);
  }
}

//! A 16-bit source is not HDR: an 8-bit output under kError cooks it as it
//! is, neither refused nor tone-mapped.
NOLINT_TEST(TextureCookerHdrTest, SixteenBitSourceIsNotHdr)
{
  auto source
    = MakeImage({ .width = 1, .height = 1, .format = Format::kRGBA16UNorm },
      [](TexelCoord) -> TexelValue { return { 0.5F, 0.25F, 1.0F, 1.0F }; });
  auto desc = MakeLinearDesc(Format::kRGBA8UNorm);
  desc.hdr_handling = HdrHandling::kError;
  desc.bake_hdr_to_ldr = false;
  desc.mip_policy = MipPolicy::kNone;

  const auto cooked
    = CookTexture(std::move(source), desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(cooked) << static_cast<int>(cooked.error());
  EXPECT_EQ(cooked->desc.format, Format::kRGBA8UNorm);
  auto bytes = std::span<const std::byte> {};
  ASSERT_NO_FATAL_FAILURE(ReadSlice(*cooked, {}, bytes));
  ASSERT_GE(bytes.size(), 4U);
  EXPECT_EQ(std::to_integer<unsigned>(bytes[0]), 128U);
  EXPECT_EQ(std::to_integer<unsigned>(bytes[1]), 64U);
  EXPECT_EQ(std::to_integer<unsigned>(bytes[2]), 255U);
}

//! BC7 weighs channels perceptually for sRGB colour only; linear data weighs
//! every channel alike.
NOLINT_TEST(TextureCookerBc7Test, WeighsChannelsPerceptuallyOnlyForSrgb)
{
  // Sixteen unrelated colours: no endpoint pair fits them all, so the encoder
  // trades error between channels, which is what the weights decide. A smooth
  // gradient fits exactly either way.
  const auto noise = [](const TexelCoord at) -> TexelValue {
    auto state = (at.y * 4U) + at.x + 1U;
    const auto next = [&state] -> float {
      state = (state * 1103515245U) + 12345U;
      return static_cast<float>((state >> 16U) & 0xFFU) / 255.0F;
    };
    const auto r = next();
    const auto g = next();
    const auto b = next();
    return { r, g, b, 1.0F };
  };
  const auto meta = ScratchImageMeta {
    .width = 4,
    .height = 4,
    .format = Format::kRGBA8UNorm,
  };
  const auto encoded = [&](const bool perceptual) -> std::vector<std::byte> {
    auto params = bc7::Bc7EncoderParams::FromQuality(Bc7Quality::kFast);
    params.perceptual = perceptual;
    const auto image = bc7::EncodeTexture(MakeImage(meta, noise), params);
    const auto bytes = image.GetImage(0, 0).pixels;
    return { bytes.begin(), bytes.end() };
  };
  struct Storage final {
    Format output;
    ColorSpace space;
  };
  const auto cook
    = [&](const Storage& storage, std::vector<std::byte>& cooked) -> void {
    const auto space = storage.space;
    auto desc = MakeLinearDesc(storage.output);
    desc.source_color_space = space;
    if (space == ColorSpace::kSRGB) {
      desc.intent = TextureIntent::kAlbedo;
    }
    desc.bc7_quality = Bc7Quality::kFast;
    desc.mip_policy = MipPolicy::kNone;
    const auto result = CookTexture(
      MakeImage(meta, noise), desc, TightPackedPolicy::Instance());
    ASSERT_HAS_VALUE(result) << static_cast<int>(result.error());
    auto bytes = std::span<const std::byte> {};
    ASSERT_NO_FATAL_FAILURE(ReadSlice(*result, {}, bytes));
    cooked.assign(bytes.begin(), bytes.end());
  };

  auto linear = std::vector<std::byte> {};
  auto srgb = std::vector<std::byte> {};
  TRACE_GCHECK_F(
    cook({ Format::kBC7UNorm, ColorSpace::kLinear }, linear), "linear BC7");
  TRACE_GCHECK_F(
    cook({ Format::kBC7UNormSRGB, ColorSpace::kSRGB }, srgb), "sRGB BC7");

  EXPECT_EQ(linear, encoded(false));
  EXPECT_EQ(srgb, encoded(true));
  EXPECT_NE(encoded(false), encoded(true));
}

} // namespace
