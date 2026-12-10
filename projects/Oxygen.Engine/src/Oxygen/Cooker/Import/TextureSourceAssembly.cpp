//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Cooker/Import/IAsyncFileReader.h>
#include <Oxygen/Cooker/Import/Internal/ImageProcessing.h>
#include <Oxygen/Cooker/Import/Internal/TextureSourceAssembly_internal.h>
#include <Oxygen/Cooker/Import/ScratchImage.h>
#include <Oxygen/Cooker/Import/TextureImportError.h>
#include <Oxygen/Cooker/Import/TextureImportTypes.h>
#include <Oxygen/Cooker/Import/TextureSourceAssembly.h>
#include <Oxygen/Core/Detail/FormatUtils.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Serio/ByteBuffer.h>
#include <Oxygen/Serio/Error.h>

namespace oxygen::content::import {

namespace {

  struct CubeFaceSuffixSet {
    std::array<std::string_view, kCubeFaceCount> suffixes;
  };

  // clang-format off
  inline constexpr std::array<CubeFaceSuffixSet, 3> kCubeFaceSuffixSets = {{
    {{ "_px", "_nx", "_py", "_ny", "_pz", "_nz" }},
    {{ "_posx", "_negx", "_posy", "_negy", "_posz", "_negz" }},
    {{ "_right", "_left", "_top", "_bottom", "_front", "_back" }},
  },};
  // clang-format on

  [[nodiscard]] auto EndsWithI(
    std::string_view str, std::string_view suffix) noexcept -> bool
  {
    if (suffix.size() > str.size()) {
      return false;
    }
    const auto start = str.size() - suffix.size();
    for (size_t i = 0; i < suffix.size(); ++i) {
      const auto ch_str = static_cast<char>(
        std::tolower(static_cast<unsigned char>(str.at(start + i))));
      const auto ch_suf = static_cast<char>(
        std::tolower(static_cast<unsigned char>(suffix.at(i))));
      if (ch_str != ch_suf) {
        return false;
      }
    }
    return true;
  }

  [[nodiscard]] auto StripFaceSuffix(std::string_view stem,
    const std::array<std::string_view, kCubeFaceCount>& suffixes) -> std::string
  {
    for (const auto suffix : suffixes) {
      if (EndsWithI(stem, suffix)) {
        return std::string(stem.substr(0, stem.size() - suffix.size()));
      }
    }
    return std::string(stem);
  }

} // namespace

//=== CubeFace to_string
//===-------------------------------------------------===//

auto to_string(const CubeFace face) -> const char*
{
  switch (face) {
  case CubeFace::kPositiveX:
    return "PositiveX";
  case CubeFace::kNegativeX:
    return "NegativeX";
  case CubeFace::kPositiveY:
    return "PositiveY";
  case CubeFace::kNegativeY:
    return "NegativeY";
  case CubeFace::kPositiveZ:
    return "PositiveZ";
  case CubeFace::kNegativeZ:
    return "NegativeZ";
  }
  return "Unknown";
}

detail::CubeFaceSearch::CubeFaceSearch(const std::filesystem::path& source)
  : parent_(source.parent_path())
  , stem_(source.stem().string())
  , extension_(source.extension().string())
{
  UpdateCandidate();
}

auto detail::CubeFaceSearch::UpdateCandidate() -> void
{
  if (face_ == kCubeFaceCount || suffix_set_ == kCubeFaceSuffixSets.size()) {
    candidate_.clear();
    return;
  }
  const auto& suffixes = kCubeFaceSuffixSets.at(suffix_set_).suffixes;
  const auto base = StripFaceSuffix(stem_, suffixes);
  candidate_ = parent_ / (base + std::string(suffixes.at(face_)) + extension_);
}

auto detail::CubeFaceSearch::Observe(const bool present) -> void
{
  if (present) {
    paths_.at(face_) = candidate_;
    ++face_;
  } else {
    face_ = 0;
    ++suffix_set_;
  }
  UpdateCandidate();
}

auto detail::CubeFaceSearch::TakeResult() && -> std::optional<CubeFacePaths>
{
  if (face_ == kCubeFaceCount) {
    return std::move(paths_);
  }
  return std::nullopt;
}

auto detail::DiscoverCubeFacePaths(const std::filesystem::path& path,
  IAsyncFileReader& reader) -> co::Co<Result<CubeFacePaths>>
{
  auto search = CubeFaceSearch(path);
  while (!search.Candidate().empty()) {
    const auto exists = co_await reader.Exists(search.Candidate());
    if (!exists.has_value()) {
      co_return Err(exists.error());
    }
    search.Observe(exists.value());
  }
  auto paths = std::move(search).TakeResult();
  if (paths.has_value()) {
    co_return Ok(std::move(*paths));
  }
  // No complete cubemap face set was found for `path`.
  co_return Err(serio::make_error_code(serio::Error::kNotFound));
}

//=== TextureSourceSet Implementation
//===-----------------------------------===//

void TextureSourceSet::Add(TextureSource source)
{
  sources_.push_back(std::move(source));
}

void TextureSourceSet::AddArrayLayer(
  const uint16_t array_layer, serio::ByteBuffer bytes, std::string source_id)
{
  sources_.push_back(TextureSource{
    .bytes = std::move(bytes),
    .subresource = SubresourceId{
      .array_layer = array_layer,
      .mip_level = 0,
      .depth_slice = 0,
    },
    .source_id = std::move(source_id),
  });
}

void TextureSourceSet::AddCubeFace(
  const CubeFace face, serio::ByteBuffer bytes, std::string source_id)
{
  const auto face_index = static_cast<uint16_t>(face);
  sources_.push_back(TextureSource{
    .bytes = std::move(bytes),
    .subresource = SubresourceId{
      .array_layer = face_index,
      .mip_level = 0,
      .depth_slice = 0,
    },
    .source_id = std::move(source_id),
  });
}

void TextureSourceSet::AddDepthSlice(
  const uint16_t slice_index, serio::ByteBuffer bytes, std::string source_id)
{
  sources_.push_back(TextureSource{
    .bytes = std::move(bytes),
    .subresource = SubresourceId{
      .array_layer = 0,
      .mip_level = 0,
      .depth_slice = slice_index,
    },
    .source_id = std::move(source_id),
  });
}

void TextureSourceSet::AddMipLevel(const uint16_t array_layer,
  const uint16_t mip_level, serio::ByteBuffer bytes, std::string source_id)
{
  sources_.push_back(TextureSource{
    .bytes = std::move(bytes),
    .subresource = SubresourceId{
      .array_layer = array_layer,
      .mip_level = mip_level,
      .depth_slice = 0,
    },
    .source_id = std::move(source_id),
  });
}

void TextureSourceSet::Clear() noexcept { sources_.clear(); }

auto TextureSourceSet::GetSource(const size_t index) const
  -> const TextureSource&
{
  if (index >= sources_.size()) {
    throw std::out_of_range("TextureSourceSet index out of range");
  }
  return sources_.at(index);
}

//=== Cube Map Assembly Helpers
//===------------------------------------------===//

namespace {

  //! Normalized texture-space coordinates; (0,0) is the top-left corner.
  struct TexCoord {
    float u;
    float v;
  };

  //! Pixel dimensions of an image and the bytes between its rows.
  struct ImageExtent {
    uint32_t width;
    uint32_t height;
    uint32_t row_pitch_bytes;
  };

  //! Read one RGBA32F pixel (16 bytes) at `pixel_index` from a byte buffer.
  auto ReadRgba32F(const std::span<const std::byte> pixels,
    const size_t pixel_index) -> std::array<float, 4>
  {
    std::array<float, 4> value {};
    const auto bytes
      = pixels.subspan(pixel_index * sizeof(value), sizeof(value));
    std::memcpy(value.data(), bytes.data(), sizeof(value));
    return value;
  }

  //! Write one RGBA32F pixel (16 bytes) at `pixel_index` into a byte buffer.
  auto WriteRgba32F(const std::span<std::byte> pixels, const size_t pixel_index,
    const std::array<float, 4>& value) -> void
  {
    const auto bytes
      = pixels.subspan(pixel_index * sizeof(value), sizeof(value));
    std::memcpy(bytes.data(), value.data(), sizeof(value));
  }

  //! The authored face a stored face takes.
  /*!
   Authored faces use the Direct3D left-handed layout. The stored cube is that
   layout reflected across cube-space x = 0, so it reads unmirrored from inside
   (`space::environment`): +X and -X swap and every face mirrors about its
   vertical axis (`CopyMirroredFace`).
  */
  constexpr auto AuthoredFaceOf(const CubeFace stored) noexcept -> CubeFace
  {
    switch (stored) {
    case CubeFace::kPositiveX:
      return CubeFace::kNegativeX;
    case CubeFace::kNegativeX:
      return CubeFace::kPositiveX;
    default:
      return stored;
    }
  }

  //! A face-sized square of an authored image, from its top-left texel.
  struct AuthoredFace final {
    std::span<const std::byte> pixels;
    std::size_t row_pitch_bytes { 0U };
  };

  //! The size of a square face and of its texels.
  struct FaceShape final {
    uint32_t face_size;
    std::size_t bytes_per_pixel;
  };

  //! Copies an authored face into a stored face, mirrored about its vertical
  //! axis: stored texel (x, y) takes authored texel (size - 1 - x, y).
  auto CopyMirroredFace(const AuthoredFace& authored, const FaceShape& shape,
    const std::span<std::byte> stored, const std::size_t stored_row_pitch)
    -> void
  {
    const auto row_bytes = shape.face_size * shape.bytes_per_pixel;
    for (uint32_t y = 0; y < shape.face_size; ++y) {
      const auto src_row
        = authored.pixels.subspan(y * authored.row_pitch_bytes, row_bytes);
      const auto dst_row = stored.subspan(y * stored_row_pitch, row_bytes);
      for (uint32_t x = 0; x < shape.face_size; ++x) {
        const auto src_x = shape.face_size - 1U - x;
        std::ranges::copy(
          src_row.subspan(src_x * shape.bytes_per_pixel, shape.bytes_per_pixel),
          dst_row.subspan(x * shape.bytes_per_pixel, shape.bytes_per_pixel)
            .begin());
      }
    }
  }

  //! Compute direction for standard GPU cubemap convention (D3D/OpenGL/Vulkan).
  auto ComputeCubeDirectionD3D(const CubeFace face, const TexCoord uv) noexcept
    -> CubeFaceDirection
  {
    const float u = uv.u;
    const float v = uv.v;
    // Map [0,1] UV coordinates to [-1,+1] face coordinates.
    // In texture space: u=0 is left, u=1 is right.
    // In texture space: v=0 is TOP, v=1 is BOTTOM (opposite of math Y).
    const float s = (2.0F * u) - 1.0F; // -1 (left) to +1 (right)
    const float t = 1.0F - (2.0F * v); // +1 at v=0 (top), -1 at v=1 (bottom)

    const auto& basis = kGpuCubeFaceBases.at(static_cast<size_t>(face));

    // Compute direction: center + s * right + t * up
    const float x = basis.center.x + (s * basis.right.x) + (t * basis.up.x);
    const float y = basis.center.y + (s * basis.right.y) + (t * basis.up.y);
    const float z = basis.center.z + (s * basis.right.z) + (t * basis.up.z);

    // Normalize the direction
    const float length = std::sqrt((x * x) + (y * y) + (z * z));
    return CubeFaceDirection {
      .x = x / length,
      .y = y / length,
      .z = z / length,
    };
  }

} // namespace

namespace {

  //! The stored layer of authored cube layer `layer`, and the reverse: each
  //! cube of a cube array maps its faces as `AuthoredFaceOf` says.
  auto CubeLayerOf(const uint16_t layer) noexcept -> uint16_t
  {
    const auto first_face = layer - (layer % kCubeFaceCount);
    const auto face = static_cast<CubeFace>(layer % kCubeFaceCount);
    return static_cast<uint16_t>(
      first_face + static_cast<uint32_t>(AuthoredFaceOf(face)));
  }

  //! Copies the rows of `source` into `target`, whose rows are
  //! `target_row_pitch` bytes apart.
  auto CopyRows(const ImageView& source, const std::span<std::byte> target,
    const std::size_t target_row_pitch) -> void
  {
    const auto row_bytes = static_cast<std::size_t>(source.width)
      * detail::GetBytesPerPixel(source.format);
    for (std::size_t y = 0; y < source.height; ++y) {
      std::ranges::copy(
        source.pixels.subspan(y * source.row_pitch_bytes, row_bytes),
        target.subspan(y * target_row_pitch, row_bytes).begin());
    }
  }

  //! What the images of an assembly make: mip 0's extent and the counts.
  struct AssemblyShape final {
    uint32_t width { 0U };
    uint32_t height { 0U };
    uint32_t depth { 0U };
    uint32_t layers { 0U };
    uint32_t mips { 0U };
    Format format { Format::kUnknown };
  };

  //! Measures the texture `images` assemble into, from each image and its
  //! subresource alone.
  [[nodiscard]] auto MeasureAssembly(const std::span<const ScratchImage> images,
    const std::span<const SubresourceId> subresources, const bool is_volume)
    -> Result<AssemblyShape, TextureImportError>
  {
    AssemblyShape shape {};
    uint32_t last_layer = 0U;
    uint32_t last_mip = 0U;
    uint32_t last_slice = 0U;
    bool has_mip0 = false;
    for (std::size_t i = 0; i < images.size(); ++i) {
      const auto& image = images[i];
      const auto& at = subresources[i];
      if (!image.IsValid()) {
        return Err(TextureImportError::kInvalidDimensions);
      }
      const auto& meta = image.Meta();
      if (meta.mip_levels != 1U) {
        return Err(TextureImportError::kInvalidMipPolicy);
      }
      const bool is_one_surface = meta.array_layers == 1U && meta.depth == 1U;
      if (!is_one_surface) {
        return Err(TextureImportError::kInvalidDimensions);
      }
      if (i == 0U) {
        shape.format = meta.format;
      } else if (meta.format != shape.format) {
        return Err(TextureImportError::kSourceFormatMismatch);
      }
      if (at.depth_slice != 0U && !is_volume) {
        return Err(TextureImportError::kDepthInvalidFor2D);
      }
      if (at.array_layer != 0U && is_volume) {
        return Err(TextureImportError::kArrayLayerCountInvalid);
      }
      last_layer = (std::max)(last_layer, uint32_t { at.array_layer });
      last_mip = (std::max)(last_mip, uint32_t { at.mip_level });
      if (at.mip_level == 0U) {
        last_slice = (std::max)(last_slice, uint32_t { at.depth_slice });
        if (!has_mip0) {
          shape.width = meta.width;
          shape.height = meta.height;
          has_mip0 = true;
        }
      }
    }
    if (!has_mip0) {
      return Err(TextureImportError::kSubresourceMissing);
    }

    shape.layers = last_layer + 1U;
    shape.mips = last_mip + 1U;
    shape.depth = last_slice + 1U;
    constexpr uint32_t kMaxCount = std::numeric_limits<uint16_t>::max();
    if (shape.layers > kMaxCount) {
      return Err(TextureImportError::kArrayLayerCountInvalid);
    }
    if (shape.depth > kMaxCount) {
      return Err(TextureImportError::kInvalidDimensions);
    }
    if (shape.mips > MipChainLength(shape.width, shape.height, shape.depth)) {
      return Err(TextureImportError::kInvalidMipPolicy);
    }
    return Ok(shape);
  }

  //! Checks that every image has its mip's extent and that `images` fill
  //! every subresource of `shape` exactly once.
  [[nodiscard]] auto CheckCoverage(const std::span<const ScratchImage> images,
    const std::span<const SubresourceId> subresources,
    const AssemblyShape& shape, const bool is_volume)
    -> std::optional<TextureImportError>
  {
    const auto slices_at = [&](const uint32_t mip) {
      return is_volume ? MipExtent(shape.depth, mip) : 1U;
    };
    const auto slot_of
      = [&](const uint32_t layer, const uint32_t mip, const uint32_t slice) {
          return (((static_cast<std::size_t>(layer) * shape.mips) + mip)
                   * shape.depth)
            + slice;
        };

    std::vector filled(
      static_cast<std::size_t>(shape.layers) * shape.mips * shape.depth, false);
    for (std::size_t i = 0; i < images.size(); ++i) {
      const auto& meta = images[i].Meta();
      const auto& at = subresources[i];
      const bool has_mip_extent
        = meta.width == MipExtent(shape.width, at.mip_level)
        && meta.height == MipExtent(shape.height, at.mip_level)
        && at.depth_slice < slices_at(at.mip_level);
      if (!has_mip_extent) {
        return TextureImportError::kDimensionMismatch;
      }
      const auto slot = slot_of(at.array_layer, at.mip_level, at.depth_slice);
      if (filled[slot]) {
        return TextureImportError::kSubresourceDuplicate;
      }
      filled[slot] = true;
    }

    for (uint32_t layer = 0U; layer < shape.layers; ++layer) {
      for (uint32_t mip = 0U; mip < shape.mips; ++mip) {
        for (uint32_t slice = 0U; slice < slices_at(mip); ++slice) {
          if (!filled[slot_of(layer, mip, slice)]) {
            return TextureImportError::kSubresourceMissing;
          }
        }
      }
    }
    return std::nullopt;
  }

} // namespace

auto AssembleTexture(const std::span<const ScratchImage> images,
  const std::span<const SubresourceId> subresources, const TextureType type)
  -> Result<ScratchImage, TextureImportError>
{
  CHECK_EQ_F(images.size(), subresources.size(),
    "each image to assemble needs its subresource");
  if (images.empty()) {
    return Err(TextureImportError::kSubresourceMissing);
  }

  const bool is_cube = type == TextureType::kTextureCube
    || type == TextureType::kTextureCubeArray;
  const bool is_volume = type == TextureType::kTexture3D;
  const bool is_flat
    = type == TextureType::kTexture2D || type == TextureType::kTexture2DArray;
  if (!is_cube && !is_volume && !is_flat) {
    return Err(TextureImportError::kUnsupportedFormat);
  }

  auto shape = MeasureAssembly(images, subresources, is_volume);
  if (!shape) {
    return Err(shape.error());
  }
  const auto texel_bytes = detail::GetBytesPerPixel(shape->format);
  if (texel_bytes == 0U) {
    return Err(TextureImportError::kUnsupportedFormat);
  }
  if (is_cube) {
    // Every face of the last cube given is required.
    shape->layers
      += (kCubeFaceCount - (shape->layers % kCubeFaceCount)) % kCubeFaceCount;
    const bool is_one_cube = shape->layers == kCubeFaceCount;
    const bool fits_counts
      = shape->layers <= std::numeric_limits<uint16_t>::max();
    if (!fits_counts) {
      return Err(TextureImportError::kArrayLayerCountInvalid);
    }
    if (type == TextureType::kTextureCube && !is_one_cube) {
      return Err(TextureImportError::kArrayLayerCountInvalid);
    }
    if (shape->width != shape->height) {
      return Err(TextureImportError::kInvalidDimensions);
    }
  }
  if (const auto error
    = CheckCoverage(images, subresources, *shape, is_volume)) {
    return Err(*error);
  }

  const bool is_array_of_2d
    = type == TextureType::kTexture2D && shape->layers > 1U;
  auto texture = ScratchImage::Create(ScratchImageMeta {
    .texture_type = is_array_of_2d ? TextureType::kTexture2DArray : type,
    .width = shape->width,
    .height = shape->height,
    .depth = static_cast<uint16_t>(shape->depth),
    .array_layers = static_cast<uint16_t>(shape->layers),
    .mip_levels = static_cast<uint16_t>(shape->mips),
    .format = shape->format,
  });
  if (!texture.IsValid()) {
    return Err(TextureImportError::kOutOfMemory);
  }

  for (std::size_t i = 0; i < images.size(); ++i) {
    const auto& at = subresources[i];
    const auto source = images[i].GetImage(0, 0);
    const SliceIndex target_at {
      .array_layer = is_cube ? CubeLayerOf(at.array_layer) : at.array_layer,
      .mip_level = at.mip_level,
      .slice = at.depth_slice,
    };
    const auto target_row_pitch = texture.GetSlice(target_at).row_pitch_bytes;
    const auto target = texture.GetMutableSlice(target_at);
    if (is_cube) {
      CopyMirroredFace(
        AuthoredFace {
          .pixels = source.pixels,
          .row_pitch_bytes = source.row_pitch_bytes,
        },
        FaceShape {
          .face_size = source.width,
          .bytes_per_pixel = texel_bytes,
        },
        target, target_row_pitch);
    } else {
      CopyRows(source, target, target_row_pitch);
    }
  }
  return Ok(std::move(texture));
}

auto AssembleCubeFromFaces(std::span<const ScratchImage, kCubeFaceCount> faces)
  -> Result<ScratchImage, TextureImportError>
{
  std::array<SubresourceId, kCubeFaceCount> face_layers {};
  uint16_t face = 0U;
  for (auto& at : face_layers) {
    at.array_layer = face++;
  }
  return AssembleTexture(faces, face_layers, TextureType::kTextureCube);
}

//=== Equirectangular to Cube Conversion
//===---------------------------------===//

namespace {

  //! Bilinear sample from RGBA32F image.
  /*!
    Samples using bilinear interpolation at the given UV coordinates.
    Handles wrapping horizontally and clamping vertically.

    @param pixels  Raw pixel data (RGBA32F, 4 floats per pixel)
    @param width   Image width
    @param height  Image height
    @param u       Horizontal coordinate (0-1, wraps)
    @param v       Vertical coordinate (0-1, clamps)
    @return Interpolated RGBA color
  */
  auto SampleBilinear(std::span<const std::byte> pixels,
    const ImageExtent extent, const TexCoord uv) -> std::array<float, 4>
  {
    const uint32_t width = extent.width;
    const uint32_t height = extent.height;
    const float u = uv.u;
    const float v = uv.v;
    // Map to pixel coordinates
    const float px = (u * static_cast<float>(width)) - 0.5F;
    const float py = (v * static_cast<float>(height)) - 0.5F;

    // Integer coordinates (with horizontal wrap, vertical clamp)
    auto x0 = static_cast<int32_t>(std::floor(px));
    auto y0 = static_cast<int32_t>(std::floor(py));
    int32_t x1 = x0 + 1;
    int32_t y1 = y0 + 1;

    // Wrap horizontal
    x0 = ((x0 % static_cast<int32_t>(width)) + static_cast<int32_t>(width))
      % static_cast<int32_t>(width);
    x1 = ((x1 % static_cast<int32_t>(width)) + static_cast<int32_t>(width))
      % static_cast<int32_t>(width);

    // Clamp vertical
    y0 = std::clamp(y0, 0, static_cast<int32_t>(height) - 1);
    y1 = std::clamp(y1, 0, static_cast<int32_t>(height) - 1);

    // Fractional parts
    const float fx = px - std::floor(px);
    const float fy = py - std::floor(py);

    // Sample 4 pixels (RGBA32F = 16 bytes per pixel)
    auto sample
      = [&](const int32_t x, const int32_t y) -> std::array<float, 4> {
      const auto row
        = pixels.subspan(static_cast<size_t>(y) * extent.row_pitch_bytes);
      return ReadRgba32F(row, static_cast<size_t>(x));
    };

    const auto p00 = sample(x0, y0);
    const auto p10 = sample(x1, y0);
    const auto p01 = sample(x0, y1);
    const auto p11 = sample(x1, y1);

    // Bilinear interpolation
    std::array<float, 4> result {};
    for (size_t i = 0; i < 4; ++i) {
      const float top = (p00.at(i) * (1.0F - fx)) + (p10.at(i) * fx);
      const float bottom = (p01.at(i) * (1.0F - fx)) + (p11.at(i) * fx);
      result.at(i) = (top * (1.0F - fy)) + (bottom * fy);
    }

    return result;
  }

  //! Cubic interpolation helper (Catmull-Rom spline).
  auto CubicWeight(const float t) -> float
  {
    const float at = std::fabs(t);
    if (at <= 1.0F) {
      return ((((1.5F * at) - 2.5F) * at) * at) + 1.0F;
    }
    if (at < 2.0F) {
      return (((((-0.5F * at) + 2.5F) * at) - 4.0F) * at) + 2.0F;
    }
    return 0.0F;
  }

  //! Bicubic sample from RGBA32F image.
  /*!
    Samples using bicubic (Catmull-Rom) interpolation at the given UV
    coordinates. Handles wrapping horizontally and clamping vertically.

    @param pixels  Raw pixel data (RGBA32F, 4 floats per pixel)
    @param width   Image width
    @param height  Image height
    @param u       Horizontal coordinate (0-1, wraps)
    @param v       Vertical coordinate (0-1, clamps)
    @return Interpolated RGBA color
  */
  auto SampleBicubic(std::span<const std::byte> pixels,
    const ImageExtent extent, const TexCoord uv) -> std::array<float, 4>
  {
    const uint32_t width = extent.width;
    const uint32_t height = extent.height;
    const float u = uv.u;
    const float v = uv.v;
    // Map to pixel coordinates
    const float px = (u * static_cast<float>(width)) - 0.5F;
    const float py = (v * static_cast<float>(height)) - 0.5F;

    const auto x0 = static_cast<int32_t>(std::floor(px));
    const auto y0 = static_cast<int32_t>(std::floor(py));
    const float fx = px - static_cast<float>(x0);
    const float fy = py - static_cast<float>(y0);

    auto sample = [&](int32_t x, int32_t y) -> std::array<float, 4> {
      // Wrap horizontal
      x = ((x % static_cast<int32_t>(width)) + static_cast<int32_t>(width))
        % static_cast<int32_t>(width);
      // Clamp vertical
      y = std::clamp(y, 0, static_cast<int32_t>(height) - 1);
      const auto row
        = pixels.subspan(static_cast<size_t>(y) * extent.row_pitch_bytes);
      return ReadRgba32F(row, static_cast<size_t>(x));
    };

    // Sample 4x4 grid
    std::array result { 0.0F, 0.0F, 0.0F, 0.0F };
    float weight_sum = 0.0F;

    for (int32_t j = -1; j <= 2; ++j) {
      const float wy = CubicWeight(fy - static_cast<float>(j));
      for (int32_t i = -1; i <= 2; ++i) {
        const float wx = CubicWeight(fx - static_cast<float>(i));
        const float weight = wx * wy;
        weight_sum += weight;

        const auto s = sample(x0 + i, y0 + j);
        for (size_t c = 0; c < 4; ++c) {
          result.at(c) += s.at(c) * weight;
        }
      }
    }

    // Normalize
    if (weight_sum > 0.0F) {
      for (size_t c = 0; c < 4; ++c) {
        result.at(c) /= weight_sum;
      }
    }

    return result;
  }

  //! Convert 3D direction to equirectangular UV coordinates.
  /*!
    Maps a normalized direction vector to UV coordinates in an equirectangular
    (latitude-longitude) projection.

    @param dir Normalized direction in hardware cube space: +Y up, +Z
    forward, read right-handed (+X on the left of a viewer facing +Z).
    @return UV coordinates where u=[0,1] is longitude and v=[0,1] is latitude
  */
  auto DirectionToEquirectUV(const CubeFaceDirection& dir)
    -> std::pair<float, float>
  {
    // `space::environment` panoramas: the centre column faces cube +Z (world
    // forward) and u grows toward cube -X (world -X), the right of a viewer
    // inside, so the panorama reads unmirrored from inside.
    //   theta (longitude) = atan2(-x, z) in [-π, π], about cube +Y.
    //   phi (latitude)    = asin(y) in [-π/2, π/2], elevation from XZ plane.
    const float theta = std::atan2(-dir.x, dir.z);
    const float phi = std::asin(std::clamp(dir.y, -1.0F, 1.0F));

    // Map to [0, 1] UV coordinates.
    // u: θ=0 (cube +Z) maps to u=0.5.
    // v: φ=π/2 (cube +Y, world up) maps to v=0 (top of texture).
    const float u = ((theta / std::numbers::pi_v<float>)+1.0F) * 0.5F;
    const float v = 0.5F - (phi / std::numbers::pi_v<float>);

    return { u, v };
  }

  auto ConvertEquirectangularFace(const ImageView& source, const CubeFace face,
    const uint32_t face_size, const bool use_bicubic, ScratchImage& cube)
    -> void
  {
    auto dst_pixels = cube.GetMutablePixels(static_cast<uint16_t>(face), 0);
    const ImageExtent src_extent {
      .width = source.width,
      .height = source.height,
      .row_pitch_bytes = source.row_pitch_bytes,
    };

    for (uint32_t y = 0; y < face_size; ++y) {
      for (uint32_t x = 0; x < face_size; ++x) {
        const float u
          = (static_cast<float>(x) + 0.5F) / static_cast<float>(face_size);
        const float v
          = (static_cast<float>(y) + 0.5F) / static_cast<float>(face_size);

        const auto dir
          = ComputeCubeDirectionD3D(face, TexCoord { .u = u, .v = v });
        const auto [eq_u, eq_v] = DirectionToEquirectUV(dir);

        const TexCoord eq_uv { .u = eq_u, .v = eq_v };
        const auto color = use_bicubic
          ? SampleBicubic(source.pixels, src_extent, eq_uv)
          : SampleBilinear(source.pixels, src_extent, eq_uv);

        const size_t dst_idx
          = (static_cast<size_t>(y) * face_size) + static_cast<size_t>(x);
        WriteRgba32F(dst_pixels, dst_idx, color);
      }
    }
  }

} // namespace

auto ConvertEquirectangularToCube(
  const ScratchImage& equirect, const EquirectToCubeOptions& options)
  -> Result<ScratchImage, TextureImportError>
{
  // Validate input
  if (!equirect.IsValid()) {
    return Err(TextureImportError::kDecodeFailed);
  }

  const auto& src_meta = equirect.Meta();

  // Equirectangular should be 2:1 aspect ratio (or close to it)
  // Allow some tolerance for non-standard panoramas
  const float aspect
    = static_cast<float>(src_meta.width) / static_cast<float>(src_meta.height);
  if (aspect < 1.5F || aspect > 2.5F) {
    return Err(TextureImportError::kInvalidDimensions);
  }

  const bool hdr = src_meta.format == Format::kRGBA32Float;
  const bool wide = src_meta.format == Format::kRGBA16UNorm;
  if (!hdr && !wide && src_meta.format != Format::kRGBA8UNorm) {
    return Err(TextureImportError::kUnsupportedFormat);
  }

  if (options.face_size == 0) {
    return Err(TextureImportError::kInvalidDimensions);
  }
  // The six float faces, stacked, must fit one image.
  const bool faces_fit
    = options.face_size <= std::numeric_limits<uint32_t>::max() / kCubeFaceCount
    && ScratchImage::CanHold(options.face_size,
      options.face_size * kCubeFaceCount, Format::kRGBA32Float);
  if (!faces_fit) {
    return Err(TextureImportError::kSourceTooLarge);
  }

  // Create output cube map
  ScratchImageMeta cube_meta {
    .texture_type = TextureType::kTextureCube,
    .width = options.face_size,
    .height = options.face_size,
    .depth = 1,
    .array_layers = kCubeFaceCount,
    .mip_levels = 1,
    .format = Format::kRGBA32Float,
  };

  ScratchImage cube = ScratchImage::Create(cube_meta);
  if (!cube.IsValid()) {
    return Err(TextureImportError::kOutOfMemory);
  }

  // Sampling filters in float. A panorama that is not HDR is sampled from a
  // float copy, and its cube returns to the panorama's 8 or 16 bits, so it
  // is never mistaken for HDR.
  const auto float_copy
    = hdr ? ScratchImage {} : image::format::ToFloat32(equirect);
  if (!hdr && !float_copy.IsValid()) {
    return Err(TextureImportError::kOutOfMemory);
  }
  const auto source = (hdr ? equirect : float_copy).GetImage(0, 0);

  // Choose sampling function based on filter
  const bool use_bicubic = (options.sample_filter == MipFilter::kKaiser
    || options.sample_filter == MipFilter::kLanczos);

  const uint32_t face_size = options.face_size;
  for (uint32_t face_idx = 0; face_idx < kCubeFaceCount; ++face_idx) {
    const auto face = static_cast<CubeFace>(face_idx);
    ConvertEquirectangularFace(source, face, face_size, use_bicubic, cube);
  }

  if (hdr) {
    return Ok(std::move(cube));
  }
  auto ldr_cube = wide
    ? image::format::ToUNormChannels(cube, Format::kRGBA16UNorm)
    : image::format::ToRgba8(cube);
  if (!ldr_cube.IsValid()) {
    return Err(TextureImportError::kOutOfMemory);
  }
  return Ok(std::move(ldr_cube));
}

//=== CubeMapImageLayout to_string
//===---------------------------------------===//

auto to_string(const CubeMapImageLayout layout) -> const char*
{
  switch (layout) {
  case CubeMapImageLayout::kUnknown:
    return "Unknown";
  case CubeMapImageLayout::kAuto:
    return "Auto";
  case CubeMapImageLayout::kHorizontalStrip:
    return "HorizontalStrip";
  case CubeMapImageLayout::kVerticalStrip:
    return "VerticalStrip";
  case CubeMapImageLayout::kHorizontalCross:
    return "HorizontalCross";
  case CubeMapImageLayout::kVerticalCross:
    return "VerticalCross";
  }
  return "Unknown";
}

//=== Cube Map Layout Detection
//===------------------------------------------===//

auto DetectCubeMapLayout(const uint32_t width, const uint32_t height) noexcept
  -> std::optional<CubeMapLayoutDetection>
{
  if (width == 0 || height == 0) {
    return std::nullopt;
  }

  // Check horizontal strip: 6:1 aspect
  if (width == height * 6) {
    return CubeMapLayoutDetection {
      .layout = CubeMapImageLayout::kHorizontalStrip,
      .face_size = height,
    };
  }

  // Check vertical strip: 1:6 aspect
  if (height == width * 6) {
    return CubeMapLayoutDetection {
      .layout = CubeMapImageLayout::kVerticalStrip,
      .face_size = width,
    };
  }

  // Check horizontal cross: 4:3 aspect with square faces
  if (width % 4 == 0 && height % 3 == 0) {
    const uint32_t face_w = width / 4;
    const uint32_t face_h = height / 3;
    if (face_w == face_h && face_w > 0) {
      return CubeMapLayoutDetection {
        .layout = CubeMapImageLayout::kHorizontalCross,
        .face_size = face_w,
      };
    }
  }

  // Check vertical cross: 3:4 aspect with square faces
  if (width % 3 == 0 && height % 4 == 0) {
    const uint32_t face_w = width / 3;
    const uint32_t face_h = height / 4;
    if (face_w == face_h && face_w > 0) {
      return CubeMapLayoutDetection {
        .layout = CubeMapImageLayout::kVerticalCross,
        .face_size = face_w,
      };
    }
  }

  return std::nullopt;
}

auto DetectCubeMapLayout(const ScratchImage& image) noexcept
  -> std::optional<CubeMapLayoutDetection>
{
  if (!image.IsValid()) {
    return std::nullopt;
  }
  const auto& meta = image.Meta();
  return DetectCubeMapLayout(meta.width, meta.height);
}

//=== Cube Map Face Extraction
//===-------------------------------------------===//

namespace {

  //! Face position in a layout grid (in units of face_size).
  struct FaceGridPos {
    uint32_t x; //!< Column index
    uint32_t y; //!< Row index
  };

  //! Get face grid positions for horizontal strip layout.
  /*!
    Strip layout: +X, -X, +Y, -Y, +Z, -Z from left to right.
  */
  constexpr auto GetHorizontalStripFacePos(const CubeFace face) -> FaceGridPos
  {
    const auto face_idx = static_cast<uint32_t>(face);
    return { .x = face_idx, .y = 0 };
  }

  //! Get face grid positions for vertical strip layout.
  /*!
    Strip layout: +X, -X, +Y, -Y, +Z, -Z from top to bottom.
  */
  constexpr auto GetVerticalStripFacePos(const CubeFace face) -> FaceGridPos
  {
    const auto face_idx = static_cast<uint32_t>(face);
    return { .x = 0, .y = face_idx };
  }

  //! Get face grid positions for horizontal cross layout.
  /*!
    Horizontal cross layout (4 columns, 3 rows):
    ```
        [+Y]           <- row 0, col 1
    [-X][+Z][+X][-Z]   <- row 1, cols 0-3
        [-Y]           <- row 2, col 1
    ```
  */
  constexpr auto GetHorizontalCrossFacePos(const CubeFace face) -> FaceGridPos
  {
    switch (face) {
    case CubeFace::kPositiveX:
      return { .x = 2, .y = 1 };
    case CubeFace::kNegativeX:
      return { .x = 0, .y = 1 };
    case CubeFace::kPositiveY:
      return { .x = 1, .y = 0 };
    case CubeFace::kNegativeY:
      return { .x = 1, .y = 2 };
    case CubeFace::kPositiveZ:
      return { .x = 1, .y = 1 };
    case CubeFace::kNegativeZ:
      return { .x = 3, .y = 1 };
    }
    return { .x = 0, .y = 0 };
  }

  //! Get face grid positions for vertical cross layout.
  /*!
    Vertical cross layout (3 columns, 4 rows):
    ```
        [+Y]        <- row 0, col 1
    [-X][+Z][+X]    <- row 1, cols 0-2
        [-Y]        <- row 2, col 1
        [-Z]        <- row 3, col 1
    ```
  */
  constexpr auto GetVerticalCrossFacePos(const CubeFace face) -> FaceGridPos
  {
    switch (face) {
    case CubeFace::kPositiveX:
      return { .x = 2, .y = 1 };
    case CubeFace::kNegativeX:
      return { .x = 0, .y = 1 };
    case CubeFace::kPositiveY:
      return { .x = 1, .y = 0 };
    case CubeFace::kNegativeY:
      return { .x = 1, .y = 2 };
    case CubeFace::kPositiveZ:
      return { .x = 1, .y = 1 };
    case CubeFace::kNegativeZ:
      return { .x = 1, .y = 3 };
    }
    return { .x = 0, .y = 0 };
  }

  //! Get face grid position for any layout.
  auto GetFaceGridPos(const CubeMapImageLayout layout, const CubeFace face)
    -> FaceGridPos
  {
    switch (layout) {
    case CubeMapImageLayout::kAuto:
      break;
    case CubeMapImageLayout::kHorizontalStrip:
      return GetHorizontalStripFacePos(face);
    case CubeMapImageLayout::kVerticalStrip:
      return GetVerticalStripFacePos(face);
    case CubeMapImageLayout::kHorizontalCross:
      return GetHorizontalCrossFacePos(face);
    case CubeMapImageLayout::kVerticalCross:
      return GetVerticalCrossFacePos(face);
    case CubeMapImageLayout::kUnknown:
      break;
    }
    return { .x = 0, .y = 0 };
  }

  //! Stores `face` from its authored region of a layout image
  //! (`AuthoredFaceOf`, `CopyMirroredFace`).
  auto ExtractCubeFaceFromLayout(const ImageView& src_view,
    const CubeMapImageLayout layout, const FaceShape& shape,
    const CubeFace face, ScratchImage& cube) -> void
  {
    const auto grid_pos = GetFaceGridPos(layout, AuthoredFaceOf(face));
    const auto origin = (static_cast<std::size_t>(grid_pos.y) * shape.face_size
                          * src_view.row_pitch_bytes)
      + (static_cast<std::size_t>(grid_pos.x) * shape.face_size
        * shape.bytes_per_pixel);
    const auto layer = static_cast<uint16_t>(face);
    CopyMirroredFace(
      AuthoredFace {
        .pixels = src_view.pixels.subspan(origin),
        .row_pitch_bytes = src_view.row_pitch_bytes,
      },
      shape, cube.GetMutablePixels(layer, 0),
      cube.GetImage(layer, 0).row_pitch_bytes);
  }

} // namespace

namespace detail {

  auto GetBytesPerPixel(const Format format) -> std::size_t
  {
    const auto& info = graphics::detail::GetFormatInfo(format);
    return info.block_size == 1U ? info.bytes_per_block : 0U;
  }

} // namespace detail

auto ExtractCubeFacesFromLayout(const ScratchImage& layout_image,
  const CubeMapImageLayout layout) -> Result<ScratchImage, TextureImportError>
{
  if (!layout_image.IsValid()) {
    return Err(TextureImportError::kDecodeFailed);
  }

  if (layout == CubeMapImageLayout::kAuto) {
    return ExtractCubeFacesFromLayout(layout_image);
  }

  if (layout == CubeMapImageLayout::kUnknown) {
    return Err(TextureImportError::kInvalidDimensions);
  }

  // Detect face size from layout
  const auto& meta = layout_image.Meta();
  const auto detection = DetectCubeMapLayout(meta.width, meta.height);
  if (!detection.has_value() || detection->layout != layout) {
    return Err(TextureImportError::kDimensionMismatch);
  }

  const uint32_t face_size = detection->face_size;
  const std::size_t bytes_per_pixel = detail::GetBytesPerPixel(meta.format);
  if (bytes_per_pixel == 0) {
    return Err(TextureImportError::kUnsupportedFormat);
  }

  DLOG_F(INFO, "ExtractCubeFacesFromLayout: {}x{} {} -> {}px faces", meta.width,
    meta.height, to_string(layout), face_size);

  // Create output cube map scratch image
  ScratchImageMeta cube_meta {
    .texture_type = TextureType::kTextureCube,
    .width = face_size,
    .height = face_size,
    .depth = 1,
    .array_layers = kCubeFaceCount,
    .mip_levels = 1,
    .format = meta.format,
  };

  ScratchImage cube = ScratchImage::Create(cube_meta);
  if (!cube.IsValid()) {
    return Err(TextureImportError::kOutOfMemory);
  }

  // Get source image data
  const auto src_view = layout_image.GetImage(0, 0);

  for (uint32_t face_idx = 0; face_idx < kCubeFaceCount; ++face_idx) {
    const auto face = static_cast<CubeFace>(face_idx);
    ExtractCubeFaceFromLayout(src_view, layout,
      FaceShape {
        .face_size = face_size,
        .bytes_per_pixel = bytes_per_pixel,
      },
      face, cube);
  }

  return Ok(std::move(cube));
}

auto ExtractCubeFacesFromLayout(const ScratchImage& layout_image)
  -> Result<ScratchImage, TextureImportError>
{
  if (!layout_image.IsValid()) {
    return Err(TextureImportError::kDecodeFailed);
  }

  const auto detection = DetectCubeMapLayout(layout_image);
  if (!detection.has_value()) {
    return Err(TextureImportError::kDimensionMismatch);
  }

  return ExtractCubeFacesFromLayout(layout_image, detection->layout);
}

} // namespace oxygen::content::import
