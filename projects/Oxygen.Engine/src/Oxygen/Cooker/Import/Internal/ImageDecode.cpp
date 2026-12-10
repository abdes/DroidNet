//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Cooker/Import/Internal/DdsDecode.h>
#include <Oxygen/Cooker/Import/Internal/ImageDecode.h>
#include <Oxygen/Cooker/Import/ScratchImage.h>
#include <Oxygen/Cooker/Import/TextureImportError.h>
#include <Oxygen/Core/Detail/FormatUtils.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Serio/ByteBuffer.h>
#include <Oxygen/Serio/Types.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_THREAD_LOCALS
#include <ktx.h>
#include <spng.h>
#include <tinyexr.h>
#include <webp/decode.h>

#include <Oxygen/Cooker/Import/ImportLimits.h>
#include <Oxygen/Cooker/Import/Internal/stb/stb_image.h>
#include <Oxygen/Serio/Device.h>
#include <Oxygen/Serio/Error.h>
#include <Oxygen/Serio/NativeFile.h>

namespace oxygen::content::import {

namespace {

  //=== C Library Boundary ===------------------------------------------------//

  //! The bytes as the `unsigned char` buffer the C decoders read; `std::byte`
  //! and `unsigned char` may alias each other.
  [[nodiscard]] auto AsUChars(std::span<const std::byte> bytes) noexcept
    -> const unsigned char*
  {
    // NOLINTNEXTLINE(*-pro-type-reinterpret-cast)
    return reinterpret_cast<const unsigned char*>(bytes.data());
  }

  //! The bytes as the `unsigned char` buffer the C decoders write.
  [[nodiscard]] auto AsWritableUChars(std::span<std::byte> bytes) noexcept
    -> unsigned char*
  {
    // NOLINTNEXTLINE(*-pro-type-reinterpret-cast)
    return reinterpret_cast<unsigned char*>(bytes.data());
  }

  //! Whether the bytes start with the ASCII text.
  [[nodiscard]] auto StartsWithText(std::span<const std::byte> bytes,
    const std::string_view text) noexcept -> bool
  {
    return bytes.size() >= text.size()
      && std::ranges::equal(bytes.first(text.size()), text,
        [](const std::byte byte, const char ch) -> bool {
          return byte == static_cast<std::byte>(ch);
        });
  }

  //! Frees an image stb_image allocated.
  struct StbiFree final {
    auto operator()(void* image) const noexcept -> void
    {
      stbi_image_free(image);
    }
  };

  template <typename T> using StbiImage = std::unique_ptr<T, StbiFree>;

  //! Frees memory tinyexr allocated with `malloc`.
  struct CFree final {
    auto operator()(void* memory) const noexcept -> void
    {
      std::free(memory); // NOLINT(*-no-malloc,*-owning-memory)
    }
  };

  template <typename T> using CBuffer = std::unique_ptr<T, CFree>;

  //! Copies `count` elements of a decoder's output into owned bytes.
  template <typename T>
  [[nodiscard]] auto CopyBytes(const T* data, const std::size_t count)
    -> std::vector<std::byte>
  {
    const auto bytes = std::as_bytes(std::span(data, count));
    return { bytes.begin(), bytes.end() };
  }

  //=== String Utilities ===--------------------------------------------------//

  [[nodiscard]] auto ToLower(std::string_view str) -> std::string
  {
    std::string result;
    result.reserve(str.size());
    for (const char ch : str) {
      result.push_back(
        static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return result;
  }

  [[nodiscard]] auto IsPngSignature(std::span<const std::byte> bytes) noexcept
    -> bool
  {
    constexpr std::array<std::byte, 8> kPngSignature {
      std::byte { 0x89 },
      std::byte { 0x50 },
      std::byte { 0x4E },
      std::byte { 0x47 },
      std::byte { 0x0D },
      std::byte { 0x0A },
      std::byte { 0x1A },
      std::byte { 0x0A },
    };
    return std::ranges::starts_with(bytes, kPngSignature);
  }

  //=== Image Y-Flip Utility ===----------------------------------------------//

  //! Reverses the order of the rows of an image whose rows are `row_pitch`
  //! bytes apart.
  auto FlipImageY(std::span<std::byte> pixels, const std::size_t row_pitch)
    -> void
  {
    if (row_pitch == 0) {
      return;
    }
    const auto rows = pixels.size() / row_pitch;
    for (std::size_t top = 0; top < rows / 2; ++top) {
      const auto bottom = rows - 1 - top;
      std::ranges::swap_ranges(pixels.subspan(top * row_pitch, row_pitch),
        pixels.subspan(bottom * row_pitch, row_pitch));
    }
  }

  //=== RGBA32F Images ===----------------------------------------------------//

  //! The size of a decoded image, in pixels.
  using ImageExtent = Extent<uint32_t>;

  [[nodiscard]] auto PixelCount(const ImageExtent extent) noexcept
    -> std::size_t
  {
    return static_cast<std::size_t>(extent.width)
      * static_cast<std::size_t>(extent.height);
  }

  //! Whether a decoder may decode an image of `extent` to `format`; checked
  //! before the decoder allocates.
  [[nodiscard]] auto Fits(
    const ImageExtent extent, const Format format) noexcept -> bool
  {
    return ScratchImage::CanHold(extent.width, extent.height, format);
  }

  //! The extent a decoder returned, as the unsigned extent of an image.
  [[nodiscard]] auto ExtentOf(const int width, const int height) noexcept
    -> ImageExtent
  {
    return {
      .width = static_cast<uint32_t>((std::max)(width, 0)),
      .height = static_cast<uint32_t>((std::max)(height, 0)),
    };
  }

  //! The extent and channel count in the header of an image stb_image reads.
  struct StbHeader final {
    ImageExtent extent;
    int channels = 0;
  };

  //! Reads the header of `bytes` without decoding its pixels.
  [[nodiscard]] auto ReadStbHeader(std::span<const std::byte> bytes) noexcept
    -> std::optional<StbHeader>
  {
    int width = 0;
    int height = 0;
    int channels = 0;
    if (stbi_info_from_memory(AsUChars(bytes), static_cast<int>(bytes.size()),
          &width, &height, &channels)
      == 0) {
      return std::nullopt;
    }
    return StbHeader {
      .extent = ExtentOf(width, height),
      .channels = channels,
    };
  }

  constexpr auto kRgba32FBytesPerPixel
    = static_cast<uint32_t>(4U * sizeof(float));

  //! The interleaved RGBA32F pixels of an image, top row first.
  [[nodiscard]] auto Rgba32FPixels(const float* rgba, const ImageExtent extent)
    -> std::span<const float>
  {
    return { rgba, PixelCount(extent) * 4U };
  }

  //! An RGBA32F image of the interleaved pixels, top row first; empty when
  //! the decoder returned an extent it was not checked for.
  [[nodiscard]] auto Rgba32FImage(
    std::span<const float> rgba, const ImageExtent extent) -> ScratchImage
  {
    if (!Fits(extent, Format::kRGBA32Float)) {
      return {};
    }
    const auto bytes = std::as_bytes(rgba);
    return ScratchImage::CreateFromData(extent.width, extent.height,
      Format::kRGBA32Float, extent.width * kRgba32FBytesPerPixel,
      std::vector<std::byte>(bytes.begin(), bytes.end()));
  }

  //=== EXR Decoder ===-------------------------------------------------------//

  auto ReleaseExrError(const char* error) noexcept -> void
  {
    if (error != nullptr) {
      FreeEXRErrorMessage(error);
    }
  }

  //! RAII wrapper for EXRHeader.
  struct EXRHeaderGuard {
    EXRHeader header {};
    bool initialized { false };

    EXRHeaderGuard() { InitEXRHeader(&header); }
    ~EXRHeaderGuard()
    {
      if (initialized) {
        FreeEXRHeader(&header);
      }
    }

    OXYGEN_MAKE_NON_COPYABLE(EXRHeaderGuard)
    OXYGEN_MAKE_NON_MOVABLE(EXRHeaderGuard)
  };

  //! The headers of the parts of a multipart EXR, which tinyexr allocates.
  class ExrPartHeaders final {
  public:
    ExrPartHeaders() = default;
    ~ExrPartHeaders()
    {
      for (auto* header : Headers()) {
        FreeEXRHeader(header);
        std::free(header); // NOLINT(*-no-malloc,*-owning-memory)
      }
      // NOLINTNEXTLINE(*-no-malloc,*-owning-memory)
      std::free(static_cast<void*>(headers_));
    }

    OXYGEN_MAKE_NON_COPYABLE(ExrPartHeaders)
    OXYGEN_MAKE_NON_MOVABLE(ExrPartHeaders)

    [[nodiscard]] auto Parse(
      EXRVersion& version, std::span<const std::byte> bytes) noexcept -> bool
    {
      const char* error = nullptr;
      const auto result = ParseEXRMultipartHeaderFromMemory(
        &headers_, &count_, &version, AsUChars(bytes), bytes.size(), &error);
      ReleaseExrError(error);
      return result == TINYEXR_SUCCESS;
    }

    [[nodiscard]] auto Headers() const noexcept -> std::span<EXRHeader* const>
    {
      if (headers_ == nullptr || count_ <= 0) {
        return {};
      }
      return { headers_, static_cast<std::size_t>(count_) };
    }

    [[nodiscard]] auto ForLoading() const noexcept -> const EXRHeader**
    {
      return const_cast<const EXRHeader**>(headers_);
    }

  private:
    EXRHeader** headers_ = nullptr;
    int count_ = 0;
  };

  //! The images of the parts of a multipart EXR, one per header.
  class ExrPartImages final {
  public:
    explicit ExrPartImages(const std::size_t count)
      : images_(count)
    {
      for (auto& image : images_) {
        InitEXRImage(&image);
      }
    }

    ~ExrPartImages()
    {
      for (auto& image : images_) {
        FreeEXRImage(&image);
      }
    }

    OXYGEN_MAKE_NON_COPYABLE(ExrPartImages)
    OXYGEN_MAKE_NON_MOVABLE(ExrPartImages)

    [[nodiscard]] auto Data() noexcept -> EXRImage* { return images_.data(); }

    [[nodiscard]] auto At(const std::size_t index) const -> const EXRImage&
    {
      return images_.at(index);
    }

  private:
    std::vector<EXRImage> images_;
  };

  //! The extent of the data window of an EXR part; an extent that is empty
  //! or wider than 32 bits is zero.
  [[nodiscard]] auto ExrExtent(const EXRHeader& header) noexcept -> ImageExtent
  {
    const auto texels
      = [](const int first, const int last) noexcept -> uint32_t {
      const auto count = int64_t { last } - int64_t { first } + 1;
      return count > 0
          && std::cmp_less_equal(count, std::numeric_limits<uint32_t>::max())
        ? static_cast<uint32_t>(count)
        : 0U;
    };
    const auto& window = header.data_window;
    return {
      .width = texels(window.min_x, window.max_x),
      .height = texels(window.min_y, window.max_y),
    };
  }

  //! Checks a parsed EXR part before tinyexr loads it: it has channels, and
  //! both its RGBA32F image and the float planes tinyexr decodes it to fit a
  //! ScratchImage.
  [[nodiscard]] auto CheckExrPart(const EXRHeader& header) noexcept
    -> std::optional<TextureImportError>
  {
    if (header.num_channels <= 0 || header.channels == nullptr
      || header.requested_pixel_types == nullptr) {
      return TextureImportError::kCorruptedData;
    }
    const auto extent = ExrExtent(header);
    if (!Fits(extent, Format::kRGBA32Float)) {
      return TextureImportError::kInvalidDimensions;
    }
    // Fits bounds the pixel count, so the planes' size cannot overflow.
    const auto plane_bytes = PixelCount(extent) * sizeof(float)
      * static_cast<std::size_t>(header.num_channels);
    if (plane_bytes > ScratchImage::kMaxBytes) {
      return TextureImportError::kInvalidDimensions;
    }
    return std::nullopt;
  }

  //! Has tinyexr decode every channel of the header as 32-bit float.
  auto RequestFloatPixels(EXRHeader& header) -> void
  {
    std::ranges::fill(std::span(header.requested_pixel_types,
                        static_cast<std::size_t>(header.num_channels)),
      TINYEXR_PIXELTYPE_FLOAT);
  }

  [[nodiscard]] auto ChannelName(const EXRChannelInfo& channel) noexcept
    -> std::string_view
  {
    const auto name = std::span(channel.name);
    return { name.begin(), std::ranges::find(name, '\0') };
  }

  [[nodiscard]] auto ChannelIndex(const EXRHeader& header,
    const std::string_view name) -> std::optional<std::size_t>
  {
    const auto channels = std::span(
      header.channels, static_cast<std::size_t>(header.num_channels));
    const auto it = std::ranges::find(channels, name, ChannelName);
    if (it == channels.end()) {
      return std::nullopt;
    }
    return static_cast<std::size_t>(
      std::ranges::distance(channels.begin(), it));
  }

  //! A channel plane decoded as float (see RequestFloatPixels); tinyexr hands
  //! every plane out as bytes.
  [[nodiscard]] auto FloatPlane(const unsigned char* plane,
    const std::size_t count) noexcept -> std::span<const float>
  {
    // NOLINTNEXTLINE(*-pro-type-reinterpret-cast)
    return { reinterpret_cast<const float*>(plane), count };
  }

  //! Interleaves the R, G, B and, when present, A planes of a decoded EXR
  //! part into RGBA32F; a part without alpha is opaque. A tiled part, whose
  //! pixels are in tiles rather than planes, is refused.
  [[nodiscard]] auto ExrPartToScratchImage(const EXRHeader& header,
    const EXRImage& image) -> Result<ScratchImage, TextureImportError>
  {
    if (image.images == nullptr || image.width <= 0 || image.height <= 0) {
      return Err(TextureImportError::kUnsupportedFormat);
    }
    // Channel indices come from the header and select the image's planes.
    if (image.num_channels != header.num_channels) {
      return Err(TextureImportError::kCorruptedData);
    }
    const auto red_channel = ChannelIndex(header, "R");
    const auto green_channel = ChannelIndex(header, "G");
    const auto blue_channel = ChannelIndex(header, "B");
    const auto alpha_channel = ChannelIndex(header, "A");
    if (!red_channel || !green_channel || !blue_channel) {
      return Err(TextureImportError::kUnsupportedFormat);
    }

    const auto extent = ExtentOf(image.width, image.height);
    const auto pixel_count = PixelCount(extent);
    const auto planes
      = std::span(image.images, static_cast<std::size_t>(image.num_channels));
    const bool planes_present = std::ranges::all_of(
      std::array { red_channel, green_channel, blue_channel, alpha_channel },
      [&planes](const std::optional<std::size_t>& channel) -> bool {
        return !channel || planes[*channel] != nullptr;
      });
    if (!planes_present) {
      return Err(TextureImportError::kCorruptedData);
    }
    const auto plane = [&planes, pixel_count](const std::size_t channel) {
      return FloatPlane(planes[channel], pixel_count);
    };
    const auto red = plane(*red_channel);
    const auto green = plane(*green_channel);
    const auto blue = plane(*blue_channel);
    const auto alpha
      = alpha_channel ? plane(*alpha_channel) : std::span<const float> {};

    auto rgba = std::vector<float>(pixel_count * 4U);
    const auto pixels = std::span(rgba);
    for (std::size_t i = 0; i < pixel_count; ++i) {
      const auto pixel = pixels.subspan(i * 4U, 4U);
      pixel[0] = red[i];
      pixel[1] = green[i];
      pixel[2] = blue[i];
      pixel[3] = alpha.empty() ? 1.0F : alpha[i];
    }
    return Ok(Rgba32FImage(rgba, extent));
  }

  //! Decodes the first scanline part of a multipart EXR. Every part is loaded,
  //! so every part is checked first.
  [[nodiscard]] auto DecodeExrMultipart(std::span<const std::byte> bytes,
    EXRVersion& version) -> Result<ScratchImage, TextureImportError>
  {
    auto headers = ExrPartHeaders {};
    if (!headers.Parse(version, bytes)) {
      return Err(TextureImportError::kCorruptedData);
    }

    const auto parts = headers.Headers();
    if (parts.empty()) {
      return Err(TextureImportError::kCorruptedData);
    }
    for (const auto* header : parts) {
      if (const auto refused = CheckExrPart(*header)) {
        return Err(*refused);
      }
    }
    const auto part = std::ranges::find_if(
      parts, [](const EXRHeader* header) { return header->tiled == 0; });
    if (part == parts.end()) {
      return Err(TextureImportError::kUnsupportedFormat);
    }
    for (auto* header : parts) {
      RequestFloatPixels(*header);
    }

    auto images = ExrPartImages(parts.size());
    const char* error = nullptr;
    const auto result = LoadEXRMultipartImageFromMemory(images.Data(),
      headers.ForLoading(), static_cast<unsigned int>(parts.size()),
      AsUChars(bytes), bytes.size(), &error);
    ReleaseExrError(error);
    if (result != TINYEXR_SUCCESS) {
      return Err(TextureImportError::kDecodeFailed);
    }

    const auto index
      = static_cast<std::size_t>(std::ranges::distance(parts.begin(), part));
    return ExrPartToScratchImage(**part, images.At(index));
  }

  //! Checks the header of a single-part EXR before anything is decoded.
  [[nodiscard]] auto CheckExrSinglePart(std::span<const std::byte> bytes,
    EXRVersion& version) -> std::optional<TextureImportError>
  {
    const char* error = nullptr;
    EXRHeaderGuard header;
    const auto result = ParseEXRHeaderFromMemory(
      &header.header, &version, AsUChars(bytes), bytes.size(), &error);
    ReleaseExrError(error);
    if (result != TINYEXR_SUCCESS) {
      return TextureImportError::kCorruptedData;
    }
    header.initialized = true;
    return CheckExrPart(header.header);
  }

  //! Decodes an EXR to RGBA32F: a single-part file with tinyexr's API that
  //! reads it to interleaved RGBA (a one-channel file to grey), a multipart
  //! file by its first scanline part.
  [[nodiscard]] auto DecodeExrToScratchImage(std::span<const std::byte> bytes)
    -> Result<ScratchImage, TextureImportError>
  {
    EXRVersion version {};
    if (ParseEXRVersionFromMemory(&version, AsUChars(bytes), bytes.size())
      != TINYEXR_SUCCESS) {
      return Err(TextureImportError::kCorruptedData);
    }
    if (version.multipart != 0) {
      return DecodeExrMultipart(bytes, version);
    }
    if (const auto refused = CheckExrSinglePart(bytes, version)) {
      return Err(*refused);
    }

    float* decoded = nullptr;
    int width = 0;
    int height = 0;
    const char* error = nullptr;
    const auto result = LoadEXRFromMemory(
      &decoded, &width, &height, AsUChars(bytes), bytes.size(), &error);
    ReleaseExrError(error);
    const auto rgba = CBuffer<float>(decoded);
    if (result != TINYEXR_SUCCESS || rgba == nullptr) {
      return Err(TextureImportError::kDecodeFailed);
    }
    const auto extent = ExtentOf(width, height);
    return Ok(Rgba32FImage(Rgba32FPixels(rgba.get(), extent), extent));
  }

  //=== HDR (Radiance) Decoder ===--------------------------------------------//

  [[nodiscard]] auto DecodeHdrToScratchImage(std::span<const std::byte> bytes)
    -> Result<ScratchImage, TextureImportError>
  {
    const auto header = ReadStbHeader(bytes);
    if (!header) {
      return Err(TextureImportError::kDecodeFailed);
    }
    if (!Fits(header->extent, Format::kRGBA32Float)) {
      return Err(TextureImportError::kInvalidDimensions);
    }

    int width = 0;
    int height = 0;
    int channels_in_file = 0;
    const auto decoded = StbiImage<float>(
      stbi_loadf_from_memory(AsUChars(bytes), static_cast<int>(bytes.size()),
        &width, &height, &channels_in_file, STBI_rgb_alpha));
    if (decoded == nullptr) {
      return Err(TextureImportError::kDecodeFailed);
    }
    const auto extent = ExtentOf(width, height);
    return Ok(Rgba32FImage(Rgba32FPixels(decoded.get(), extent), extent));
  }

  //=== PNG Decoder (libspng) ===-------------------------------------------//

  struct SpngContextFree final {
    auto operator()(spng_ctx* context) const noexcept -> void
    {
      spng_ctx_free(context);
    }
  };

  //! The output libspng decodes a PNG to. A grey image keeps its one channel,
  //! or two with its alpha or its tRNS transparency, unless RGBA is forced;
  //! anything else decodes to RGBA. A 16-bit image keeps its 16 bits.
  struct PngOutput final {
    int spng_format = SPNG_FMT_RGBA8;
    Format format = Format::kRGBA8UNorm;
    uint32_t bytes_per_pixel = 4U;
  };

  [[nodiscard]] auto PngOutputFor(const spng_ihdr& ihdr, const bool has_trns,
    const DecodeOptions& options) noexcept -> PngOutput
  {
    constexpr auto kWideDepth = 16U;
    const bool wide = ihdr.bit_depth == kWideDepth;
    const auto rgba = wide ? PngOutput {
        .spng_format = SPNG_FMT_RGBA16,
        .format = Format::kRGBA16UNorm,
        .bytes_per_pixel = 8U,
      } : PngOutput {};
    if (options.force_rgba) {
      return rgba;
    }
    // libspng gives a grey image with an alpha channel, or a 16-bit grey
    // image, in its own layout (SPNG_FMT_PNG), host-endian; it adds the
    // alpha of tRNS transparency to a grey image only as GA8 or GA16.
    const bool grey = ihdr.color_type == SPNG_COLOR_TYPE_GRAYSCALE;
    const bool grey_alpha = ihdr.color_type == SPNG_COLOR_TYPE_GRAYSCALE_ALPHA;
    if (grey && has_trns) {
      return {
        .spng_format = wide ? SPNG_FMT_GA16 : SPNG_FMT_GA8,
        .format = wide ? Format::kRG16UNorm : Format::kRG8UNorm,
        .bytes_per_pixel = wide ? 4U : 2U,
      };
    }
    if (grey_alpha) {
      return {
        .spng_format = SPNG_FMT_PNG,
        .format = wide ? Format::kRG16UNorm : Format::kRG8UNorm,
        .bytes_per_pixel = wide ? 4U : 2U,
      };
    }
    if (grey) {
      return {
        .spng_format = wide ? SPNG_FMT_PNG : SPNG_FMT_G8,
        .format = wide ? Format::kR16UNorm : Format::kR8UNorm,
        .bytes_per_pixel = wide ? 2U : 1U,
      };
    }
    return rgba;
  }

  [[nodiscard]] auto DecodePngToScratchImage(std::span<const std::byte> bytes,
    const DecodeOptions& options) -> Result<ScratchImage, TextureImportError>
  {
    const auto context
      = std::unique_ptr<spng_ctx, SpngContextFree>(spng_ctx_new(0));
    if (context == nullptr) {
      return Err(TextureImportError::kOutOfMemory);
    }
    if (spng_set_png_buffer(context.get(), bytes.data(), bytes.size()) != 0) {
      return Err(TextureImportError::kDecodeFailed);
    }
    spng_ihdr ihdr {};
    if (spng_get_ihdr(context.get(), &ihdr) != 0) {
      return Err(TextureImportError::kDecodeFailed);
    }
    spng_trns trns {};
    const bool has_trns = spng_get_trns(context.get(), &trns) == 0;

    const auto output = PngOutputFor(ihdr, has_trns, options);
    if (!ScratchImage::CanHold(ihdr.width, ihdr.height, output.format)) {
      return Err(TextureImportError::kInvalidDimensions);
    }
    std::size_t decoded_size = 0;
    if (spng_decoded_image_size(
          context.get(), output.spng_format, &decoded_size)
        != 0
      || decoded_size == 0) {
      return Err(TextureImportError::kDecodeFailed);
    }
    auto pixel_data = std::vector<std::byte>(decoded_size);
    if (spng_decode_image(context.get(), pixel_data.data(), decoded_size,
          output.spng_format, SPNG_DECODE_TRNS)
      != 0) {
      return Err(TextureImportError::kDecodeFailed);
    }

    // CanHold bounds the image, so its row fits 32 bits.
    const auto row_pitch = ihdr.width * output.bytes_per_pixel;
    return Ok(ScratchImage::CreateFromData(ihdr.width, ihdr.height,
      output.format, row_pitch, std::move(pixel_data)));
  }

  //=== LDR Decoder (stb_image) ===-------------------------------------------//

  //! The format of a stb_image decode: one and two channels keep their
  //! channels, three are expanded to RGBA; a 16-bit image keeps its 16 bits.
  [[nodiscard]] auto LdrFormat(const int channels, const bool wide) noexcept
    -> Format
  {
    switch (channels) {
    case 1:
      return wide ? Format::kR16UNorm : Format::kR8UNorm;
    case 2:
      return wide ? Format::kRG16UNorm : Format::kRG8UNorm;
    default:
      return wide ? Format::kRGBA16UNorm : Format::kRGBA8UNorm;
    }
  }

  //! Expands RGB pixels to opaque RGBA.
  template <typename Channel>
  [[nodiscard]] auto ExpandRgbToRgba(std::span<const Channel> rgb)
    -> std::vector<std::byte>
  {
    auto rgba = std::vector<Channel>(rgb.size() / 3U * 4U);
    for (auto&& [source, target] : std::views::zip(
           rgb | std::views::chunk(3), rgba | std::views::chunk(4))) {
      std::ranges::copy(source, target.begin());
      target[3] = std::numeric_limits<Channel>::max();
    }
    return CopyBytes(rgba.data(), rgba.size());
  }

  //! Whether `bytes` start a binary PNM image, P5 (grey) or P6 (RGB): the
  //! PNM forms stb_image reads.
  [[nodiscard]] auto IsPnmSignature(std::span<const std::byte> bytes) noexcept
    -> bool
  {
    return StartsWithText(bytes, "P5") || StartsWithText(bytes, "P6");
  }

  //! Puts big-endian 16-bit `samples` in host order, in place.
  auto ToHostOrder(const std::span<stbi_us> samples) noexcept -> void
  {
    if constexpr (std::endian::native == std::endian::little) {
      std::ranges::transform(samples, samples.begin(),
        [](const stbi_us sample) -> stbi_us { return std::byteswap(sample); });
    }
  }

  //! Decodes the pixels of an image stb_image reads, of `Channel` values
  //! (stbi_uc or stbi_us), as `format`.
  template <typename Channel>
  [[nodiscard]] auto DecodeStbPixels(std::span<const std::byte> bytes,
    const StbHeader& header, const int desired_channels, const Format format)
    -> Result<ScratchImage, TextureImportError>
  {
    int width = 0;
    int height = 0;
    int channels_in_file = 0;
    const auto decoded = [&] -> StbiImage<Channel> {
      const auto* data = AsUChars(bytes);
      const auto size = static_cast<int>(bytes.size());
      if constexpr (std::is_same_v<Channel, stbi_us>) {
        return StbiImage<Channel>(stbi_load_16_from_memory(
          data, size, &width, &height, &channels_in_file, desired_channels));
      } else {
        return StbiImage<Channel>(stbi_load_from_memory(
          data, size, &width, &height, &channels_in_file, desired_channels));
      }
    }();
    if (decoded == nullptr || channels_in_file != header.channels) {
      return Err(TextureImportError::kDecodeFailed);
    }

    const auto extent = ExtentOf(width, height);
    if (!Fits(extent, format)) {
      return Err(TextureImportError::kDecodeFailed);
    }
    const int channels
      = (desired_channels != 0) ? desired_channels : header.channels;
    const auto decoded_pixels = std::span(
      decoded.get(), PixelCount(extent) * static_cast<std::size_t>(channels));
    if constexpr (std::is_same_v<Channel, stbi_us>) {
      // stb_image copies a 16-bit PNM's samples as the file stores them,
      // big-endian; it returns every other 16-bit image in host order.
      if (IsPnmSignature(bytes)) {
        ToHostOrder(decoded_pixels);
      }
    }
    auto pixel_data = channels == 3
      ? ExpandRgbToRgba<Channel>(decoded_pixels)
      : CopyBytes(decoded_pixels.data(), decoded_pixels.size());

    const auto row_pitch
      = static_cast<uint32_t>(graphics::detail::RowBytes(format, extent.width));
    return Ok(ScratchImage::CreateFromData(
      extent.width, extent.height, format, row_pitch, std::move(pixel_data)));
  }

  //! Decodes an image stb_image reads (JPEG, BMP, TGA, PSD, PNM, ...).
  [[nodiscard]] auto DecodeLdrToScratchImage(std::span<const std::byte> bytes,
    const DecodeOptions& options) -> Result<ScratchImage, TextureImportError>
  {
    const auto header = ReadStbHeader(bytes);
    if (!header) {
      return Err(TextureImportError::kDecodeFailed);
    }
    const bool wide = stbi_is_16_bit_from_memory(
                        AsUChars(bytes), static_cast<int>(bytes.size()))
      != 0;
    const int desired_channels = options.force_rgba ? STBI_rgb_alpha : 0;
    const int channels
      = (desired_channels != 0) ? desired_channels : header->channels;
    const auto format = LdrFormat(channels, wide);
    if (!Fits(header->extent, format)) {
      return Err(TextureImportError::kInvalidDimensions);
    }
    return wide
      ? DecodeStbPixels<stbi_us>(bytes, *header, desired_channels, format)
      : DecodeStbPixels<stbi_uc>(bytes, *header, desired_channels, format);
  }

  //=== WebP Decoder (libwebp) ===--------------------------------------------//

  //! Detects a RIFF container of the WebP form ("RIFF", size, "WEBP").
  [[nodiscard]] auto IsWebpSignature(std::span<const std::byte> bytes) noexcept
    -> bool
  {
    constexpr auto kFormOffset = std::size_t { 8 };
    return bytes.size() >= kFormOffset && StartsWithText(bytes, "RIFF")
      && StartsWithText(bytes.subspan(kFormOffset), "WEBP");
  }

  [[nodiscard]] auto WebpError(const VP8StatusCode status) -> TextureImportError
  {
    switch (status) {
    case VP8_STATUS_OUT_OF_MEMORY:
      return TextureImportError::kOutOfMemory;
    case VP8_STATUS_UNSUPPORTED_FEATURE:
      return TextureImportError::kUnsupportedFormat;
    case VP8_STATUS_BITSTREAM_ERROR:
    case VP8_STATUS_NOT_ENOUGH_DATA:
      return TextureImportError::kCorruptedData;
    default:
      return TextureImportError::kDecodeFailed;
    }
  }

  //! Decodes a still WebP image, lossy or lossless, to RGBA8. An animated
  //! WebP is not a texture and is refused.
  [[nodiscard]] auto DecodeWebpToScratchImage(std::span<const std::byte> bytes)
    -> Result<ScratchImage, TextureImportError>
  {
    auto features = WebPBitstreamFeatures {};
    if (const auto status
      = WebPGetFeatures(AsUChars(bytes), bytes.size(), &features);
      status != VP8_STATUS_OK) {
      return Err(WebpError(status));
    }
    if (features.has_animation != 0) {
      return Err(TextureImportError::kUnsupportedFormat);
    }

    // VP8 and VP8L store each extent in 14 bits, and libwebp refuses a still
    // image whose canvas differs from its bitstream's extent, so every WebP
    // image fits.
    constexpr auto kLargestWebpExtent = uint64_t { 1U } << 14U;
    constexpr auto kBytesPerPixel = 4U;
    static_assert(kLargestWebpExtent * kLargestWebpExtent * kBytesPerPixel
      <= ScratchImage::kMaxBytes);
    const auto extent = ExtentOf(features.width, features.height);
    const auto row_pitch = extent.width * kBytesPerPixel;
    auto pixel_data
      = std::vector<std::byte>(PixelCount(extent) * kBytesPerPixel);
    if (WebPDecodeRGBAInto(AsUChars(bytes), bytes.size(),
          AsWritableUChars(pixel_data), pixel_data.size(),
          static_cast<int>(row_pitch))
      == nullptr) {
      return Err(TextureImportError::kDecodeFailed);
    }

    return Ok(ScratchImage::CreateFromData(extent.width, extent.height,
      Format::kRGBA8UNorm, row_pitch, std::move(pixel_data)));
  }

  //=== KTX2 Decoder (libktx, Basis Universal) ===----------------------------//

  //! Detects the KTX 2.0 file identifier.
  [[nodiscard]] auto IsKtx2Signature(std::span<const std::byte> bytes) noexcept
    -> bool
  {
    constexpr auto kIdentifier = std::to_array<std::byte>({
      std::byte { 0xAB },
      std::byte { 'K' },
      std::byte { 'T' },
      std::byte { 'X' },
      std::byte { ' ' },
      std::byte { '2' },
      std::byte { '0' },
      std::byte { 0xBB },
      std::byte { '\r' },
      std::byte { '\n' },
      std::byte { 0x1A },
      std::byte { '\n' },
    });
    return std::ranges::starts_with(bytes, kIdentifier);
  }

  struct KtxTextureDeleter final {
    auto operator()(ktxTexture2* texture) const noexcept -> void
    {
      ktxTexture2_Destroy(texture);
    }
  };

  using KtxTexturePtr = std::unique_ptr<ktxTexture2, KtxTextureDeleter>;

  [[nodiscard]] auto KtxError(const KTX_error_code code) -> TextureImportError
  {
    switch (code) {
    case KTX_OUT_OF_MEMORY:
      return TextureImportError::kOutOfMemory;
    case KTX_FILE_DATA_ERROR:
    case KTX_FILE_UNEXPECTED_EOF:
    case KTX_UNKNOWN_FILE_FORMAT:
      return TextureImportError::kCorruptedData;
    case KTX_UNSUPPORTED_TEXTURE_TYPE:
    case KTX_UNSUPPORTED_FEATURE:
      return TextureImportError::kUnsupportedFormat;
    default:
      return TextureImportError::kDecodeFailed;
    }
  }

  //! Decodes a KTX2 texture compressed with Basis Universal (ETC1S or UASTC,
  //! zstd supercompressed or not) by transcoding its base level to RGBA8.
  /*!
   The decoded image is one 2D image, top row first like every other decoder:
   a texture stored bottom-up (`KTXorientation` "u") is flipped. The cook
   regenerates the mip chain, so the file's other levels are not read. A KTX2
   texture in any other encoding (raw or GPU block formats), or with array
   layers, cube faces or depth, is refused.
  */
  [[nodiscard]] auto DecodeKtx2ToScratchImage(std::span<const std::byte> bytes)
    -> Result<ScratchImage, TextureImportError>
  {
    ktxTexture2* created = nullptr;
    if (const auto code = ktxTexture2_CreateFromMemory(AsUChars(bytes),
          bytes.size(), KTX_TEXTURE_CREATE_LOAD_IMAGE_DATA_BIT, &created);
      code != KTX_SUCCESS) {
      return Err(KtxError(code));
    }
    const auto texture = KtxTexturePtr(created);

    if (texture->isArray || texture->isCubemap || texture->numLayers > 1U
      || texture->numFaces > 1U) {
      return Err(TextureImportError::kArrayLayerCountInvalid);
    }
    if (texture->numDimensions > 2U || texture->baseDepth > 1U) {
      return Err(TextureImportError::kDepthInvalidFor2D);
    }
    if (!ktxTexture2_NeedsTranscoding(texture.get())) {
      return Err(TextureImportError::kUnsupportedFormat);
    }
    const auto width = texture->baseWidth;
    const auto height = texture->baseHeight;
    if (!ScratchImage::CanHold(width, height, Format::kRGBA8UNorm)) {
      return Err(TextureImportError::kInvalidDimensions);
    }
    if (const auto code
      = ktxTexture2_TranscodeBasis(texture.get(), KTX_TTF_RGBA32, 0);
      code != KTX_SUCCESS) {
      return Err(KtxError(code));
    }

    auto offset = ktx_size_t { 0 };
    if (const auto code
      = ktxTexture2_GetImageOffset(texture.get(), 0U, 0U, 0U, &offset);
      code != KTX_SUCCESS) {
      return Err(KtxError(code));
    }
    constexpr auto kBytesPerPixel = 4U;
    const auto row_pitch = width * kBytesPerPixel;
    const auto image_size
      = static_cast<std::size_t>(row_pitch) * static_cast<std::size_t>(height);
    const auto data
      = std::as_bytes(std::span(texture->pData, texture->dataSize));
    if (offset > data.size() || image_size > data.size() - offset) {
      return Err(TextureImportError::kCorruptedData);
    }
    const auto image = data.subspan(offset, image_size);
    auto pixel_data = std::vector<std::byte>(image.begin(), image.end());

    if (texture->orientation.y == KTX_ORIENT_Y_UP) {
      FlipImageY(pixel_data, row_pitch);
    }
    return Ok(ScratchImage::CreateFromData(
      width, height, Format::kRGBA8UNorm, row_pitch, std::move(pixel_data)));
  }

  //=== File Reading Utility ===----------------------------------------------//

  [[nodiscard]] auto FitsStb(std::span<const std::byte> bytes) noexcept -> bool
  {
    return bytes.size()
      <= static_cast<std::size_t>(std::numeric_limits<int>::max());
  }

  //=== Format Dispatch ===---------------------------------------------------//

  //! Decodes `bytes` with the decoder its signature, or its extension hint,
  //! selects; the image is top row first.
  [[nodiscard]] auto DecodeByFormat(std::span<const std::byte> bytes,
    const DecodeOptions& options) -> Result<ScratchImage, TextureImportError>
  {
    const auto ext_lower = ToLower(options.extension_hint);
    if (IsExrSignature(bytes) || ext_lower == ".exr") {
      return DecodeExrToScratchImage(bytes);
    }
    if (IsHdrSignature(bytes) || ext_lower == ".hdr") {
      return DecodeHdrToScratchImage(bytes);
    }
    if (IsWebpSignature(bytes)) {
      return DecodeWebpToScratchImage(bytes);
    }
    if (IsKtx2Signature(bytes)) {
      return DecodeKtx2ToScratchImage(bytes);
    }
    if (IsDdsSignature(bytes)) {
      return DecodeDdsToScratchImage(bytes);
    }
    if (IsPngSignature(bytes)) {
      return DecodePngToScratchImage(bytes, options);
    }
    return DecodeLdrToScratchImage(bytes, options);
  }

} // namespace

auto ReadImageFile(const std::filesystem::path& path)
  -> Result<serio::ByteBuffer, TextureImportError>
{
  const auto file = serio::NativeFile::Open(path,
    serio::OpenSpec {
      .sharing = serio::Sharing::kReadDelete,
      .hint = serio::AccessHint::kSequential,
    });
  if (!file) {
    return Err(file.error() == serio::Error::kNotFound
        ? TextureImportError::kFileNotFound
        : TextureImportError::kFileReadFailed);
  }
  auto bytes = serio::ReadAll(*file, kDefaultMaxSourceBytes);
  if (!bytes) {
    return Err(bytes.error() == serio::Error::kTooLarge
        ? TextureImportError::kSourceTooLarge
        : TextureImportError::kFileReadFailed);
  }
  if (bytes->Empty()) {
    return Err(TextureImportError::kFileReadFailed);
  }
  return Ok(std::move(bytes).value());
}

//=== Format Detection ===----------------------------------------------------//

auto IsExrSignature(std::span<const std::byte> bytes) noexcept -> bool
{
  constexpr std::array magic {
    std::byte { 0x76 },
    std::byte { 0x2F },
    std::byte { 0x31 },
    std::byte { 0x01 },
  };
  return std::ranges::starts_with(bytes, magic);
}

auto IsHdrSignature(std::span<const std::byte> bytes) noexcept -> bool
{
  // Radiance HDR signature: "#?RADIANCE" or "#?RGBE"
  return StartsWithText(bytes, "#?RADIANCE") || StartsWithText(bytes, "#?RGBE");
}

auto IsHdrFormat(
  std::span<const std::byte> bytes, std::string_view extension) noexcept -> bool
{
  // Check signatures first
  if (IsExrSignature(bytes) || IsHdrSignature(bytes)) {
    return true;
  }

  // Check extension hint
  if (!extension.empty()) {
    const auto ext_lower = ToLower(extension);
    if (ext_lower == ".exr" || ext_lower == ".hdr") {
      return true;
    }
  }

  // Also check stb_image's HDR detection
  return !bytes.empty() && FitsStb(bytes)
    && stbi_is_hdr_from_memory(AsUChars(bytes), static_cast<int>(bytes.size()))
    != 0;
}

//=== Unified Decode API ===--------------------------------------------------//

auto DecodeToScratchImage(std::span<const std::byte> bytes,
  const DecodeOptions& options) -> Result<ScratchImage, TextureImportError>
{
  if (bytes.empty()) {
    return Err(TextureImportError::kCorruptedData);
  }
  // stb_image takes the input's length as an int.
  if (!FitsStb(bytes)) {
    return Err(TextureImportError::kSourceTooLarge);
  }

  auto image = DecodeByFormat(bytes, options);
  if (!image) {
    return image;
  }
  // Every decoder checks the extent before it allocates; an image that still
  // came out empty is one the decoder could not produce.
  if (!image->IsValid()) {
    return Err(TextureImportError::kDecodeFailed);
  }
  if (options.flip_y) {
    const auto row_pitch = image->GetImage(0, 0).row_pitch_bytes;
    FlipImageY(image->GetMutablePixels(0, 0), row_pitch);
  }
  return image;
}

auto DecodeToScratchImage(const std::filesystem::path& path,
  const DecodeOptions& options) -> Result<ScratchImage, TextureImportError>
{
  // Read file
  auto bytes_result = ReadImageFile(path);
  if (!bytes_result) {
    return Err(bytes_result.error());
  }

  // Create options with extension hint
  DecodeOptions opts_with_ext = options;
  if (opts_with_ext.extension_hint.empty()) {
    opts_with_ext.extension_hint = path.extension().string();
  }

  return DecodeToScratchImage(bytes_result->Bytes(), opts_with_ext);
}

} // namespace oxygen::content::import
