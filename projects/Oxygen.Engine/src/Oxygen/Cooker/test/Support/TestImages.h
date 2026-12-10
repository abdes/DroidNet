//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include <Oxygen/Cooker/Import/ScratchImage.h>

namespace oxygen::cooker::test {

//! Builds a minimal uncompressed 32-bit BGRA BMP file in memory.
/*!
 The file is a 14-byte file header, a 40-byte BITMAPINFOHEADER (bottom-up rows,
 2835 pixels per meter) and `width * height` pixels.

 Pixel pattern, in storage order (bottom row first, left to right):
 - 1x1: a single pixel, B=10 G=20 R=30 A=255.
 - Any other size: the pixels cycle red, white, blue, green (all opaque). For
   2x2 that is the bottom row red, white and the top row blue, green.

 \param width Image width in pixels; must be positive.
 \param height Image height in pixels; must be positive.
 \return The complete BMP file bytes.
*/
[[nodiscard]] auto MakeBmp(uint32_t width, uint32_t height)
  -> std::vector<std::byte>;

//! Encodes RGBA8 pixels as a lossless still WebP file, with libwebp.
/*!
 \param width Image width in pixels; must be positive.
 \param height Image height in pixels; must be positive.
 \param rgba `width * height` RGBA8 pixels, top row first.
 \return The complete WebP file bytes.
*/
[[nodiscard]] auto MakeWebp(uint32_t width, uint32_t height,
  std::span<const std::byte> rgba) -> std::vector<std::byte>;

//! How `MakeKtx2` encodes its image.
enum class Ktx2Encoding : uint8_t {
  kRaw, //!< Uncompressed `VK_FORMAT_R8G8B8A8_UNORM`.
  kEtc1s, //!< Basis Universal ETC1S, BasisLZ supercompressed.
  kUastc, //!< Basis Universal UASTC.
};

//! A KTX2 texture for `MakeKtx2`: one level, one layer.
struct Ktx2Image final {
  uint32_t width = 0;
  uint32_t height = 0;
  //! `width * height` RGBA8 pixels, top row first, written to every face.
  std::span<const std::byte> rgba;
  Ktx2Encoding encoding = Ktx2Encoding::kUastc;
  //! 1 for a 2D texture, 6 for a cube map.
  uint32_t faces = 1;
  //! Stores the rows bottom row first and says so (`KTXorientation` "ru").
  bool bottom_up = false;
};

//! Encodes a KTX2 file with libktx.
/*!
 \return The complete KTX2 file bytes; the test fails if libktx refuses.
*/
[[nodiscard]] auto MakeKtx2(const Ktx2Image& image) -> std::vector<std::byte>;

//! The extent of an image a builder below encodes, in pixels.
struct ImageSize final {
  uint32_t width = 0;
  uint32_t height = 0;
};

//! The channels of each pixel of a PNG file `MakePng` encodes.
enum class PngColor : uint8_t {
  kGray, //!< Grey.
  kGrayAlpha, //!< Grey and alpha.
  kRgb, //!< Red, green and blue.
  kRgba, //!< Red, green, blue and alpha.
};

//! How `MakePng` encodes a PNG file, beyond its pixels.
struct PngOptions final {
  //! Bits per channel: 8, or 16 with host-endian channels in the pixels.
  uint8_t bit_depth = 8U;
  //! The grey value a tRNS chunk makes transparent, for a kGray image.
  std::optional<uint16_t> transparent_gray;
};

//! Encodes pixels as a PNG file, with libspng.
/*!
 \param extent The image's extent; neither may be zero.
 \param color The channels of each pixel.
 \param pixels `extent.width * extent.height` pixels of `color`, top row first.
 \param options The bit depth and transparency of the file.
 \return The complete PNG file bytes; the test fails if libspng refuses.
*/
[[nodiscard]] auto MakePng(ImageSize extent, PngColor color,
  std::span<const std::byte> pixels, const PngOptions& options = {})
  -> std::vector<std::byte>;

//! Rewrites the extent in the IHDR chunk of a PNG file and its checksum, so
//! the header states an image the file's data does not hold.
auto SetPngExtent(std::vector<std::byte>& png, ImageSize extent) -> void;

//! Encodes RGBA32F pixels as an uncompressed OpenEXR file, with tinyexr.
/*!
 \param extent The image's extent; neither may be zero.
 \param rgba `extent.width * extent.height` RGBA pixels, top row first.
 \param parts 1 for a single-part file; more for a multipart file whose parts
        all hold the image.
 \return The complete EXR file bytes; the test fails if tinyexr refuses.
*/
[[nodiscard]] auto MakeExr(ImageSize extent, std::span<const float> rgba,
  uint32_t parts = 1U) -> std::vector<std::byte>;

//! Rewrites the data window of every part of an EXR file to `extent`, so its
//! header states an image the file's data does not hold.
auto SetExrExtent(std::vector<std::byte>& exr, ImageSize extent) -> void;

//! Builds a Radiance HDR file: its header and `rgbe` as flat pixels.
/*!
 \param extent The image's extent; below 8 wide a reader takes the pixels flat.
 \param rgbe `extent.width * extent.height` RGBE pixels, top row first; empty
 for a header alone.
 \return The complete file bytes.
*/
[[nodiscard]] auto MakeHdr(ImageSize extent, std::span<const std::byte> rgbe)
  -> std::vector<std::byte>;

//! A texel's channels, each in [0, 1] for a UNorm format.
using TexelValue = std::array<float, 4>;

//! A texel of mip 0: column `x`, row `y` of depth slice `z`.
struct TexelCoord final {
  uint32_t x = 0;
  uint32_t y = 0;
  uint32_t z = 0;
};

//! The texel a test image holds at a coordinate.
using TexelFunction = std::function<TexelValue(TexelCoord at)>;

//! Builds a ScratchImage of `meta` whose mip 0 of every layer holds `texel`.
/*!
 Other mips stay zero. UNorm channels are given in [0, 1] and rounded; a
 format with fewer channels keeps the first ones.

 \param meta The image's type, extent and subresources, in RGBA8UNorm,
        RGBA32Float, R8UNorm, RG8UNorm or R16UNorm.
 \param texel The value of each texel of mip 0.
 \return The image; the test fails if `meta` is refused or its format is not
         one of these.
*/
[[nodiscard]] auto MakeImage(const content::import::ScratchImageMeta& meta,
  const TexelFunction& texel) -> content::import::ScratchImage;

//! Where a test reads one texel of an image.
struct TexelPosition final {
  uint16_t layer = 0;
  uint16_t mip = 0;
  uint32_t x = 0;
  uint32_t y = 0;
  uint32_t z = 0;
};

//! The texel of `image` at `at`, in a format `MakeImage` builds: UNorm
//! channels in [0, 1], missing channels zero.
[[nodiscard]] auto TexelAt(const content::import::ScratchImage& image,
  const TexelPosition& at) -> TexelValue;

} // namespace oxygen::cooker::test
