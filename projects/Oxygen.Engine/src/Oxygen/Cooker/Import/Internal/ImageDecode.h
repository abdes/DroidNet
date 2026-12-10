//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Cooker/Import/ScratchImage.h>
#include <Oxygen/Cooker/Import/TextureImportError.h>
#include <Oxygen/Cooker/api_export.h>
#include <Oxygen/Serio/ByteBuffer.h>

namespace oxygen::content::import {

//! Reads the whole image file `path` into a buffer.
/*!
 @return The bytes; `kFileNotFound` when no file is there, `kSourceTooLarge`
         when it holds more than `kDefaultMaxSourceBytes`, `kFileReadFailed`
         when it is empty or cannot be read.
*/
OXGN_COOK_NDAPI auto ReadImageFile(const std::filesystem::path& path)
  -> Result<serio::ByteBuffer, TextureImportError>;

//=== Unified ScratchImage Decode API ===-------------------------------------//

//! Options for the unified image decoder.
/*!
  Controls decoding behavior including Y-flip, channel expansion, and
  format hints.

  @see DecodeToScratchImage
*/
struct DecodeOptions {
  //! Flip image vertically during decode (common for OpenGL textures).
  bool flip_y = false;

  //! Force RGBA output (expand grayscale/RGB to 4 channels).
  bool force_rgba = true;

  //! Optional file extension hint (e.g., ".exr", ".hdr") for format detection.
  /*!
    When provided, helps the decoder select the appropriate backend.
    Include the leading dot. Case-insensitive.
  */
  std::string extension_hint;
};

//! Check if a byte buffer appears to contain EXR data.
/*!
  Detects the OpenEXR magic number (0x76, 0x2F, 0x31, 0x01).

  @param bytes Input data to check (at least 4 bytes recommended)
  @return True if the data appears to be EXR format
*/
OXGN_COOK_NDAPI auto IsExrSignature(std::span<const std::byte> bytes) noexcept
  -> bool;

//! Check if a byte buffer appears to contain Radiance HDR data.
/*!
  Detects the Radiance HDR signature ("#?RADIANCE" or "#?RGBE").

  @param bytes Input data to check
  @return True if the data appears to be HDR format
*/
OXGN_COOK_NDAPI auto IsHdrSignature(std::span<const std::byte> bytes) noexcept
  -> bool;

//! Check if the input data is a high dynamic range format.
/*!
  Returns true for EXR and Radiance HDR formats.

  @param bytes       Input data to check
  @param extension   Optional file extension hint (e.g., ".exr", ".hdr")
  @return True if the data is HDR format
*/
OXGN_COOK_NDAPI auto IsHdrFormat(std::span<const std::byte> bytes,
  std::string_view extension = {}) noexcept -> bool;

//! Decode an image from memory into a ScratchImage.
/*!
  Unified entry point for all supported image formats:
  - **EXR**: Decoded via tinyexr to RGBA32Float
  - **HDR (Radiance)**: Decoded via stb_image to RGBA32Float
  - **WebP**: Still images decoded via libwebp to RGBA8UNorm
  - **KTX2**: Basis Universal (ETC1S, UASTC) textures transcoded via libktx
    to RGBA8UNorm, base level only; other KTX2 encodings, arrays, cube maps
    and volumes are refused
  - **DDS**: BC1 to BC5 and 32-bit RGBA, base level only, to RGBA8UNorm; see
    `DecodeDdsToScratchImage`
  - **PNG**: Decoded via libspng, tRNS transparency applied; grey keeps
    one channel, or two with alpha or transparency, unless `force_rgba`;
    everything else is RGBA
  - **Other LDR formats** (JPEG, BMP, TGA, PSD, PNM, ...): Decoded via
    stb_image; grey keeps one or two channels unless `force_rgba`,
    everything else is RGBA

  A 16-bit PNG, PSD or PNM image keeps its 16 bits: R16UNorm, RG16UNorm or
  RGBA16UNorm where an 8-bit one is R8UNorm, RG8UNorm or RGBA8UNorm. Only
  EXR and Radiance images decode to float, so only they are HDR.

  Format detection order:
  1. EXR signature, or the `.exr` extension hint
  2. HDR signature, or the `.hdr` extension hint
  3. WebP, KTX2, DDS and PNG signatures
  4. Any other image stb_image recognizes

  Every decoder reads the image's extent from its header and refuses one a
  ScratchImage cannot hold (`ScratchImage::CanHold`) before it allocates. The
  decoded image is top row first; `flip_y` reverses its rows.

  @param bytes   Input image data
  @param options Decode options (flip, force RGBA, extension hint)
  @return ScratchImage on success; `kCorruptedData` for empty or malformed
          input, `kSourceTooLarge` for more bytes than the decoders read,
          `kInvalidDimensions` for an empty or too large extent, or the
          decoder's own error
*/
OXGN_COOK_NDAPI auto DecodeToScratchImage(
  std::span<const std::byte> bytes, const DecodeOptions& options = {})
  -> Result<ScratchImage, TextureImportError>;

//! Decode an image file into a ScratchImage.
/*!
  Reads the file and delegates to the memory-based decoder.
  The file extension is used as a format hint.

  @param path    Path to the image file
  @param options Decode options (flip, force RGBA)
  @return ScratchImage on success, or TextureImportError on failure
*/
OXGN_COOK_NDAPI auto DecodeToScratchImage(
  const std::filesystem::path& path, const DecodeOptions& options = {})
  -> Result<ScratchImage, TextureImportError>;

} // namespace oxygen::content::import
