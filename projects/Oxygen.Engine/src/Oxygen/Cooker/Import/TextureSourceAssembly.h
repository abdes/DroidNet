//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Cooker/Import/ScratchImage.h>
#include <Oxygen/Cooker/Import/TextureImportError.h>
#include <Oxygen/Cooker/Import/TextureImportTypes.h>
#include <Oxygen/Cooker/api_export.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Serio/ByteBuffer.h>

namespace oxygen::content::import {

//! Cube face identifiers in D3D12/Vulkan face order.
/*!
  Face order corresponds to array layer indices for cube map textures. Faces
  are named by their hardware cube axis: cube space is +Y up and +Z forward,
  while Oxygen is +Z up and -Y forward, so a world direction (x, y, z) is the
  cube direction (x, z, -y) (`space::environment` in Oxygen/Core/Constants.h).
*/
enum class CubeFace : uint8_t {
  // clang-format off
  kPositiveX = 0,  //!< +X face: world +X
  kNegativeX = 1,  //!< -X face: world -X
  kPositiveY = 2,  //!< +Y face: world +Z (up)
  kNegativeY = 3,  //!< -Y face: world -Z (down)
  kPositiveZ = 4,  //!< +Z face: world -Y (forward)
  kNegativeZ = 5,  //!< -Z face: world +Y (back)
  // clang-format on
};

//! String representation of CubeFace enum values.
OXGN_COOK_NDAPI auto to_string(CubeFace face) -> const char*;

//! Identifies a subresource within a multi-source texture.
/*!
  Used to map source image data to a specific location in the assembled texture.

  - For **2D arrays**: set `array_layer` to the layer index
  - For **cube maps**: set `array_layer` to the face index (0-5)
  - For **3D textures**: set `depth_slice` to the slice index
  - For **pre-authored mips**: set `mip_level` to the mip index
*/
struct SubresourceId {
  uint16_t array_layer = 0; //!< Array layer (or cube face index 0-5)
  uint16_t mip_level = 0; //!< Mip level (0 = highest resolution)
  uint16_t depth_slice = 0; //!< Depth slice for 3D textures

  //! Equality comparison.
  [[nodiscard]] auto operator==(const SubresourceId& other) const noexcept
    -> bool = default;
};

//! A single source file mapped to a subresource.
/*!
  Represents one input image (as raw bytes) that will be decoded and placed
  into a specific subresource location in the final assembled texture.
*/
struct TextureSource {
  serio::ByteBuffer bytes; //!< Source file contents (encoded image data)
  SubresourceId subresource; //!< Target subresource location
  std::string source_id; //!< Diagnostic identifier (filename, path)
};

//! Collection of source files for multi-source texture assembly.
/*!
  `TextureSourceSet` maps input files to subresources (array layers, mip levels,
  3D slices). Use this class to assemble cube maps, texture arrays, or 3D
  textures from multiple input images.

  ### Usage Pattern

  ```cpp
  TextureSourceSet sources;

  \/\/ For cube maps:
  sources.AddCubeFace(CubeFace::kPositiveX, LoadFile("sky_px.hdr"),
  "sky_px.hdr"); sources.AddCubeFace(CubeFace::kNegativeX,
  LoadFile("sky_nx.hdr"), "sky_nx.hdr");
  \/\/ ... add remaining faces

  \/\/ For texture arrays:
  sources.AddArrayLayer(0, LoadFile("layer0.png"), "layer0.png");
  sources.AddArrayLayer(1, LoadFile("layer1.png"), "layer1.png");

  \/\/ For 3D textures:
  sources.AddDepthSlice(0, LoadFile("slice0.png"), "slice0.png");
  sources.AddDepthSlice(1, LoadFile("slice1.png"), "slice1.png");
  ```

  @see CookTexture, TextureImportDesc
*/
class TextureSourceSet {
public:
  //! Add a source file with explicit subresource targeting.
  /*!
    @param source The texture source with bytes, subresource ID, and diagnostic
    name
  */
  OXGN_COOK_API void Add(TextureSource source);

  //! Add a source file for a specific array layer.
  /*!
    Convenience overload for texture arrays. Sets `array_layer` in the
    subresource ID.

    @param array_layer Array layer index (0-based)
    @param bytes       Encoded image data
    @param source_id   Diagnostic identifier for error messages
  */
  OXGN_COOK_API void AddArrayLayer(
    uint16_t array_layer, serio::ByteBuffer bytes, std::string source_id);

  //! Add a source file for a specific cube face.
  /*!
    Convenience overload for cube maps. Maps the face to the corresponding
    array layer index.

    @param face      Cube face identifier
    @param bytes     Encoded image data
    @param source_id Diagnostic identifier for error messages
  */
  OXGN_COOK_API void AddCubeFace(
    CubeFace face, serio::ByteBuffer bytes, std::string source_id);

  //! Add a source file for a specific depth slice (3D textures).
  /*!
    Convenience overload for 3D textures. Sets `depth_slice` in the subresource
    ID.

    @param slice_index Depth slice index (0-based)
    @param bytes       Encoded image data
    @param source_id   Diagnostic identifier for error messages
  */
  OXGN_COOK_API void AddDepthSlice(
    uint16_t slice_index, serio::ByteBuffer bytes, std::string source_id);

  //! Add a source file for a specific mip level.
  /*!
    Use this when providing pre-authored mip levels instead of generating them.

    @param array_layer Array layer index (0 for non-array textures)
    @param mip_level   Mip level index (0 = highest resolution)
    @param bytes       Encoded image data
    @param source_id   Diagnostic identifier for error messages
  */
  OXGN_COOK_API void AddMipLevel(uint16_t array_layer, uint16_t mip_level,
    serio::ByteBuffer bytes, std::string source_id);

  //! Get all sources in the set.
  [[nodiscard]] auto Sources() const noexcept -> std::span<const TextureSource>
  {
    return sources_;
  }

  //! Get the number of sources in the set.
  [[nodiscard]] auto Count() const noexcept -> size_t
  {
    return sources_.size();
  }

  //! Check if the set is empty.
  [[nodiscard]] auto IsEmpty() const noexcept -> bool
  {
    return sources_.empty();
  }

  //! Clear all sources from the set.
  OXGN_COOK_API void Clear() noexcept;

  //! Get a specific source by index.
  /*!
    @param index Source index (must be less than Count())
    @return Reference to the source at the given index
    @throws std::out_of_range if index is out of bounds
  */
  OXGN_COOK_NDAPI auto GetSource(size_t index) const -> const TextureSource&;

private:
  std::vector<TextureSource> sources_;
};

//=== Cube Map Assembly Helpers
//===-----------------------------------------===//

//! 3D direction vector for cube face calculations.
struct CubeFaceDirection {
  float x; //!< X component
  float y; //!< Y component
  float z; //!< Z component
};

//! Cube face basis vectors for sampling calculations.
/*!
  Each face has a center direction (where the face points), and right/up vectors
  defining the face's 2D coordinate system for texel lookups.
*/
struct CubeFaceBasis {
  CubeFaceDirection center; //!< Direction at face center (normal)
  CubeFaceDirection right; //!< Right vector (positive U direction)
  CubeFaceDirection up; //!< Up vector (positive V direction)
};

//! Cube face basis vectors for standard GPU cubemap convention.
/*!
  These vectors are the hardware face table that D3D12, OpenGL and Vulkan
  sample with: the cube direction of texel (u, v) of each face.

  ### Hardware Cube Space

  - +Y up, +Z forward, read right-handed like the world (`space::environment`
    in Oxygen/Core/Constants.h): +X lies on the LEFT of a viewer facing +Z.
  - Face array order: +X, -X, +Y, -Y, +Z, -Z.
  - "Right" in the table below is the face's +u direction, the image's right.

  ### Face Definitions

  | Face | Center Direction | Right       | Up          |
  | ---- | ---------------- | ----------- | ----------- |
  | +X   | (+1, 0, 0)       | (0, 0, -1)  | (0, +1, 0)  |
  | -X   | (-1, 0, 0)       | (0, 0, +1)  | (0, +1, 0)  |
  | +Y   | (0, +1, 0)       | (+1, 0, 0)  | (0, 0, -1)  |
  | -Y   | (0, -1, 0)       | (+1, 0, 0)  | (0, 0, +1)  |
  | +Z   | (0, 0, +1)       | (+1, 0, 0)  | (0, +1, 0)  |
  | -Z   | (0, 0, -1)       | (-1, 0, 0)  | (0, +1, 0)  |
*/
// clang-format off
inline constexpr std::array<CubeFaceBasis, kCubeFaceCount> kGpuCubeFaceBases = {{
  // +X: center (+1, 0, 0), right (0, 0, -1), up (0, +1, 0)
  { .center={.x=+1.0F, .y=0.0F, .z=0.0F}, .right={.x=0.0F, .y=0.0F, .z=-1.0F}, .up={.x=0.0F, .y=+1.0F, .z=0.0F} },
  // -X: center (-1, 0, 0), right (0, 0, +1), up (0, +1, 0)
  { .center={.x=-1.0F, .y=0.0F, .z=0.0F}, .right={.x=0.0F, .y=0.0F, .z=+1.0F}, .up={.x=0.0F, .y=+1.0F, .z=0.0F} },
  // +Y (top): center (0, +1, 0), right (+1, 0, 0), up (0, 0, -1)
  { .center={.x=0.0F, .y=+1.0F, .z=0.0F}, .right={.x=+1.0F, .y=0.0F, .z=0.0F}, .up={.x=0.0F, .y=0.0F, .z=-1.0F} },
  // -Y (bottom): center (0, -1, 0), right (+1, 0, 0), up (0, 0, +1)
  { .center={.x=0.0F, .y=-1.0F, .z=0.0F}, .right={.x=+1.0F, .y=0.0F, .z=0.0F}, .up={.x=0.0F, .y=0.0F, .z=+1.0F} },
  // +Z: center (0, 0, +1), right (+1, 0, 0), up (0, +1, 0)
  { .center={.x=0.0F, .y=0.0F, .z=+1.0F}, .right={.x=+1.0F, .y=0.0F, .z=0.0F}, .up={.x=0.0F, .y=+1.0F, .z=0.0F} },
  // -Z: center (0, 0, -1), right (-1, 0, 0), up (0, +1, 0)
  { .center={.x=0.0F, .y=0.0F, .z=-1.0F}, .right={.x=-1.0F, .y=0.0F, .z=0.0F}, .up={.x=0.0F, .y=+1.0F, .z=0.0F} },
},};
// clang-format on

//! Assemble one texture from decoded images, one per subresource.
/*!
  The single owner of multi-source assembly: 2D textures and arrays, cube maps
  and cube arrays, and volumes, each with or without pre-authored mips.
  `images[i]` fills `subresources[i]`; the spans have the same length.

  ### Rules

  - Every image is valid, one 2D surface (one mip, layer and slice), and all
    have one format (`kSourceFormatMismatch`).
  - Mip 0 sets the extent: its width and height, and for a volume its depth,
    the slices at mip 0. Each mip `m` image is `MipExtent(extent, m)`, and a
    volume's mip `m` has `MipExtent(depth, m)` slices (`kDimensionMismatch`).
  - Every layer, mip and slice up to the largest given is filled exactly once
    (`kSubresourceMissing`, `kSubresourceDuplicate`). The mips are at most a
    full chain (`kInvalidMipPolicy`), the layers at most 65535
    (`kArrayLayerCountInvalid`).
  - Only a volume has depth slices (`kDepthInvalidFor2D`), and a volume has
    one layer (`kArrayLayerCountInvalid`).
  - A cube has 6 layers (`kArrayLayerCountInvalid`), and every face of each
    cube given is filled (`kSubresourceMissing`); faces are square
    (`kInvalidDimensions`).
    Faces are authored and stored as `AssembleCubeFromFaces` describes.
  - A `kTexture2D` request with more than one layer is a `kTexture2DArray`.

  @param images The decoded images.
  @param subresources Where each image goes.
  @param type The texture type to assemble: 2D, 2D array, cube, cube array or
    3D (`kUnsupportedFormat` otherwise, and for a format without texels, such
    as a block-compressed one).
  @return The assembled texture, or the first rule it breaks.
*/
OXGN_COOK_NDAPI auto AssembleTexture(std::span<const ScratchImage> images,
  std::span<const SubresourceId> subresources, TextureType type)
  -> Result<ScratchImage, TextureImportError>;

//! Assemble a cube map from 6 individual face images.
/*!
  Combines 6 separate face images into a single `ScratchImage` with
  `texture_type = kTextureCube` and `array_layers = kCubeFaceCount`.

  All face images must have identical dimensions and format.

  Authored faces use the Direct3D left-handed layout. The stored cube reflects
  them across cube-space x = 0 so it reads unmirrored from inside
  (`space::environment`): stored +X takes authored -X and the reverse, and
  every face is mirrored about its vertical axis.

  @param faces Array of 6 authored face images in CubeFace order
         (+X, -X, +Y, -Y, +Z, -Z)
  @return Assembled cube map or error if faces are incompatible

  ### Example

  ```cpp
  std::array<ScratchImage, 6> faces = {
    DecodeToScratchImage(LoadFile("sky_px.hdr")),
    DecodeToScratchImage(LoadFile("sky_nx.hdr")),
    \/\/ ... remaining faces
  };
  auto cube = AssembleCubeFromFaces(faces);
  ```
*/
OXGN_COOK_NDAPI auto AssembleCubeFromFaces(
  std::span<const ScratchImage, kCubeFaceCount> faces)
  -> Result<ScratchImage, TextureImportError>;

//! Options for equirectangular to cube map conversion.
/*!
  Controls the conversion process when generating cube faces from an
  equirectangular (lat-long) panorama image.
*/
struct EquirectToCubeOptions {
  uint32_t face_size = 512; //!< Output face resolution (square)
  MipFilter sample_filter = MipFilter::kKaiser; //!< Sampling filter for quality
};

//! Convert an equirectangular panorama to a cube map.
/*!
  Converts a 2:1 aspect ratio equirectangular (lat-long) panorama image into
  a cube map with 6 faces.

  The conversion samples the panorama for each texel of each cube face,
  computing the appropriate direction vector and mapping to spherical
  coordinates.

  The panorama is RGBA8UNorm, RGBA16UNorm or RGBA32Float (HDR): expand a
  grey decode with `image::format::ToRgba` first. Sampling filters in
  float; the cube keeps the panorama's precision and range: an HDR
  panorama gives an RGBA32Float cube, an 8-bit or 16-bit one, which is not
  HDR, an RGBA8UNorm or RGBA16UNorm cube.

  @param equirect  The equirectangular source image (width should be 2x height)
  @param options   Conversion options controlling face size and sampling filter
  @return Assembled cube map with 6 faces, or `kDecodeFailed` for an invalid
    image, `kUnsupportedFormat` for any other panorama format,
    `kInvalidDimensions` for an aspect far from 2:1 or a zero face size,
    `kSourceTooLarge` for faces whose float cube exceeds an image

  ### Algorithm

  For each face and texel (u, v):
  1. Compute the cube direction (x, y, z) from the face basis and UV
  2. Longitude θ = atan2(-x, z), latitude φ = asin(y)
  3. Map to equirect UV: u = (θ/π + 1)/2, v = 1/2 - φ/π: the centre column
     faces cube +Z (world forward) and u grows toward cube -X, the right of a
     viewer inside (`space::environment`)
  4. Sample equirect image with chosen filter

  ### Example

  ```cpp
  auto hdr = DecodeToScratchImage(LoadFile("environment.hdr"));
  EquirectToCubeOptions opts{ .face_size = 1024 };
  auto cube = ConvertEquirectangularToCube(hdr.value(), opts);
  ```
*/
OXGN_COOK_NDAPI auto ConvertEquirectangularToCube(
  const ScratchImage& equirect, const EquirectToCubeOptions& options)
  -> Result<ScratchImage, TextureImportError>;

//===----------------------------------------------------------------------===//
// Cube Map Layout Detection and Extraction
//===----------------------------------------------------------------------===//

//! Layout of a cube map within a single image.
/*!
  Identifies how 6 cube faces are arranged within a single source image.

  ### Supported Layouts

  | Layout            | Aspect | Face Arrangement                          |
  | ----------------- | ------ | ----------------------------------------- |
  | kHorizontalStrip  | 6:1    | Left-to-right: +X, -X, +Y, -Y, +Z, -Z     |
  | kVerticalStrip    | 1:6    | Top-to-bottom: +X, -X, +Y, -Y, +Z, -Z     |
  | kHorizontalCross  | 4:3    | Standard cross (see diagram below)        |
  | kVerticalCross    | 3:4    | Vertical cross (see diagram below)        |

  ### Cross Layout Diagrams

  **Horizontal Cross (4:3):**
  ```
      [+Y]
  [-X][+Z][+X][-Z]
      [-Y]
  ```

  **Vertical Cross (3:4):**
  ```
      [+Y]
  [-X][+Z][+X]
      [-Y]
      [-Z]
  ```

  @see DetectCubeMapLayout, ExtractCubeFacesFromLayout
*/
enum class CubeMapImageLayout : uint8_t {
  // clang-format off
  kUnknown         = 0,  //!< Cannot detect or invalid layout
  kAuto            = 1,  //!< Auto-detect layout from image dimensions
  kHorizontalStrip = 2,  //!< 6:1 aspect, faces in a row
  kVerticalStrip   = 3,  //!< 1:6 aspect, faces in a column
  kHorizontalCross = 4,  //!< 4:3 aspect, cross arrangement
  kVerticalCross   = 5,  //!< 3:4 aspect, vertical cross arrangement
  // clang-format on
};

//! String representation of CubeMapImageLayout enum values.
OXGN_COOK_NDAPI auto to_string(CubeMapImageLayout layout) -> const char*;

//! Result of cube map layout detection.
/*!
  Contains the detected layout type and computed face size. The face size
  is derived from the image dimensions and is always square.
*/
struct CubeMapLayoutDetection {
  CubeMapImageLayout layout = CubeMapImageLayout::kUnknown; //!< Detected layout
  uint32_t face_size = 0; //!< Size of each square face in pixels
};

//! Detect cube map layout from image dimensions.
/*!
  Analyzes image width and height to determine if they match a known
  cube map layout. All layouts require square faces.

  @param width  Image width in pixels
  @param height Image height in pixels
  @return Detection result, or nullopt if no valid layout detected

  ### Detection Rules

  | Condition                          | Detected Layout     | Face Size |
  | ---------------------------------- | ------------------- | --------- |
  | width == height * 6                | kHorizontalStrip    | height    |
  | height == width * 6                | kVerticalStrip      | width     |
  | width % 4 == 0, height % 3 == 0,   |                     |           |
  |   width/4 == height/3              | kHorizontalCross    | width/4   |
  | width % 3 == 0, height % 4 == 0,   |                     |           |
  |   width/3 == height/4              | kVerticalCross      | width/3   |

  @see ExtractCubeFacesFromLayout
*/
OXGN_COOK_NDAPI auto DetectCubeMapLayout(uint32_t width,
  uint32_t height) noexcept -> std::optional<CubeMapLayoutDetection>;

//! Detect cube map layout from a ScratchImage.
/*!
  Convenience overload that extracts dimensions from the image metadata.

  @param image Source image to analyze
  @return Detection result, or nullopt if no valid layout detected

  @see DetectCubeMapLayout(uint32_t, uint32_t)
*/
OXGN_COOK_NDAPI auto DetectCubeMapLayout(const ScratchImage& image) noexcept
  -> std::optional<CubeMapLayoutDetection>;

//! Extract 6 cube faces from a layout image.
/*!
  Extracts the 6 cube faces from a single image containing all faces arranged
  in one of the supported layouts. The output is a single ScratchImage with
  `texture_type = kTextureCube` and `array_layers = kCubeFaceCount`.

  ### Face Mapping

  All layouts use GPU-standard face ordering: +X, -X, +Y, -Y, +Z, -Z.

  **Strip layouts** assume faces are in this order from left-to-right
  (horizontal) or top-to-bottom (vertical).

  **Cross layouts** use standard cube map cross conventions:
  - Center face is +Z (front)
  - Adjacent faces are -X (left), +X (right), +Y (top), -Y (bottom)
  - Opposite face is -Z (back)

  These are authored faces in the Direct3D left-handed layout; they are stored
  reflected across cube-space x = 0, as `AssembleCubeFromFaces` stores them.

  @param layout_image Source image containing all 6 faces
  @param layout       Layout type (must not be kUnknown)
  @return Assembled cube map ScratchImage on success, or error

  @note This function handles format-independent extraction. The pixel format
        of the output matches the input.

  @see DetectCubeMapLayout, AssembleCubeFromFaces
*/
OXGN_COOK_NDAPI auto ExtractCubeFacesFromLayout(
  const ScratchImage& layout_image, CubeMapImageLayout layout)
  -> Result<ScratchImage, TextureImportError>;

//! Extract cube faces with automatic layout detection.
/*!
  Convenience function that detects the layout and extracts faces in one call.

  @param layout_image Source image containing all 6 faces
  @return Assembled cube map ScratchImage on success, or error if layout
          cannot be detected or extraction fails

  @see DetectCubeMapLayout, ExtractCubeFacesFromLayout
*/
OXGN_COOK_NDAPI auto ExtractCubeFacesFromLayout(
  const ScratchImage& layout_image) -> Result<ScratchImage, TextureImportError>;

} // namespace oxygen::content::import
