//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/ImageProcessing.cpp

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#include <Oxygen/Cooker/Import/Internal/ImageProcessing.h>
#include <Oxygen/Cooker/Import/ScratchImage.h>
#include <Oxygen/Cooker/Import/TextureImportTypes.h>
#include <Oxygen/Cooker/test/Support/TestImages.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::Format;
using oxygen::TextureType;
using oxygen::content::import::CoverageMapping;
using oxygen::content::import::MipFilter;
using oxygen::content::import::ScratchImage;
using oxygen::content::import::ScratchImageMeta;
using oxygen::content::import::TextureChannel;
using oxygen::cooker::test::MakeImage;
using oxygen::cooker::test::TexelAt;
using oxygen::cooker::test::TexelCoord;
using oxygen::cooker::test::TexelPosition;
using oxygen::cooker::test::TexelValue;

namespace color = oxygen::content::import::image::color;
namespace hdr = oxygen::content::import::image::hdr;
namespace mip = oxygen::content::import::image::mip;
namespace content = oxygen::content::import::image::content;
namespace format = oxygen::content::import::image::format;

//! The extent of a test image; `depth` beyond 1 for a volume.
struct Extent final {
  uint32_t width = 0;
  uint32_t height = 0;
  uint16_t depth = 1;
};

//===----------------------------------------------------------------------===//
// Color Space Conversion Tests
//===----------------------------------------------------------------------===//

NOLINT_TEST(ColorSpaceConversionTest, SrgbToLinearConvertsKnownValues)
{
  // Black stays black
  EXPECT_NEAR(color::SrgbToLinear(0.0F), 0.0F, 1e-6F);

  // White stays white
  EXPECT_NEAR(color::SrgbToLinear(1.0F), 1.0F, 1e-6F);

  // Mid-gray (sRGB 0.5 -> linear ~0.214)
  EXPECT_NEAR(color::SrgbToLinear(0.5F), 0.214F, 0.01F);

  // Low values use linear portion
  EXPECT_NEAR(color::SrgbToLinear(0.04045F), 0.04045F / 12.92F, 1e-6F);
}

NOLINT_TEST(ColorSpaceConversionTest, LinearToSrgbConvertsKnownValues)
{
  // Black stays black
  EXPECT_NEAR(color::LinearToSrgb(0.0F), 0.0F, 1e-6F);

  // White stays white
  EXPECT_NEAR(color::LinearToSrgb(1.0F), 1.0F, 1e-6F);

  // Linear 0.214 -> sRGB ~0.5
  EXPECT_NEAR(color::LinearToSrgb(0.214F), 0.5F, 0.02F);

  // Low values use linear portion
  EXPECT_NEAR(color::LinearToSrgb(0.001F), 0.001F * 12.92F, 1e-6F);
}

NOLINT_TEST(ColorSpaceConversionTest, RoundTripPreservesValues)
{
  constexpr auto kTestValues
    = std::array { 0.0F, 0.1F, 0.25F, 0.5F, 0.75F, 1.0F };

  for (const float value : kTestValues) {
    const float linear = color::SrgbToLinear(value);
    const float round_trip = color::LinearToSrgb(linear);
    EXPECT_NEAR(round_trip, value, 1e-5F) << "Failed for value: " << value;
  }
}

NOLINT_TEST(ColorSpaceConversionTest, RgbaConversionPreservesAlpha)
{
  const std::array<float, 4> srgb_rgba = { 0.5F, 0.5F, 0.5F, 0.75F };

  const auto linear_rgba = color::SrgbToLinear(srgb_rgba);
  const auto back_to_srgb = color::LinearToSrgb(linear_rgba);

  EXPECT_EQ(linear_rgba.at(3), 0.75F); // Alpha unchanged
  EXPECT_NEAR(back_to_srgb.at(3), 0.75F, 1e-6F);
}

//===----------------------------------------------------------------------===//
// HDR Processing Tests
//===----------------------------------------------------------------------===//

NOLINT_TEST(HdrProcessingTest, ApplyExposureScalesRgbCorrectly)
{
  const std::array<float, 4> pixel = { 1.0F, 0.5F, 0.25F, 0.8F };

  // Exposure of 1.0 doubles the values
  const auto result = hdr::ApplyExposure(pixel, 1.0F);

  EXPECT_NEAR(result.at(0), 2.0F, 1e-6F);
  EXPECT_NEAR(result.at(1), 1.0F, 1e-6F);
  EXPECT_NEAR(result.at(2), 0.5F, 1e-6F);
  EXPECT_EQ(result.at(3), 0.8F); // Alpha unchanged
}

NOLINT_TEST(HdrProcessingTest, ApplyExposureZeroExposureNoChange)
{
  const std::array<float, 4> pixel = { 0.5F, 0.5F, 0.5F, 1.0F };

  const auto result = hdr::ApplyExposure(pixel, 0.0F);

  EXPECT_NEAR(result.at(0), 0.5F, 1e-6F);
  EXPECT_NEAR(result.at(1), 0.5F, 1e-6F);
  EXPECT_NEAR(result.at(2), 0.5F, 1e-6F);
}

NOLINT_TEST(HdrProcessingTest, AcesTonemapCompressesHdrToLdr)
{
  const std::array<float, 4> hdr_pixel = { 10.0F, 5.0F, 1.0F, 1.0F };

  const auto result = hdr::AcesTonemap(hdr_pixel);

  // All values should be in [0,1]
  EXPECT_GE(result.at(0), 0.0F);
  EXPECT_LE(result.at(0), 1.0F);
  EXPECT_GE(result.at(1), 0.0F);
  EXPECT_LE(result.at(1), 1.0F);
  EXPECT_GE(result.at(2), 0.0F);
  EXPECT_LE(result.at(2), 1.0F);

  // Higher input should result in higher output
  EXPECT_GT(result.at(0), result.at(1));
  EXPECT_GT(result.at(1), result.at(2));
}

NOLINT_TEST(HdrProcessingTest, AcesTonemapPreservesBlack)
{
  const std::array<float, 4> black = { 0.0F, 0.0F, 0.0F, 1.0F };

  const auto result = hdr::AcesTonemap(black);

  EXPECT_NEAR(result.at(0), 0.0F, 1e-6F);
  EXPECT_NEAR(result.at(1), 0.0F, 1e-6F);
  EXPECT_NEAR(result.at(2), 0.0F, 1e-6F);
}

//===----------------------------------------------------------------------===//
// Mip Filter Kernel Tests
//===----------------------------------------------------------------------===//

NOLINT_TEST(MipFilterKernelTest, BesselI0ReturnsCorrectValues)
{
  // I0(0) = 1
  EXPECT_NEAR(mip::BesselI0(0.0F), 1.0F, 1e-5F);

  // I0 is even function
  EXPECT_NEAR(mip::BesselI0(1.0F), mip::BesselI0(-1.0F), 1e-5F);

  // I0 is monotonically increasing for positive x
  EXPECT_LT(mip::BesselI0(0.0F), mip::BesselI0(1.0F));
  EXPECT_LT(mip::BesselI0(1.0F), mip::BesselI0(2.0F));
}

NOLINT_TEST(MipFilterKernelTest, KaiserWindowReturnsOneAtCenter)
{
  EXPECT_NEAR(mip::KaiserWindow(0.0F, 4.0F), 1.0F, 1e-5F);
}

NOLINT_TEST(MipFilterKernelTest, KaiserWindowReturnsZeroOutsideRange)
{
  EXPECT_EQ(mip::KaiserWindow(1.5F, 4.0F), 0.0F);
  EXPECT_EQ(mip::KaiserWindow(-1.5F, 4.0F), 0.0F);
}

NOLINT_TEST(MipFilterKernelTest, LanczosKernelReturnsOneAtCenter)
{
  EXPECT_NEAR(mip::LanczosKernel(0.0F), 1.0F, 1e-5F);
}

NOLINT_TEST(MipFilterKernelTest, LanczosKernelReturnsZeroAtIntegers)
{
  EXPECT_NEAR(mip::LanczosKernel(1.0F), 0.0F, 1e-5F);
  EXPECT_NEAR(mip::LanczosKernel(2.0F), 0.0F, 1e-5F);
  EXPECT_NEAR(mip::LanczosKernel(-1.0F), 0.0F, 1e-5F);
}

NOLINT_TEST(MipFilterKernelTest, LanczosKernelReturnsZeroOutsideSupport)
{
  EXPECT_EQ(mip::LanczosKernel(3.0F), 0.0F);
  EXPECT_EQ(mip::LanczosKernel(-3.0F), 0.0F);
  EXPECT_EQ(mip::LanczosKernel(4.0F), 0.0F);
}

//===----------------------------------------------------------------------===//
// Mip Generation Tests
//===----------------------------------------------------------------------===//

//! A single-mip image of `type` and extent in `format`.
[[nodiscard]] auto MetaOf(const TextureType type, const Extent extent,
  const Format format) -> ScratchImageMeta
{
  return ScratchImageMeta {
    .texture_type = type,
    .width = extent.width,
    .height = extent.height,
    .depth = extent.depth,
    .array_layers = 1,
    .mip_levels = 1,
    .format = format,
  };
}

//! A texel whose colour channels hold `value`, opaque.
[[nodiscard]] auto Grey(const float value) -> TexelValue
{
  return { value, value, value, 1.0F };
}

NOLINT_TEST(MipGenerationTest, ChainHalvesEveryLevelToOneTexel)
{
  const auto source
    = MakeImage(MetaOf(TextureType::kTexture2D, { .width = 4, .height = 4 },
                  Format::kRGBA8UNorm),
      [](TexelCoord) -> TexelValue { return Grey(0.5F); });

  const auto result = mip::GenerateChain(source, MipFilter::kBox);

  ASSERT_TRUE(result.IsValid());
  EXPECT_EQ(result.Meta().mip_levels, 3U); // 4x4 -> 2x2 -> 1x1
  EXPECT_EQ(result.GetImage(0, 1).width, 2U);
  EXPECT_EQ(result.GetImage(0, 1).height, 2U);
  EXPECT_EQ(result.GetImage(0, 2).width, 1U);
  EXPECT_EQ(result.GetImage(0, 2).height, 1U);
}

//! A volume's mips halve its depth too: the box averages each pair of
//! slices, down to a single texel.
NOLINT_TEST(MipGenerationTest, BoxAveragesAcrossDepth)
{
  const auto source = MakeImage(
    MetaOf(TextureType::kTexture3D, { .width = 2, .height = 2, .depth = 4 },
      Format::kRGBA32Float),
    [](const TexelCoord at) -> TexelValue {
      return Grey(static_cast<float>(at.z) * 0.25F);
    });

  const auto result = mip::GenerateChain(source, MipFilter::kBox);

  ASSERT_TRUE(result.IsValid());
  EXPECT_EQ(result.Meta().mip_levels, 3U); // depth 4 -> 2 -> 1
  ASSERT_EQ(result.SliceCount(1), 2U);
  EXPECT_FLOAT_EQ(TexelAt(result, { .mip = 1, .z = 0 }).at(0), 0.125F);
  EXPECT_FLOAT_EQ(TexelAt(result, { .mip = 1, .z = 1 }).at(0), 0.625F);
  EXPECT_FLOAT_EQ(TexelAt(result, { .mip = 2 }).at(0), 0.375F);
}

//! The Kaiser and Lanczos filters resample every slice of a volume: a
//! constant volume keeps its value at every texel of every mip.
NOLINT_TEST(MipGenerationTest, KernelFiltersKeepAConstantVolume)
{
  const auto source = MakeImage(
    MetaOf(TextureType::kTexture3D, { .width = 4, .height = 4, .depth = 4 },
      Format::kRGBA32Float),
    [](TexelCoord) -> TexelValue { return Grey(0.6F); });

  for (const auto filter : { MipFilter::kKaiser, MipFilter::kLanczos }) {
    const auto result = mip::GenerateChain(source, filter);

    ASSERT_TRUE(result.IsValid());
    ASSERT_EQ(result.Meta().mip_levels, 3U);
    for (uint16_t level = 1; level < result.Meta().mip_levels; ++level) {
      const auto view = result.GetImage(0, level);
      for (uint32_t z = 0; z < result.SliceCount(level); ++z) {
        for (uint32_t y = 0; y < view.height; ++y) {
          for (uint32_t x = 0; x < view.width; ++x) {
            const auto at = TexelPosition {
              .mip = level,
              .x = x,
              .y = y,
              .z = z,
            };
            EXPECT_NEAR(TexelAt(result, at).at(0), 0.6F, 1e-5F);
          }
        }
      }
    }
  }
}

//! A chain is filtered from a working format only.
NOLINT_TEST(MipGenerationTest, ChainRefusesAnImageOutsideTheWorkingFormats)
{
  const auto grey = MakeImage(MetaOf(TextureType::kTexture2D,
                                { .width = 4, .height = 4 }, Format::kR8UNorm),
    [](TexelCoord) -> TexelValue { return Grey(0.5F); });

  EXPECT_FALSE(mip::GenerateChain(grey, MipFilter::kBox).IsValid());
}

//===----------------------------------------------------------------------===//
// Format Conversion Tests
//===----------------------------------------------------------------------===//

//! A grey decode becomes RGBA8: the grey fills red, green and blue, and
//! alpha is opaque or the image's own.
NOLINT_TEST(FormatConversionTest, GreyDecodesExpandToRgba)
{
  const auto extent = Extent { .width = 2, .height = 1 };
  auto grey
    = MakeImage(MetaOf(TextureType::kTexture2D, extent, Format::kR8UNorm),
      [](TexelCoord) -> TexelValue { return Grey(0.4F); });
  auto grey_alpha
    = MakeImage(MetaOf(TextureType::kTexture2D, extent, Format::kRG8UNorm),
      [](TexelCoord) -> TexelValue { return { 0.4F, 0.2F, 0.0F, 0.0F }; });

  const auto opaque = format::ToWorkingFormat(std::move(grey));
  const auto translucent = format::ToWorkingFormat(std::move(grey_alpha));

  ASSERT_TRUE(opaque.IsValid());
  ASSERT_TRUE(translucent.IsValid());
  EXPECT_EQ(opaque.Meta().format, Format::kRGBA8UNorm);
  EXPECT_EQ(translucent.Meta().format, Format::kRGBA8UNorm);
  const auto stored_grey = 102.0F / 255.0F; // 0.4, as 8 bits hold it
  const auto stored_alpha = 51.0F / 255.0F; // 0.2
  EXPECT_EQ(TexelAt(opaque, { .x = 1 }),
    (TexelValue { stored_grey, stored_grey, stored_grey, 1.0F }));
  EXPECT_EQ(TexelAt(translucent, { .x = 1 }),
    (TexelValue { stored_grey, stored_grey, stored_grey, stored_alpha }));
}

//! A format the cook stages cannot process has no working form.
NOLINT_TEST(FormatConversionTest, OtherFormatsHaveNoWorkingForm)
{
  auto half = ScratchImage::Create(MetaOf(TextureType::kTexture2D,
    { .width = 1, .height = 1 }, Format::kRGBA16Float));
  ASSERT_TRUE(half.IsValid());

  EXPECT_FALSE(format::ToWorkingFormat(std::move(half)).IsValid());
}

//! R8UNorm, RG8UNorm and R16UNorm take the first one or two channels of a
//! working-format image, clamped to [0, 1]; other formats are refused.
NOLINT_TEST(FormatConversionTest, UNormChannelsTakeTheFirstChannels)
{
  const auto source
    = MakeImage(MetaOf(TextureType::kTexture2D, { .width = 1, .height = 1 },
                  Format::kRGBA32Float),
      [](TexelCoord) -> TexelValue { return { 0.25F, 1.5F, 0.5F, 1.0F }; });

  const auto red = format::ToUNormChannels(source, Format::kR8UNorm);
  const auto red_green = format::ToUNormChannels(source, Format::kRG8UNorm);
  const auto height = format::ToUNormChannels(source, Format::kR16UNorm);
  const auto refused = format::ToUNormChannels(source, Format::kBC7UNorm);

  ASSERT_TRUE(red.IsValid());
  ASSERT_TRUE(red_green.IsValid());
  ASSERT_TRUE(height.IsValid());
  EXPECT_FALSE(refused.IsValid());
  EXPECT_EQ(TexelAt(red, {}), (TexelValue { 64.0F / 255.0F }));
  EXPECT_EQ(TexelAt(red_green, {}), (TexelValue { 64.0F / 255.0F, 1.0F }));
  EXPECT_EQ(TexelAt(height, {}), (TexelValue { 16384.0F / 65535.0F }));
}

//! A value 16 bits hold but 8 bits do not: 0x1234 of 65535.
constexpr auto kFine = 4660.0F / 65535.0F;
//! 0.25, as 16 bits hold it.
constexpr auto kQuarter16 = 16384.0F / 65535.0F;

//! A 16-bit grey decode becomes RGBA16UNorm at its precision, and the
//! working format takes it to RGBA32Float without losing it.
NOLINT_TEST(FormatConversionTest, SixteenBitDecodesKeepTheirPrecision)
{
  const auto extent = Extent { .width = 1, .height = 1 };
  const auto grey_texel
    = [](TexelCoord) -> TexelValue { return { kFine, 0.25F, 0.0F, 0.0F }; };
  auto grey = MakeImage(
    MetaOf(TextureType::kTexture2D, extent, Format::kR16UNorm), grey_texel);
  auto grey_alpha = MakeImage(
    MetaOf(TextureType::kTexture2D, extent, Format::kRG16UNorm), grey_texel);
  auto working = MakeImage(
    MetaOf(TextureType::kTexture2D, extent, Format::kRG16UNorm), grey_texel);

  const auto rgba = format::ToRgba(std::move(grey));
  const auto rgba_alpha = format::ToRgba(std::move(grey_alpha));
  const auto floats = format::ToWorkingFormat(std::move(working));

  ASSERT_TRUE(rgba.IsValid());
  ASSERT_TRUE(rgba_alpha.IsValid());
  ASSERT_TRUE(floats.IsValid());
  EXPECT_EQ(rgba.Meta().format, Format::kRGBA16UNorm);
  EXPECT_EQ(TexelAt(rgba, {}), (TexelValue { kFine, kFine, kFine, 1.0F }));
  EXPECT_EQ(
    TexelAt(rgba_alpha, {}), (TexelValue { kFine, kFine, kFine, kQuarter16 }));
  EXPECT_EQ(floats.Meta().format, Format::kRGBA32Float);
  EXPECT_EQ(
    TexelAt(floats, {}), (TexelValue { kFine, kFine, kFine, kQuarter16 }));
}

//! RG16UNorm and RGBA16UNorm store a working image's channels at 16 bits.
NOLINT_TEST(FormatConversionTest, UNormChannelsStoreSixteenBits)
{
  const auto source
    = MakeImage(MetaOf(TextureType::kTexture2D, { .width = 1, .height = 1 },
                  Format::kRGBA32Float),
      [](TexelCoord) -> TexelValue { return { kFine, 1.5F, 0.5F, 0.25F }; });

  const auto red_green = format::ToUNormChannels(source, Format::kRG16UNorm);
  const auto rgba = format::ToUNormChannels(source, Format::kRGBA16UNorm);

  ASSERT_TRUE(red_green.IsValid());
  ASSERT_TRUE(rgba.IsValid());
  EXPECT_EQ(TexelAt(red_green, {}), (TexelValue { kFine, 1.0F }));
  EXPECT_EQ(TexelAt(rgba, {}),
    (TexelValue { kFine, 1.0F, 32768.0F / 65535.0F, kQuarter16 }));
}

//! Conversions keep the image's type and convert every depth slice.
NOLINT_TEST(FormatConversionTest, ConversionsKeepTheTypeAndEverySlice)
{
  const auto volume
    = MakeImage(MetaOf(TextureType::kTexture3D,
                  { .width = 1, .height = 1, .depth = 3 }, Format::kRGBA8UNorm),
      [](const TexelCoord at) -> TexelValue {
        return Grey(at.z == 2U ? 1.0F : 0.0F);
      });

  const auto floats = format::ToFloat32(volume);
  ASSERT_TRUE(floats.IsValid());
  const auto bytes = format::ToRgba8(floats);
  ASSERT_TRUE(bytes.IsValid());

  for (const auto* image : { &floats, &bytes }) {
    EXPECT_EQ(image->Meta().texture_type, TextureType::kTexture3D);
    EXPECT_EQ(image->Meta().depth, 3U);
    EXPECT_EQ(TexelAt(*image, { .z = 2 }), Grey(1.0F));
  }
}

//===----------------------------------------------------------------------===//
// HDR Bake and Volume Content Tests
//===----------------------------------------------------------------------===//

//! Baking takes HDR input only: an LDR image is refused, not blanked.
NOLINT_TEST(HdrProcessingTest, BakeToLdrRefusesLdrInput)
{
  const auto ldr
    = MakeImage(MetaOf(TextureType::kTexture2D, { .width = 1, .height = 1 },
                  Format::kRGBA8UNorm),
      [](TexelCoord) -> TexelValue { return Grey(0.5F); });

  EXPECT_FALSE(hdr::BakeToLdr(ldr, 0.0F).IsValid());
}

//! Baking tonemaps every slice of a volume.
NOLINT_TEST(HdrProcessingTest, BakeToLdrTonemapsEverySlice)
{
  const auto volume = MakeImage(
    MetaOf(TextureType::kTexture3D, { .width = 1, .height = 1, .depth = 2 },
      Format::kRGBA32Float),
    [](TexelCoord) -> TexelValue { return Grey(4.0F); });

  const auto ldr = hdr::BakeToLdr(volume, 0.0F);

  ASSERT_TRUE(ldr.IsValid());
  EXPECT_EQ(ldr.Meta().texture_type, TextureType::kTexture3D);
  EXPECT_EQ(TexelAt(ldr, { .z = 1 }), TexelAt(ldr, { .z = 0 }));
  EXPECT_GT(TexelAt(ldr, { .z = 1 }).at(0), 0.9F);
}

//! Content processing reaches every slice of a volume.
NOLINT_TEST(ContentProcessingTest, FlipNormalGreenFlipsEverySlice)
{
  auto volume
    = MakeImage(MetaOf(TextureType::kTexture3D,
                  { .width = 1, .height = 1, .depth = 2 }, Format::kRGBA8UNorm),
      [](TexelCoord) -> TexelValue { return { 0.5F, 0.0F, 1.0F, 1.0F }; });

  content::FlipNormalGreen(volume);

  EXPECT_EQ(TexelAt(volume, { .z = 1 }).at(1), 1.0F);
}

//===----------------------------------------------------------------------===//
// Content-Specific Processing Tests
//===----------------------------------------------------------------------===//

NOLINT_TEST(ContentProcessingTest, RenormalizeNormalPreservesUnitNormals)
{
  // Up-facing normal (0,0,1) encoded as (0.5, 0.5, 1.0)
  const std::array<float, 4> up_normal = { 0.5F, 0.5F, 1.0F, 1.0F };

  const auto result = content::RenormalizeNormal(up_normal);

  EXPECT_NEAR(result.at(0), 0.5F, 0.01F);
  EXPECT_NEAR(result.at(1), 0.5F, 0.01F);
  EXPECT_NEAR(result.at(2), 1.0F, 0.01F);
}

NOLINT_TEST(ContentProcessingTest, RenormalizeNormalNormalizesNonUnit)
{
  // Scaled normal that needs renormalization
  // Encoded value (0.75, 0.5, 0.5) -> unpacked (0.5, 0, 0) -> should become (1,
  // 0, 0)
  const std::array<float, 4> scaled_normal = { 0.75F, 0.5F, 0.5F, 1.0F };

  const auto result = content::RenormalizeNormal(scaled_normal);

  // Should be normalized +X direction
  // Unpacked: (0.5, 0, 0), normalized: (1, 0, 0), repacked: (1, 0.5, 0.5)
  EXPECT_NEAR(result.at(0), 1.0F, 0.01F);
  EXPECT_NEAR(result.at(1), 0.5F, 0.01F);
  EXPECT_NEAR(result.at(2), 0.5F, 0.01F);
}

NOLINT_TEST(ContentProcessingTest, FlipNormalGreenInvertsGreenChannel)
{
  // Create a 2x2 RGBA8 image
  std::vector<std::byte> pixels(std::size_t { 2 } * 2 * 4);
  for (size_t i = 0; i < 4; ++i) {
    const size_t offset = i * 4;
    pixels.at(offset + 0) = std::byte { 128 }; // R
    pixels.at(offset + 1) = std::byte { 64 }; // G = 64
    pixels.at(offset + 2) = std::byte { 255 }; // B
    pixels.at(offset + 3) = std::byte { 255 }; // A
  }

  auto image = ScratchImage::CreateFromData(
    2, 2, Format::kRGBA8UNorm, 8, std::move(pixels));
  ASSERT_TRUE(image.IsValid());

  content::FlipNormalGreen(image);

  const auto view = image.GetImage(0, 0);

  for (size_t i = 0; i < 4; ++i) {
    const size_t offset = i * 4;
    const auto r = std::to_integer<unsigned>(view.pixels[offset + 0]);
    const auto g = std::to_integer<unsigned>(view.pixels[offset + 1]);
    const auto b = std::to_integer<unsigned>(view.pixels[offset + 2]);
    const auto a = std::to_integer<unsigned>(view.pixels[offset + 3]);
    EXPECT_EQ(r, 128U); // R unchanged
    EXPECT_EQ(g, 191U); // G flipped: 255 - 64 = 191
    EXPECT_EQ(b, 255U); // B unchanged
    EXPECT_EQ(a, 255U); // A unchanged
  }
}

NOLINT_TEST(
  ContentProcessingTest, MoveValueToRedCopiesTheChannelAndOpaquesAlpha)
{
  std::vector<std::byte> pixels(std::size_t { 2 } * 2 * 4);
  for (size_t i = 0; i < 4; ++i) {
    const size_t offset = i * 4;
    pixels.at(offset + 0) = std::byte { 10 };
    pixels.at(offset + 1) = std::byte { 20 };
    pixels.at(offset + 2) = std::byte { 30 };
    pixels.at(offset + 3) = std::byte { 77 }; // the value, as glTF stores it
  }
  auto image = ScratchImage::CreateFromData(
    2, 2, Format::kRGBA8UNorm, 8, std::move(pixels));
  ASSERT_TRUE(image.IsValid());

  content::MoveValueToRed(image, TextureChannel::kAlpha);

  const auto view = image.GetImage(0, 0);
  for (size_t i = 0; i < 4; ++i) {
    const size_t offset = i * 4;
    EXPECT_EQ(std::to_integer<unsigned>(view.pixels[offset + 0]), 77U);
    EXPECT_EQ(std::to_integer<unsigned>(view.pixels[offset + 1]), 77U);
    EXPECT_EQ(std::to_integer<unsigned>(view.pixels[offset + 2]), 77U);
    EXPECT_EQ(std::to_integer<unsigned>(view.pixels[offset + 3]), 255U);
  }
}

//! A single RGBA8 texel.
auto Texel8(const uint8_t r, const uint8_t g, const uint8_t b, const uint8_t a)
  -> ScratchImage
{
  return ScratchImage::CreateFromData(1, 1, Format::kRGBA8UNorm, 4,
    { std::byte { r }, std::byte { g }, std::byte { b }, std::byte { a } });
}

//! The alpha of the single texel of `image`.
auto AlphaOf(const ScratchImage& image) -> unsigned
{
  return std::to_integer<unsigned>(image.GetImage(0, 0).pixels[3]);
}

//! An opacity map holds its value in its alpha when it has one, else in its
//! red, as a grey mask does.
NOLINT_TEST(ContentProcessingTest, CoverageIsInAlphaWhenTheMapHasOne)
{
  EXPECT_EQ(
    content::CoverageChannel(Texel8(9, 9, 9, 255)), TextureChannel::kRed);
  EXPECT_EQ(
    content::CoverageChannel(Texel8(9, 9, 9, 254)), TextureChannel::kAlpha);
}

//! A transparency map gives one minus its value scaled by its factor; an
//! opacity map its value scaled.
NOLINT_TEST(ContentProcessingTest, ReplaceAlphaAppliesTheMapping)
{
  auto transparent = Texel8(10, 20, 30, 255);
  auto opaque = Texel8(10, 20, 30, 255);
  const auto mask = Texel8(204, 0, 0, 255); // 0.8 in red

  ASSERT_TRUE(content::ReplaceAlpha(
    transparent, mask, CoverageMapping { .factor = 0.5F, .inverted = true }));
  ASSERT_TRUE(content::ReplaceAlpha(
    opaque, mask, CoverageMapping { .factor = 0.5F, .inverted = false }));

  EXPECT_EQ(AlphaOf(transparent), 153U); // (1 - 0.5 x 0.8) x 255
  EXPECT_EQ(AlphaOf(opaque), 102U); // 0.5 x 0.8 x 255
}

//! A 16-bit colour image keeps its 16 bits when its alpha is replaced.
NOLINT_TEST(ContentProcessingTest, ReplaceAlphaKeepsSixteenBits)
{
  auto colour = MakeImage(MetaOf(TextureType::kTexture2D,
                            { .width = 1, .height = 1 }, Format::kRGBA16UNorm),
    [](TexelCoord) -> TexelValue { return { kFine, kFine, kFine, 1.0F }; });
  const auto mask = Texel8(204, 0, 0, 255); // 0.8 in red

  ASSERT_TRUE(content::ReplaceAlpha(colour, mask, CoverageMapping {}));

  EXPECT_EQ(colour.Meta().format, Format::kRGBA16UNorm);
  EXPECT_EQ(TexelAt(colour, {}),
    (TexelValue { kFine, kFine, kFine, 52428.0F / 65535.0F }));
}

//! A volume is no single 2D image: `ReplaceAlpha` refuses it and leaves the
//! colour image as it was.
NOLINT_TEST(ContentProcessingTest, ReplaceAlphaRefusesAVolumeUnchanged)
{
  auto colour = Texel8(10, 20, 30, 77);
  auto volume = ScratchImage::Create(ScratchImageMeta {
    .texture_type = TextureType::kTexture3D,
    .width = 1,
    .height = 1,
    .depth = 2,
    .array_layers = 1,
    .mip_levels = 1,
    .format = Format::kRGBA8UNorm,
  });
  ASSERT_TRUE(volume.IsValid());

  EXPECT_FALSE(content::ReplaceAlpha(colour, volume, CoverageMapping {}));
  EXPECT_FALSE(content::ReplaceAlpha(volume, colour, CoverageMapping {}));
  EXPECT_EQ(AlphaOf(colour), 77U);
}

//! `ReplaceAlpha` writes the coverage into alpha, scaled from its format's
//! range, keeps the colour, and refuses a coverage of another size, leaving
//! the image as it was.
NOLINT_TEST(ContentProcessingTest, ReplaceAlphaTakesTheCoverageChannel)
{
  auto colour = ScratchImage::CreateFromData(1, 1, Format::kRGBA8UNorm, 4,
    {
      std::byte { 10 },
      std::byte { 20 },
      std::byte { 30 },
      std::byte { 255 },
    });
  const auto half = std::array { 0.5F, 0.0F, 0.0F, 1.0F };
  auto coverage_bytes = std::vector<std::byte>(sizeof(half));
  std::memcpy(coverage_bytes.data(), half.data(), sizeof(half));
  const auto coverage = ScratchImage::CreateFromData(
    1, 1, Format::kRGBA32Float, sizeof(half), std::move(coverage_bytes));
  const auto larger = ScratchImage::CreateFromData(
    2, 1, Format::kRGBA8UNorm, 8, std::vector<std::byte>(8));
  ASSERT_TRUE(colour.IsValid());
  ASSERT_TRUE(coverage.IsValid());
  ASSERT_TRUE(larger.IsValid());

  const auto refused
    = content::ReplaceAlpha(colour, larger, CoverageMapping {});
  const auto unchanged = AlphaOf(colour);
  const auto applied
    = content::ReplaceAlpha(colour, coverage, CoverageMapping {});

  EXPECT_FALSE(refused);
  EXPECT_EQ(unchanged, 255U);
  EXPECT_TRUE(applied);
  const auto view = colour.GetImage(0, 0);
  EXPECT_EQ(std::to_integer<unsigned>(view.pixels[0]), 10U);
  EXPECT_EQ(std::to_integer<unsigned>(view.pixels[1]), 20U);
  EXPECT_EQ(std::to_integer<unsigned>(view.pixels[2]), 30U);
  EXPECT_EQ(std::to_integer<unsigned>(view.pixels[3]), 128U);
}

} // namespace
