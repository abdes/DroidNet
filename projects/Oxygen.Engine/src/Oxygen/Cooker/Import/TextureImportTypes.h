//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include <Oxygen/Cooker/Import/HashedBytes.h>
#include <Oxygen/Cooker/api_export.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Data/PakFormat.h>

namespace oxygen::content::import {

//! A channel of a texture's pixels.
enum class TextureChannel : uint8_t {
  kRed = 0,
  kGreen = 1,
  kBlue = 2,
  kAlpha = 3,
};

//! How the value of an opacity map becomes the alpha of a texture.
/*!
 A map of opacity gives its value as it is. A map of transparency, such as a
 classic FBX material's, gives one minus its value scaled by the
 transparency factor beside it. The value is the map's alpha when the map
 has one, else its red, which holds a grey mask.
*/
struct CoverageMapping final {
  //! What scales the map's value.
  float factor = 1.0F;
  //! Whether the map holds transparency, whose complement is the alpha.
  bool inverted = false;

  auto operator==(const CoverageMapping&) const -> bool = default;

  //! The alpha of the map value `value`, both in [0, 1].
  [[nodiscard]] constexpr auto Alpha(const float value) const noexcept -> float
  {
    const auto scaled = factor * value;
    return std::clamp(inverted ? 1.0F - scaled : scaled, 0.0F, 1.0F);
  }
};

//! Content-semantic intent for texture import.
/*!
  Specifies how the texture content should be interpreted during import and
  cooking. This affects mip generation, color space handling, and output format
  selection.

  @note The enum uses `uint8_t` as the underlying type for PAK format
  compatibility and compact serialization.
*/
enum class TextureIntent : uint8_t {
  // clang-format off
  kAlbedo         = 0,   //!< Base color / diffuse albedo (sRGB input expected)
  kNormalTS       = 1,   //!< Tangent-space normal map (linear, XY channels)
  kRoughness      = 2,   //!< Roughness map (linear, single channel)
  kMetallic       = 3,   //!< Metallic map (linear, single channel)
  kAO             = 4,   //!< Ambient occlusion map (linear, single channel)
  kEmissive       = 5,   //!< Emissive color map (sRGB or HDR)
  kOpacity        = 6,   //!< Opacity / alpha mask (linear, single channel)
  kORMPacked      = 7,   //!< Packed ORM: R=AO, G=Roughness, B=Metallic (linear)
  kHdrEnvironment = 8,   //!< HDR environment map (linear float)
  kHdrLightProbe  = 9,   //!< HDR light probe (linear float)
  kData           = 10,  //!< Generic data texture (linear, no special handling)
  kHeightMap      = 11,  //!< Height / displacement map (linear, single channel, high precision)
  // clang-format on
};

static_assert(sizeof(std::underlying_type_t<TextureIntent>) == sizeof(uint8_t),
  "TextureIntent enum must be 8 bits for PAK format compatibility");

//! String representation of enum values in `TextureIntent`.
OXGN_COOK_NDAPI auto to_string(TextureIntent value) -> const char*;

//! Mip chain generation policy.
/*!
  Controls how mip levels are generated during texture cooking.
*/
enum class MipPolicy : uint8_t {
  // clang-format off
  kNone     = 0,  //!< No mip generation (single mip level)
  kFullChain = 1,  //!< Generate full mip chain down to 1x1
  kMaxCount = 2,  //!< Generate up to a specified maximum mip count
  // clang-format on
};

static_assert(sizeof(std::underlying_type_t<MipPolicy>) == sizeof(uint8_t),
  "MipPolicy enum must be 8 bits for PAK format compatibility");

//! String representation of enum values in `MipPolicy`.
OXGN_COOK_NDAPI auto to_string(MipPolicy value) -> const char*;

//! Mip downsample filter kernel selection.
/*!
  Controls the filter kernel used for mip level generation.

  | Filter     | Quality | Performance | Use case |
  |------------|---------|-------------|----------|
  | `kBox`     | Lowest  | Fastest     | Previews, masks |
  | `kKaiser`  | Good    | Moderate    | General-purpose (opt-in) |
  | `kLanczos` | Best    | Slowest     | High-quality final assets, UI, text |
*/
enum class MipFilter : uint8_t {
  // clang-format off
  kBox     = 0,  //!< 2x2 average — fast, slight aliasing on high-frequency content (default)
  kKaiser  = 1,  //!< Kaiser-windowed sinc (alpha=4, width=6) — good quality, opt-in
  kLanczos = 2,  //!< Lanczos-3 (a=3, width=6) — sharpest, minor ringing artifacts
  // clang-format on
};

static_assert(sizeof(std::underlying_type_t<MipFilter>) == sizeof(uint8_t),
  "MipFilter enum must be 8 bits for PAK format compatibility");

//! String representation of enum values in `MipFilter`.
OXGN_COOK_NDAPI auto to_string(MipFilter value) -> const char*;

//! BC7 compression quality tier.
/*!
  Controls the quality vs. speed tradeoff for BC7 block compression.
  Use `kNone` to disable BC7 compression entirely.
*/
enum class Bc7Quality : uint8_t {
  // clang-format off
  kNone    = 0,  //!< No BC7 compression (store uncompressed)
  kFast    = 1,  //!< Fast encoding, lower quality
  kDefault = 2,  //!< Balanced quality and speed
  kHigh    = 3,  //!< High quality, slower encoding
  // clang-format on
};

static_assert(sizeof(std::underlying_type_t<Bc7Quality>) == sizeof(uint8_t),
  "Bc7Quality enum must be 8 bits for PAK format compatibility");

//! String representation of enum values in `Bc7Quality`.
OXGN_COOK_NDAPI auto to_string(Bc7Quality value) -> const char*;

//! HDR content handling policy.
/*!
  Controls how HDR source content, the float values an EXR or Radiance image
  holds, is handled when the output format is not float. A 16-bit UNorm
  source is not HDR: it keeps its precision and is never tonemapped.

  This resolves the chicken-and-egg problem where users don't know if
  source content is HDR until after decoding, but must configure the
  import descriptor before calling CookTexture.

  | Mode           | Behavior |
  |----------------|----------|
  | `kError`       | Fail with kHdrRequiresFloatFormat if HDR→LDR mismatch |
  | `kTonemapAuto` | Automatically tonemap HDR to LDR (no error) |
  | `kKeepFloat`   | Force float output regardless of output_format |
*/
enum class HdrHandling : uint8_t {
  // clang-format off
  kError       = 0,  //!< Error if HDR input with LDR output (strict, explicit)
  kTonemapAuto = 1,  //!< Automatically tonemap HDR→LDR when output is LDR
  kKeepFloat   = 2,  //!< Override output_format to float for HDR content
  // clang-format on
};

static_assert(sizeof(std::underlying_type_t<HdrHandling>) == sizeof(uint8_t),
  "HdrHandling enum must be 8 bits for PAK format compatibility");

//! String representation of enum values in `HdrHandling`.
OXGN_COOK_NDAPI auto to_string(HdrHandling value) -> const char*;

//! A format the cooker stores textures in, and its name in import settings.
struct TextureOutputFormat final {
  Format format = Format::kUnknown;
  std::string_view name;
};

//! Every format the cooker stores textures in, in the order tools list them.
/*!
  The UNorm formats keep up to 16 bits per channel, the float ones HDR
  values. Settings name a format by `name` (`ParseFormat` also accepts the
  `rgba8-srgb` and `bc7-srgb` spellings); the import schemas list the same
  names as `texture_output_format`, which editors offer.
*/
inline constexpr auto kTextureOutputFormats = std::array {
  TextureOutputFormat { .format = Format::kR8UNorm, .name = "r8" },
  TextureOutputFormat { .format = Format::kRG8UNorm, .name = "rg8" },
  TextureOutputFormat { .format = Format::kR16UNorm, .name = "r16" },
  TextureOutputFormat { .format = Format::kRG16UNorm, .name = "rg16" },
  TextureOutputFormat { .format = Format::kRGBA8UNorm, .name = "rgba8" },
  TextureOutputFormat {
    .format = Format::kRGBA8UNormSRGB,
    .name = "rgba8_srgb",
  },
  TextureOutputFormat { .format = Format::kRGBA16UNorm, .name = "rgba16" },
  TextureOutputFormat { .format = Format::kBC7UNorm, .name = "bc7" },
  TextureOutputFormat { .format = Format::kBC7UNormSRGB, .name = "bc7_srgb" },
  TextureOutputFormat { .format = Format::kRGBA16Float, .name = "rgba16f" },
  TextureOutputFormat { .format = Format::kRGBA32Float, .name = "rgba32f" },
};

//! Whether the cooker stores textures in `format`.
[[nodiscard]] constexpr auto IsTextureOutputFormat(const Format format) noexcept
  -> bool
{
  return std::ranges::any_of(
    kTextureOutputFormats, [format](const TextureOutputFormat& output) -> bool {
      return output.format == format;
    });
}

//===----------------------------------------------------------------------===//
// Cooked Texture Types
//===----------------------------------------------------------------------===//

//! Runtime descriptor for a cooked texture (goes into textures.table).
/*!
  Contains all metadata needed by the runtime to create a texture resource.
  This is the in-memory representation that will be serialized into the
  cooked asset.
*/
struct TextureResourceDesc {
  //! Type of texture (2D, 3D, Cube, etc.).
  TextureType texture_type = TextureType::kTexture2D;

  //! Width in pixels at mip 0.
  uint32_t width = 0;

  //! Height in pixels at mip 0.
  uint32_t height = 0;

  //! Depth for 3D textures at mip 0, otherwise 1.
  uint16_t depth = 1;

  //! Number of array layers (6 for cube maps).
  uint16_t array_layers = 1;

  //! Number of mip levels.
  uint16_t mip_levels = 1;

  //! Pixel format of the stored data.
  Format format = Format::kUnknown;

  //! Packing policy identifier (e.g., "d3d12", "tight").
  std::string packing_policy_id;
};

//! Values changed while narrowing float texels to RGBA16Float storage.
/*!
  Half floats cannot hold magnitudes above 65504. Narrowing clamps them to that
  limit, stores non-finite values as zero and, for radiance intents, stores
  negative values as zero. All counts are per component, across every
  subresource.
*/
struct HalfNarrowingStats {
  //! Components clamped to the half-float maximum.
  uint64_t overflowed = 0;

  //! NaN or infinite components stored as zero.
  uint64_t non_finite = 0;

  //! Negative radiance components stored as zero.
  uint64_t negative = 0;

  //! Largest finite component magnitude before narrowing.
  float peak = 0.0F;

  [[nodiscard]] auto Changed() const noexcept -> bool
  {
    return overflowed != 0 || non_finite != 0 || negative != 0;
  }
};

//! Result of cooking a texture.
/*!
  Contains the runtime descriptor and the complete payload bytes including
  header, layout table, and subresource data.

  ### Payload Format

  The payload is structured as:
  1. **Header** (fixed size): TextureResourceDesc serialized
  2. **Layout Table** (variable): SubresourceLayout array
  3. **Subresource Data** (variable): Aligned pixel data for each subresource

  @see TextureResourceDesc, SubresourceLayout
*/
struct CookedTexturePayload {
  //! Runtime descriptor (will be serialized into textures.table).
  TextureResourceDesc desc;

  //! Complete payload bytes (header + layout table + subresource data) and
  //! their SHA-256.
  HashedBytes payload;

  //! Subresource layouts for the payload.
  std::vector<data::pak::render::SubresourceLayout> layouts;

  //! Changes made while narrowing to RGBA16Float; empty for other formats.
  HalfNarrowingStats half_narrowing;
};

} // namespace oxygen::content::import
