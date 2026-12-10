//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include <Oxygen/Cooker/api_export.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>

namespace oxygen::content::import {

//! Non-owning view into a single 2D surface (one mip of one array layer).
/*!
  `ImageView` provides read-only access to pixel data for a single subresource.
  It is a lightweight view type that does not own the underlying memory.

  ### Usage Pattern

  ```cpp
  ScratchImage scratch = ...;
  ImageView view = scratch.GetImage(0, 0); \/\/ layer 0, mip 0
  // Access pixel data via view.pixels
  ```

  @see ScratchImage
*/
struct ImageView {
  //! Width of the image in pixels.
  uint32_t width = 0;

  //! Height of the image in pixels.
  uint32_t height = 0;

  //! Pixel format of the image data.
  Format format = Format::kUnknown;

  //! Row pitch in bytes (may include padding for alignment).
  uint32_t row_pitch_bytes = 0;

  //! View into the pixel data buffer.
  /*!
    Size equals `row_pitch_bytes * height` for uncompressed formats.
  */
  std::span<const std::byte> pixels;
};

//! Metadata describing a ScratchImage's properties.
/*!
  Contains the complete description of a texture's properties including
  dimensions, format, and subresource counts.
*/
struct ScratchImageMeta {
  //! Type of texture (2D, 3D, Cube, etc.).
  TextureType texture_type = TextureType::kTexture2D;

  //! Base width in pixels (mip 0).
  uint32_t width = 0;

  //! Base height in pixels (mip 0).
  uint32_t height = 0;

  //! Depth for 3D textures (mip 0), otherwise 1.
  uint16_t depth = 1;

  //! Number of array layers (1 for non-arrays, 6 for cubemaps).
  uint16_t array_layers = 1;

  //! Number of mip levels.
  uint16_t mip_levels = 1;

  //! Pixel format.
  Format format = Format::kUnknown;
};

//! One depth slice of one subresource of a ScratchImage.
struct SliceIndex {
  uint16_t array_layer = 0; //!< Array layer index.
  uint16_t mip_level = 0; //!< Mip level index.
  uint32_t slice = 0; //!< Depth slice within the mip; 0 for 2D surfaces.
};

//! Owning container for texture data (all mips, all layers).
/*!
  `ScratchImage` is the in-memory representation of a texture during import
  and cooking. It owns the pixel data and provides access to individual
  subresources via `GetImage()`.

  Inspired by DirectXTex's `ScratchImage`, but adapted for Oxygen's needs.

  ### Key Features

  - **Owns pixel data**: All pixel bytes are stored in a contiguous buffer
  - **Subresource access**: `GetImage(layer, mip)` returns an `ImageView`
  - **Mip chain support**: Stores full mip chains with computed dimensions

  ### Usage Pattern

  ```cpp
  \/\/ Decoders produce a ScratchImage with one mip
  ScratchImage scratch = DecodeToScratchImage(bytes, options);

  \/\/ Access metadata
  const auto& meta = scratch.Meta();

  \/\/ Access specific subresource
  ImageView mip0 = scratch.GetImage(0, 0);
  ```

  ### Subresource Ordering

  Subresources are stored in the order: layer 0 mips 0..N-1, layer 1 mips
  0..N-1, ... Use `ComputeSubresourceIndex(layer, mip)` to compute the linear
  index.

  @see ImageView, ScratchImageMeta
*/
class ScratchImage {
public:
  //! Default constructor creates an empty (invalid) image.
  ScratchImage() = default;

  //! Move constructor.
  ScratchImage(ScratchImage&&) noexcept = default;

  //! Move assignment.
  auto operator=(ScratchImage&&) noexcept -> ScratchImage& = default;

  //! Copy is explicitly disabled to prevent accidental large copies.
  ScratchImage(const ScratchImage&) = delete;

  //! Copy assignment is explicitly disabled.
  auto operator=(const ScratchImage&) -> ScratchImage& = delete;

  //! Destructor.
  ~ScratchImage() = default;

  //! The most bytes a ScratchImage holds: its offsets and pitches are 32-bit,
  //! as a cooked texture's are.
  static constexpr uint64_t kMaxBytes = std::numeric_limits<uint32_t>::max();

  //=== Static Helpers ===----------------------------------------------------//

  //! Compute the linear subresource index.
  /*!
    Subresources are ordered: layer 0 mips 0..N-1, layer 1 mips 0..N-1, ...

    @param array_layer  Array layer index
    @param mip_level    Mip level index
    @param mip_levels   Total number of mip levels
    @return Linear index into subresource array
  */
  [[nodiscard]] static constexpr auto ComputeSubresourceIndex(
    uint16_t array_layer, uint16_t mip_level, uint16_t mip_levels) noexcept
    -> uint32_t
  {
    return (static_cast<uint32_t>(array_layer) * mip_levels) + mip_level;
  }

  //! Whether a 2D image of `width` x `height` texels of `format` fits a
  //! ScratchImage: neither extent is zero and it takes at most `kMaxBytes`.
  /*!
    Decoders check this before they allocate, so an image file cannot choose
    how much memory its decode takes.
  */
  OXGN_COOK_NDAPI static auto CanHold(
    uint32_t width, uint32_t height, Format format) noexcept -> bool;

  //=== Factory Methods ===---------------------------------------------------//

  //! Create and initialize a ScratchImage with the specified metadata.
  /*!
    Allocates storage for all subresources and initializes internal layout.
    Pixel data is zero-initialized.

    @param meta Metadata describing the texture
    @return Initialized ScratchImage, or empty if allocation fails or its
      storage exceeds the 4 GiB its 32-bit offsets address
  */
  OXGN_COOK_NDAPI static auto Create(const ScratchImageMeta& meta)
    -> ScratchImage;

  //! Create a ScratchImage from existing pixel data (single mip, single layer).
  /*!
    Takes ownership of the provided pixel data. Used by decoders to wrap
    decoded image data.

    @param width         Image width in pixels
    @param height        Image height in pixels
    @param format        Pixel format
    @param row_pitch     Row pitch in bytes
    @param pixel_data    Pixel data (moved into the ScratchImage)
    @return Initialized ScratchImage, or empty when the image does not fit
      (`CanHold`), `row_pitch` is shorter than a row of `width` texels, or
      `pixel_data` is shorter than `height` rows of `row_pitch` bytes
  */
  OXGN_COOK_NDAPI static auto CreateFromData(uint32_t width, uint32_t height,
    Format format, uint32_t row_pitch, std::vector<std::byte> pixel_data)
    -> ScratchImage;

  //=== Accessors
  //===----------------------------------------------------------//

  //! Get the texture metadata.
  [[nodiscard]] auto Meta() const noexcept -> const ScratchImageMeta&
  {
    return meta_;
  }

  //! Check if the image is valid (has allocated data).
  [[nodiscard]] auto IsValid() const noexcept -> bool
  {
    return !storage_.empty() && meta_.width > 0 && meta_.height > 0;
  }

  //! Get a view to a specific subresource.
  /*!
    A volume's subresource holds every depth slice of its mip, one after
    another; its `pixels` span them all. Use `GetSlice()` for one slice.

    @param array_layer Array layer index (0 for non-array textures)
    @param mip_level   Mip level index (0 = highest resolution)
    @return ImageView for the specified subresource
  */
  OXGN_COOK_NDAPI auto GetImage(uint16_t array_layer, uint16_t mip_level) const
    -> ImageView;

  //! Get mutable access to a specific subresource's pixel data, every depth
  //! slice of it.
  /*!
    @param array_layer Array layer index
    @param mip_level   Mip level index
    @return Mutable span of pixel data
  */
  OXGN_COOK_NDAPI auto GetMutablePixels(
    uint16_t array_layer, uint16_t mip_level) -> std::span<std::byte>;

  //! The depth slices of mip `mip_level`: 1 for everything but a volume.
  OXGN_COOK_NDAPI auto SliceCount(uint16_t mip_level) const noexcept
    -> uint32_t;

  //! Get a view to one depth slice of a subresource, a 2D surface.
  /*!
    @param at The slice; its `slice` is below `SliceCount(at.mip_level)`
    @return ImageView for the slice
  */
  OXGN_COOK_NDAPI auto GetSlice(const SliceIndex& at) const -> ImageView;

  //! Get mutable access to one depth slice of a subresource.
  OXGN_COOK_NDAPI auto GetMutableSlice(const SliceIndex& at)
    -> std::span<std::byte>;

  //! Get the total number of subresources.
  [[nodiscard]] auto GetSubresourceCount() const noexcept -> uint32_t
  {
    if (storage_.empty()) {
      return 0;
    }
    return static_cast<uint32_t>(meta_.array_layers) * meta_.mip_levels;
  }

  //! Get the total size of pixel data in bytes.
  [[nodiscard]] auto GetTotalSizeBytes() const noexcept -> size_t
  {
    return storage_.size();
  }

private:
  //! Internal subresource layout descriptor.
  struct SubresourceInfo {
    uint32_t offset = 0; //!< Offset into storage_
    uint32_t row_pitch = 0; //!< Row pitch in bytes
    uint32_t width = 0; //!< Width at this mip level
    uint32_t height = 0; //!< Height at this mip level
  };

  ScratchImageMeta meta_;
  std::vector<std::byte> storage_;
  std::vector<SubresourceInfo> subresources_;
};

} // namespace oxygen::content::import
