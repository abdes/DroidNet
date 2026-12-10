//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/ImageDecode.cpp

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <span>
#include <string_view>
#include <vector>

#include <Oxygen/Cooker/Import/Internal/ImageDecode.h>
#include <Oxygen/Cooker/Import/ScratchImage.h>
#include <Oxygen/Cooker/Import/TextureImportError.h>
#include <Oxygen/Cooker/test/Support/TestImages.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::Format;
using oxygen::content::import::DecodeOptions;
using oxygen::content::import::DecodeToScratchImage;
using oxygen::content::import::IsExrSignature;
using oxygen::content::import::IsHdrFormat;
using oxygen::content::import::IsHdrSignature;
using oxygen::content::import::ScratchImage;
using oxygen::content::import::TextureImportError;
using oxygen::cooker::test::MakeBmp;
using oxygen::cooker::test::MakeExr;
using oxygen::cooker::test::MakeHdr;
using oxygen::cooker::test::MakePng;
using oxygen::cooker::test::PngColor;
using oxygen::cooker::test::SetExrExtent;
using oxygen::cooker::test::SetPngExtent;

//! The error of a decode that must fail; kDecodeFailed is reported for one
//! that succeeded, after the expectation failed.
[[nodiscard]] auto ErrorOf(std::span<const std::byte> bytes,
  const DecodeOptions& options = {}) -> TextureImportError
{
  const auto image = DecodeToScratchImage(bytes, options);
  EXPECT_FALSE(image.has_value());
  return image.has_value() ? TextureImportError::kDecodeFailed : image.error();
}

//! The bytes of the top-left pixel of a decoded image.
template <typename T, std::size_t N>
[[nodiscard]] auto FirstPixel(const ScratchImage& image) -> std::array<T, N>
{
  auto pixel = std::array<T, N> {};
  std::memcpy(pixel.data(), image.GetImage(0, 0).pixels.data(), sizeof(pixel));
  return pixel;
}

// ===========================================================================
// Format Detection Tests
// ===========================================================================

NOLINT_TEST(ImageDecodeTest, IsExrSignatureDetectsValidMagic)
{
  const std::array<std::byte, 8> exr_magic = {
    std::byte { 0x76 },
    std::byte { 0x2F },
    std::byte { 0x31 },
    std::byte { 0x01 },
    std::byte { 0x00 },
    std::byte { 0x00 },
    std::byte { 0x00 },
    std::byte { 0x00 },
  };

  EXPECT_TRUE(IsExrSignature(exr_magic));
}

NOLINT_TEST(ImageDecodeTest, IsExrSignatureRejectsNonExr)
{
  const std::array<std::byte, 8> non_exr = {
    std::byte { 0x89 },
    std::byte { 'P' },
    std::byte { 'N' },
    std::byte { 'G' },
    std::byte { 0x00 },
    std::byte { 0x00 },
    std::byte { 0x00 },
    std::byte { 0x00 },
  };

  EXPECT_FALSE(IsExrSignature(non_exr));
}

NOLINT_TEST(ImageDecodeTest, IsExrSignatureHandlesEmpty)
{
  const std::span<const std::byte> empty;

  EXPECT_FALSE(IsExrSignature(empty));
}

NOLINT_TEST(ImageDecodeTest, IsHdrSignatureDetectsRadiance)
{
  const std::string_view radiance_header = "#?RADIANCE\n";
  const auto bytes = std::as_bytes(std::span(radiance_header));

  EXPECT_TRUE(IsHdrSignature(bytes));
}

NOLINT_TEST(ImageDecodeTest, IsHdrSignatureDetectsRgbe)
{
  const std::string_view rgbe_header = "#?RGBE\n";
  const auto bytes = std::as_bytes(std::span(rgbe_header));

  EXPECT_TRUE(IsHdrSignature(bytes));
}

NOLINT_TEST(ImageDecodeTest, IsHdrSignatureRejectsNonHdr)
{
  const std::string_view non_hdr = "Hello, World!";
  const auto bytes = std::as_bytes(std::span(non_hdr));

  EXPECT_FALSE(IsHdrSignature(bytes));
}

NOLINT_TEST(ImageDecodeTest, IsHdrFormatRecognizesExrExtension)
{
  const std::array<std::byte, 4> random_data = {
    std::byte { 0x00 },
    std::byte { 0x01 },
    std::byte { 0x02 },
    std::byte { 0x03 },
  };

  EXPECT_TRUE(IsHdrFormat(random_data, ".exr"));
  EXPECT_TRUE(IsHdrFormat(random_data, ".EXR"));
}

NOLINT_TEST(ImageDecodeTest, IsHdrFormatRecognizesHdrExtension)
{
  const std::array<std::byte, 4> random_data = {
    std::byte { 0x00 },
    std::byte { 0x01 },
    std::byte { 0x02 },
    std::byte { 0x03 },
  };

  EXPECT_TRUE(IsHdrFormat(random_data, ".hdr"));
  EXPECT_TRUE(IsHdrFormat(random_data, ".HDR"));
}

// ===========================================================================
// Unified Decode API Tests
// ===========================================================================

NOLINT_TEST(ImageDecodeTest, DecodeToScratchImageLdrBmpProducesRgba8)
{
  const auto bmp = MakeBmp(2U, 2U);

  auto result = DecodeToScratchImage(bmp, DecodeOptions { .force_rgba = true });

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->Meta().width, 2U);
  EXPECT_EQ(result->Meta().height, 2U);
  EXPECT_EQ(result->Meta().format, Format::kRGBA8UNorm);
}

//! A decoded image is top row first; flip_y reverses its rows, whichever
//! decoder read it.
NOLINT_TEST(ImageDecodeTest, DecodeToScratchImageFlipsY)
{
  // The 2x2 BMP stores red, white bottom-up, then blue, green.
  const auto bmp = MakeBmp(2U, 2U);

  const auto top_first = DecodeToScratchImage(bmp);
  const auto flipped = DecodeToScratchImage(bmp, { .flip_y = true });

  ASSERT_HAS_VALUE(top_first);
  ASSERT_HAS_VALUE(flipped);
  using Rgba = std::array<uint8_t, 4>;
  EXPECT_EQ((FirstPixel<uint8_t, 4>(*top_first)), (Rgba { 0, 0, 255, 255 }));
  EXPECT_EQ((FirstPixel<uint8_t, 4>(*flipped)), (Rgba { 255, 0, 0, 255 }));
}

NOLINT_TEST(ImageDecodeTest, DecodeToScratchImageEmptyInputIsCorruptedData)
{
  EXPECT_EQ(ErrorOf({}), TextureImportError::kCorruptedData);
}

NOLINT_TEST(ImageDecodeTest, DecodeToScratchImageUnknownDataFails)
{
  const auto garbage = std::array {
    std::byte { 0x12 },
    std::byte { 0x34 },
    std::byte { 0x56 },
    std::byte { 0x78 },
    std::byte { 0x9A },
    std::byte { 0xBC },
    std::byte { 0xDE },
    std::byte { 0xF0 },
  };

  EXPECT_EQ(ErrorOf(garbage), TextureImportError::kDecodeFailed);
}

NOLINT_TEST(ImageDecodeTest, DecodeToScratchImageFromFileNotFoundFails)
{
  const std::filesystem::path non_existent = "/non/existent/file.bmp";

  auto result = DecodeToScratchImage(non_existent, DecodeOptions {});

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kFileNotFound);
}

//! A BMP header stating 40000 x 40000 pixels, more than a ScratchImage
//! holds, is refused from the header, before anything is allocated.
NOLINT_TEST(ImageDecodeTest, OversizedLdrImageIsRefusedFromItsHeader)
{
  auto bmp = MakeBmp(1U, 1U);
  constexpr auto kWidthAt = std::size_t { 18U };
  constexpr auto kHeightAt = std::size_t { 22U };
  constexpr auto kExtent = uint32_t { 40000U };
  std::memcpy(&bmp.at(kWidthAt), &kExtent, sizeof(kExtent));
  std::memcpy(&bmp.at(kHeightAt), &kExtent, sizeof(kExtent));

  EXPECT_EQ(ErrorOf(bmp), TextureImportError::kInvalidDimensions);
}

//! PNG is decoded by libspng: grey keeps its single channel unless RGBA is
//! forced.
NOLINT_TEST(ImageDecodeTest, PngGreyKeepsOneChannelUnlessRgbaIsForced)
{
  const auto grey = std::array { std::byte { 10 }, std::byte { 200 } };
  const auto png
    = MakePng({ .width = 2U, .height = 1U }, PngColor::kGray, grey);

  const auto single = DecodeToScratchImage(png, { .force_rgba = false });
  const auto expanded = DecodeToScratchImage(png, { .force_rgba = true });

  ASSERT_HAS_VALUE(single);
  EXPECT_EQ(single->Meta().format, Format::kR8UNorm);
  EXPECT_EQ((FirstPixel<uint8_t, 2>(*single)),
    (std::array<uint8_t, 2> {
      10,
      200,
    }));
  ASSERT_HAS_VALUE(expanded);
  EXPECT_EQ(expanded->Meta().format, Format::kRGBA8UNorm);
  EXPECT_EQ((FirstPixel<uint8_t, 4>(*expanded)),
    (std::array<uint8_t, 4> { 10, 10, 10, 255 }));
}

//! An 8-bit grey PNG with alpha keeps its two channels.
NOLINT_TEST(ImageDecodeTest, PngGreyAlphaKeepsTwoChannels)
{
  const auto grey_alpha = std::array {
    std::byte { 10 },
    std::byte { 128 },
  };
  const auto png
    = MakePng({ .width = 1U, .height = 1U }, PngColor::kGrayAlpha, grey_alpha);

  const auto image = DecodeToScratchImage(png, { .force_rgba = false });

  ASSERT_HAS_VALUE(image);
  EXPECT_EQ(image->Meta().format, Format::kRG8UNorm);
  EXPECT_EQ((FirstPixel<uint8_t, 2>(*image)),
    (std::array<uint8_t, 2> {
      10,
      128,
    }));
}

//! A grey PNG's tRNS transparency becomes its alpha.
NOLINT_TEST(ImageDecodeTest, PngTransparentGreyGainsAlpha)
{
  const auto grey = std::array { std::byte { 7 }, std::byte { 200 } };
  const auto png = MakePng({ .width = 2U, .height = 1U }, PngColor::kGray, grey,
    { .transparent_gray = 7U });

  const auto image = DecodeToScratchImage(png, { .force_rgba = false });

  ASSERT_HAS_VALUE(image);
  EXPECT_EQ(image->Meta().format, Format::kRG8UNorm);
  EXPECT_EQ((FirstPixel<uint8_t, 4>(*image)),
    (std::array<uint8_t, 4> { 7, 0, 200, 255 }));
}

//! A one-pixel 16-bit PNG of `color` and what it decodes to.
struct SixteenBitPng final {
  const char* name;
  PngColor color;
  std::vector<uint16_t> pixel;
  Format format;
  std::vector<uint16_t> decoded;
};

auto ExpectDecodes(const SixteenBitPng& sample) -> void
{
  const auto png = MakePng({ .width = 1U, .height = 1U }, sample.color,
    std::as_bytes(std::span(sample.pixel)), { .bit_depth = 16U });
  const auto image = DecodeToScratchImage(png, { .force_rgba = false });
  ASSERT_HAS_VALUE(image);
  EXPECT_EQ(image->Meta().format, sample.format);
  auto decoded = std::vector<uint16_t>(sample.decoded.size());
  std::memcpy(decoded.data(), image->GetImage(0, 0).pixels.data(),
    decoded.size() * sizeof(uint16_t));
  EXPECT_EQ(decoded, sample.decoded);
}

//! A 16-bit PNG keeps its 16 bits, in as many channels as an 8-bit one.
NOLINT_TEST(ImageDecodeTest, SixteenBitPngKeepsSixteenBits)
{
  const auto cases = std::array {
    SixteenBitPng {
      .name = "grey",
      .color = PngColor::kGray,
      .pixel = { 0x1234 },
      .format = Format::kR16UNorm,
      .decoded = { 0x1234 },
    },
    SixteenBitPng {
      .name = "grey alpha",
      .color = PngColor::kGrayAlpha,
      .pixel = { 0x1234, 0x8001 },
      .format = Format::kRG16UNorm,
      .decoded = { 0x1234, 0x8001 },
    },
    SixteenBitPng {
      .name = "rgb",
      .color = PngColor::kRgb,
      .pixel = { 0x0101, 0x7FFF, 0xFFFE },
      .format = Format::kRGBA16UNorm,
      .decoded = { 0x0101, 0x7FFF, 0xFFFE, 0xFFFF },
    },
    SixteenBitPng {
      .name = "rgba",
      .color = PngColor::kRgba,
      .pixel = { 0x0101, 0x7FFF, 0xFFFE, 0x0003 },
      .format = Format::kRGBA16UNorm,
      .decoded = { 0x0101, 0x7FFF, 0xFFFE, 0x0003 },
    },
  };

  for (const auto& sample : cases) {
    TRACE_GCHECK_F(ExpectDecodes(sample), sample.name);
  }
}

//! Forcing RGBA expands a 16-bit grey PNG to RGBA16UNorm.
NOLINT_TEST(ImageDecodeTest, SixteenBitPngForcedToRgbaKeepsSixteenBits)
{
  const auto grey = std::array<uint16_t, 1> { 0x1234 };
  const auto png = MakePng({ .width = 1U, .height = 1U }, PngColor::kGray,
    std::as_bytes(std::span(grey)), { .bit_depth = 16U });

  const auto image = DecodeToScratchImage(png, { .force_rgba = true });

  ASSERT_HAS_VALUE(image);
  EXPECT_EQ(image->Meta().format, Format::kRGBA16UNorm);
  EXPECT_EQ((FirstPixel<uint16_t, 4>(*image)),
    (std::array<uint16_t, 4> { 0x1234, 0x1234, 0x1234, 0xFFFF }));
}

//! A 16-bit image stb_image reads, here a binary PGM, keeps its 16 bits.
NOLINT_TEST(ImageDecodeTest, SixteenBitPgmKeepsSixteenBits)
{
  constexpr auto kHeader = std::string_view { "P5\n2 1\n65535\n" };
  auto pgm = std::vector<std::byte> {};
  for (const auto character : kHeader) {
    pgm.push_back(static_cast<std::byte>(character));
  }
  // PGM samples are big-endian: 0x1234, then 0xFEDC.
  for (const auto value : { 0x12, 0x34, 0xFE, 0xDC }) {
    pgm.push_back(static_cast<std::byte>(value));
  }

  const auto image = DecodeToScratchImage(pgm, { .force_rgba = false });

  ASSERT_HAS_VALUE(image);
  EXPECT_EQ(image->Meta().format, Format::kR16UNorm);
  EXPECT_EQ((FirstPixel<uint16_t, 2>(*image)),
    (std::array<uint16_t, 2> { 0x1234, 0xFEDC }));
  EXPECT_FALSE(IsHdrFormat(pgm, ".pgm"));
}

//! A PNG IHDR stating 40000 x 40000 RGBA pixels is refused from the header.
NOLINT_TEST(ImageDecodeTest, OversizedPngIsRefusedFromItsHeader)
{
  const auto pixel = std::array<std::byte, 4> {};
  auto png = MakePng({ .width = 1U, .height = 1U }, PngColor::kRgba, pixel);
  SetPngExtent(png, { .width = 40000U, .height = 40000U });

  EXPECT_EQ(ErrorOf(png), TextureImportError::kInvalidDimensions);
}

//! The decoder is chosen by the file's signature: a ".png" name does not
//! make a BMP a PNG.
NOLINT_TEST(ImageDecodeTest, PngExtensionHintDoesNotChooseTheDecoder)
{
  const auto bmp = MakeBmp(2U, 2U);

  const auto image = DecodeToScratchImage(bmp, { .extension_hint = ".png" });

  ASSERT_HAS_VALUE(image);
  EXPECT_EQ(image->Meta().width, 2U);
}

//! A PNG whose data does not decode fails as a PNG, without another decoder
//! trying the same bytes.
NOLINT_TEST(ImageDecodeTest, BrokenPngFailsAsPng)
{
  const auto pixels = std::array<std::byte, 16> {};
  auto png = MakePng({ .width = 2U, .height = 2U }, PngColor::kRgba, pixels);
  SetPngExtent(png, { .width = 3U, .height = 2U });

  EXPECT_EQ(ErrorOf(png), TextureImportError::kDecodeFailed);
}

//! A single-part EXR decodes to RGBA32F, top row first.
NOLINT_TEST(ImageDecodeTest, ExrDecodesToRgba32Float)
{
  const auto rgba = std::array {
    0.25F,
    0.5F,
    2.0F,
    0.75F,
    1.0F,
    1.0F,
    1.0F,
    1.0F,
  };
  const auto exr = MakeExr({ .width = 1U, .height = 2U }, rgba);

  const auto image = DecodeToScratchImage(exr);

  ASSERT_HAS_VALUE(image);
  EXPECT_EQ(image->Meta().format, Format::kRGBA32Float);
  EXPECT_EQ(image->Meta().height, 2U);
  EXPECT_EQ(
    (FirstPixel<float, 4>(*image)), (std::array { 0.25F, 0.5F, 2.0F, 0.75F }));
}

//! A multipart EXR decodes its first scanline part.
NOLINT_TEST(ImageDecodeTest, MultipartExrDecodesItsFirstPart)
{
  const auto rgba = std::array { 0.125F, 0.25F, 4.0F, 1.0F };
  const auto exr = MakeExr({ .width = 1U, .height = 1U }, rgba, 2U);

  const auto image = DecodeToScratchImage(exr);

  ASSERT_HAS_VALUE(image);
  EXPECT_EQ(
    (FirstPixel<float, 4>(*image)), (std::array { 0.125F, 0.25F, 4.0F, 1.0F }));
}

//! An EXR whose data window states 40000 x 40000 pixels is refused from its
//! header, single-part or multipart, before tinyexr allocates.
NOLINT_TEST(ImageDecodeTest, OversizedExrIsRefusedFromItsHeader)
{
  const auto rgba = std::array { 1.0F, 1.0F, 1.0F, 1.0F };
  auto single = MakeExr({ .width = 1U, .height = 1U }, rgba);
  auto multipart = MakeExr({ .width = 1U, .height = 1U }, rgba, 2U);
  SetExrExtent(single, { .width = 40000U, .height = 40000U });
  SetExrExtent(multipart, { .width = 40000U, .height = 40000U });

  EXPECT_EQ(ErrorOf(single), TextureImportError::kInvalidDimensions);
  EXPECT_EQ(ErrorOf(multipart), TextureImportError::kInvalidDimensions);
}

//! A Radiance HDR file decodes to RGBA32F.
NOLINT_TEST(ImageDecodeTest, HdrDecodesToRgba32Float)
{
  // RGBE (128, 64, 32, 129): mantissas over 256, times 2^(129 - 128).
  const auto rgbe = std::array {
    std::byte { 128 },
    std::byte { 64 },
    std::byte { 32 },
    std::byte { 129 },
  };
  const auto hdr = MakeHdr({ .width = 1U, .height = 1U }, rgbe);

  const auto image = DecodeToScratchImage(hdr);

  ASSERT_HAS_VALUE(image);
  EXPECT_EQ(image->Meta().format, Format::kRGBA32Float);
  const auto pixel = FirstPixel<float, 4>(*image);
  EXPECT_FLOAT_EQ(pixel[0], 1.0F);
  EXPECT_FLOAT_EQ(pixel[1], 0.5F);
  EXPECT_FLOAT_EQ(pixel[2], 0.25F);
  EXPECT_FLOAT_EQ(pixel[3], 1.0F);
}

//! A Radiance header stating 40000 x 40000 pixels is refused from the header.
NOLINT_TEST(ImageDecodeTest, OversizedHdrIsRefusedFromItsHeader)
{
  const auto hdr = MakeHdr({ .width = 40000U, .height = 40000U }, {});

  EXPECT_EQ(ErrorOf(hdr), TextureImportError::kInvalidDimensions);
}

} // namespace
