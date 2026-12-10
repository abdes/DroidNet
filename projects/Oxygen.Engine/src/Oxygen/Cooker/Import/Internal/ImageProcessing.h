//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstdint>

#include <Oxygen/Cooker/Import/ScratchImage.h>
#include <Oxygen/Cooker/Import/TextureImportTypes.h>
#include <Oxygen/Cooker/api_export.h>
#include <Oxygen/Core/Types/Format.h>

namespace oxygen::content::import {

//===----------------------------------------------------------------------===//
// image::color - Color Space Conversion Utilities
//===----------------------------------------------------------------------===//

namespace image::color {

  //! Convert a single sRGB component to linear space.
  /*!
    Applies the sRGB transfer function inverse:
    - For values <= 0.04045: linear = sRGB / 12.92
    - For values > 0.04045: linear = ((sRGB + 0.055) / 1.055)^2.4

    @param srgb sRGB component value in [0, 1]
    @return Linear component value
  */
  OXGN_COOK_NDAPI auto SrgbToLinear(float srgb) noexcept -> float;

  //! Convert a single linear component to sRGB space.
  /*!
    Applies the sRGB transfer function:
    - For values <= 0.0031308: sRGB = linear * 12.92
    - For values > 0.0031308: sRGB = 1.055 * linear^(1/2.4) - 0.055

    @param linear Linear component value in [0, 1]
    @return sRGB component value
  */
  OXGN_COOK_NDAPI auto LinearToSrgb(float linear) noexcept -> float;

  //! Convert RGBA from sRGB to linear space (alpha unchanged).
  /*!
    @param rgba sRGB RGBA values, each in [0, 1]
    @return Linear RGBA values
  */
  OXGN_COOK_NDAPI auto SrgbToLinear(std::array<float, 4> rgba) noexcept
    -> std::array<float, 4>;

  //! Convert RGBA from linear to sRGB space (alpha unchanged).
  /*!
    @param rgba Linear RGBA values, each in [0, 1]
    @return sRGB RGBA values
  */
  OXGN_COOK_NDAPI auto LinearToSrgb(std::array<float, 4> rgba) noexcept
    -> std::array<float, 4>;

  //! Convert an entire ScratchImage from sRGB to linear space.
  /*!
    Operates in-place on a working-format image (RGBA32Float or RGBA8UNorm).
    Alpha channel is preserved unchanged.

    @param image Image to convert (modified in-place)
  */
  OXGN_COOK_API void ConvertSrgbToLinear(ScratchImage& image);

  //! Convert an entire ScratchImage from linear to sRGB space.
  /*!
    Operates in-place on a working-format image (RGBA32Float or RGBA8UNorm).
    Alpha channel is preserved unchanged.

    @param image Image to convert (modified in-place)
  */
  OXGN_COOK_API void ConvertLinearToSrgb(ScratchImage& image);

} // namespace image::color

//===----------------------------------------------------------------------===//
// image::format - Working and Storage Format Conversion
//===----------------------------------------------------------------------===//

namespace image::format {

  //! Whether the cook stages process `format`: RGBA8UNorm or RGBA32Float.
  OXGN_COOK_NDAPI auto IsWorkingFormat(Format format) noexcept -> bool;

  //! Whether `format` holds 16-bit UNorm channels: R16UNorm, RG16UNorm or
  //! RGBA16UNorm.
  OXGN_COOK_NDAPI auto IsUNorm16(Format format) noexcept -> bool;

  //! `image` with red, green, blue and alpha, at its own precision.
  /*!
    An RGBA8UNorm, RGBA16UNorm or RGBA32Float image is returned as is. A grey
    image a decoder kept in its one channel (R8UNorm, R16UNorm), or with its
    alpha in a second (RG8UNorm, RG16UNorm), becomes RGBA8UNorm or
    RGBA16UNorm: the grey fills red, green and blue, and alpha is opaque or
    the image's own. A 16-bit image keeps its 16 bits, so it is never
    mistaken for a float, HDR one.

    @return The RGBA image, or an invalid image for any other format
  */
  OXGN_COOK_NDAPI auto ToRgba(ScratchImage&& image) -> ScratchImage;

  //! `image` in a working format.
  /*!
    `image` as ToRgba makes it; a 16-bit image then becomes RGBA32Float in
    [0, 1], so the stages process it without losing its precision.

    @return The image in a working format, or an invalid image for any other
      format
  */
  OXGN_COOK_NDAPI auto ToWorkingFormat(ScratchImage&& image) -> ScratchImage;

  //! An RGBA32Float `image` as RGBA8UNorm, each channel clamped to [0, 1].
  /*! @return The converted image, or an invalid image for any other format */
  OXGN_COOK_NDAPI auto ToRgba8(const ScratchImage& image) -> ScratchImage;

  //! An RGBA8 (UNorm or UNormSRGB storage) or RGBA16UNorm `image` as
  //! RGBA32Float in [0, 1].
  /*! @return The converted image, or an invalid image for any other format */
  OXGN_COOK_NDAPI auto ToFloat32(const ScratchImage& image) -> ScratchImage;

  //! A working-format `image` in the UNorm `format` R8UNorm, RG8UNorm,
  //! R16UNorm, RG16UNorm or RGBA16UNorm: its first one, two or four
  //! channels, each clamped to [0, 1].
  /*!
    @return The converted image, or an invalid image when `image` is not in a
      working format or `format` is not one of these
  */
  OXGN_COOK_NDAPI auto ToUNormChannels(const ScratchImage& image, Format format)
    -> ScratchImage;

} // namespace image::format

//===----------------------------------------------------------------------===//
// image::hdr - HDR Processing Utilities
//===----------------------------------------------------------------------===//

namespace image::hdr {

  //! Apply exposure adjustment to HDR pixel values.
  /*!
    Multiplies RGB by 2^exposure. Alpha is unchanged.

    @param rgba RGBA pixel values
    @param exposure Exposure value in stops (EV)
    @return Exposure-adjusted RGBA values
  */
  OXGN_COOK_NDAPI auto ApplyExposure(
    std::array<float, 4> rgba, float exposure) noexcept -> std::array<float, 4>;

  //! Apply ACES fitted tonemapping to HDR pixel values.
  /*!
    Uses the fitted ACES curve from Krzysztof Narkowicz:
    https://knarkowicz.wordpress.com/2016/01/06/aces-filmic-tone-mapping-curve/

    @param rgba Linear HDR RGBA values
    @return Tonemapped LDR RGBA values in [0, 1]
  */
  OXGN_COOK_NDAPI auto AcesTonemap(std::array<float, 4> rgba) noexcept
    -> std::array<float, 4>;

  //! Bake HDR image to LDR using exposure and tonemapping.
  /*!
    Pipeline: exposure adjustment → ACES tonemap → quantize to 8-bit

    @param hdr_image  HDR image (RGBA32Float)
    @param exposure   Exposure value in stops (EV)
    @return LDR image (RGBA8UNorm), or an invalid image when `hdr_image` is
      not RGBA32Float
  */
  OXGN_COOK_NDAPI auto BakeToLdr(const ScratchImage& hdr_image, float exposure)
    -> ScratchImage;

} // namespace image::hdr

//===----------------------------------------------------------------------===//
// image::mip - Mip Generation and Filter Kernels
//===----------------------------------------------------------------------===//

namespace image::mip {

  //! Compute modified Bessel function of the first kind, order 0.
  /*!
    Used for Kaiser window computation.

    @param x Input value
    @return I0(x)
  */
  OXGN_COOK_NDAPI auto BesselI0(float x) noexcept -> float;

  //! Compute Kaiser window value.
  /*!
    @param x     Position in [-1, 1]
    @param alpha Shape parameter (higher = sharper cutoff)
    @return Window value
  */
  OXGN_COOK_NDAPI auto KaiserWindow(float x, float alpha) noexcept -> float;

  //! The Lanczos-3 kernel at `x`: a sinc windowed by a sinc three lobes
  //! wide, zero beyond them.
  OXGN_COOK_NDAPI auto LanczosKernel(float x) noexcept -> float;

  //! Generate a mip chain for every layer of `source`.
  /*!
    Each mip is filtered from the one above it, across its width, height
    and, for a volume, depth. The filter averages the values it is given, so
    a colour source must already be linear light.

    @param source      Source image (single mip, working format)
    @param filter      Mip filter to use
    @param target_mip_levels Number of mip levels to generate (0 for full chain)
    @return New ScratchImage with mip chain, or an invalid image when `source`
      has more than one mip or is not in a working format
  */
  OXGN_COOK_NDAPI auto GenerateChain(const ScratchImage& source,
    MipFilter filter, uint32_t target_mip_levels = 0) -> ScratchImage;

} // namespace image::mip

//===----------------------------------------------------------------------===//
// image::content - Content-Specific Processing
//===----------------------------------------------------------------------===//

namespace image::content {

  //! Renormalize a normal map texel to unit length.
  /*!
    Unpacks from [0,1] to [-1,1], normalizes, repacks to [0,1].

    @param rgba RGBA values with normal in RGB
    @return Renormalized RGBA values
  */
  OXGN_COOK_NDAPI auto RenormalizeNormal(std::array<float, 4> rgba) noexcept
    -> std::array<float, 4>;

  //! Generate mip chain for a normal map with optional renormalization.
  /*!
    Uses box filter for averaging, then renormalizes each texel.

    @param source      Source normal map (single mip)
    @param renormalize Whether to renormalize after filtering
    @param target_mip_levels Number of mip levels to generate (0 for full chain)
    @return New ScratchImage with mip chain
  */
  OXGN_COOK_NDAPI auto GenerateNormalMapMips(const ScratchImage& source,
    bool renormalize, uint32_t target_mip_levels = 0) -> ScratchImage;

  //! Flip the green channel of a normal map.
  /*!
    Converts between OpenGL (Y-up) and DirectX (Y-down) conventions.
    Operates in-place.

    @param image Normal map image (modified in-place)
  */
  OXGN_COOK_API void FlipNormalGreen(ScratchImage& image);

  //! Moves a single-value map stored in `channel` into red.
  /*!
    Copies `channel` into the red, green and blue channels and makes alpha
    opaque. Operates in-place on an RGBA8 or RGBA32Float image.

    @param image Single-value map (modified in-place)
    @param channel The channel that holds the value
  */
  OXGN_COOK_API void MoveValueToRed(
    ScratchImage& image, TextureChannel channel);

  //! The channel of the opacity map `coverage` that holds its value: its
  //! alpha when a texel is not opaque, else its red, which holds a grey mask.
  OXGN_COOK_NDAPI auto CoverageChannel(const ScratchImage& coverage)
    -> TextureChannel;

  //! Replaces the alpha of `image` with the coverage `coverage` holds.
  /*!
    Gives a colour image the coverage another image holds, such as the
    opacity map a model gives apart from its base colour: `mapping` turns
    the value of its `CoverageChannel` into alpha. Both are single 2D RGBA8,
    RGBA16UNorm or RGBA32Float images of the same size; the colour channels
    of `image` are kept.

    @param image Colour image (modified in-place)
    @param coverage The image that holds the coverage
    @param mapping How the coverage value becomes alpha
    @return False, leaving `image` unchanged, when the images differ in size
      or either is not a single 2D RGBA8, RGBA16UNorm or RGBA32Float image.
  */
  OXGN_COOK_NDAPI auto ReplaceAlpha(ScratchImage& image,
    const ScratchImage& coverage, const CoverageMapping& mapping) -> bool;

} // namespace image::content

} // namespace oxygen::content::import
