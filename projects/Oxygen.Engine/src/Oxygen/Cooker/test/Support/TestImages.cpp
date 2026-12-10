//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <iterator>
#include <memory>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <ktx.h>
#include <spng.h>
#include <tinyexr.h>
#include <webp/encode.h>
#include <webp/types.h>

#include <Oxygen/Cooker/Import/ScratchImage.h>
#include <Oxygen/Cooker/test/Support/FileIo.h>
#include <Oxygen/Cooker/test/Support/TestImages.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedTempDir.h>

namespace oxygen::cooker::test {

namespace {

  struct Bgra final {
    uint8_t blue;
    uint8_t green;
    uint8_t red;
    uint8_t alpha;
  };

  constexpr auto kFileHeaderSize = uint32_t { 14U };
  constexpr auto kDibHeaderSize = uint32_t { 40U };
  constexpr auto kPixelOffset = kFileHeaderSize + kDibHeaderSize;
  constexpr auto kBytesPerPixel = uint32_t { 4U };
  constexpr auto kPixelsPerMeter = int32_t { 2835 };

  constexpr auto kSinglePixel
    = Bgra { .blue = 10U, .green = 20U, .red = 30U, .alpha = 255U };
  // VK_FORMAT_R8G8B8A8_UNORM; libktx does not install the Vulkan format enum.
  constexpr auto kVkFormatRgba8Unorm = ktx_uint32_t { 37U };
  constexpr auto kRgbaBytes = uint32_t { 4U };

  struct KtxTextureDeleter final {
    auto operator()(ktxTexture2* texture) const noexcept -> void
    {
      ktxTexture2_Destroy(texture);
    }
  };

  struct WebpDeleter final {
    auto operator()(uint8_t* bytes) const noexcept -> void { WebPFree(bytes); }
  };

  struct SpngContextDeleter final {
    auto operator()(spng_ctx* context) const noexcept -> void
    {
      spng_ctx_free(context);
    }
  };

  //! Frees what a C library allocated with malloc.
  struct CDeleter final {
    auto operator()(void* memory) const noexcept -> void
    {
      // NOLINTNEXTLINE(*-no-malloc, *-owning-memory)
      std::free(memory);
    }
  };

  auto PutBigEndian(std::vector<std::byte>& bytes, const std::size_t at,
    const uint32_t value) -> void
  {
    for (const auto index : std::views::iota(0U, 4U)) {
      bytes.at(at + index)
        = static_cast<std::byte>((value >> (8U * (3U - index))) & 0xFFU);
    }
  }

  auto PutLittleEndian(std::vector<std::byte>& bytes, const std::size_t at,
    const uint32_t value) -> void
  {
    for (const auto index : std::views::iota(0U, 4U)) {
      bytes.at(at + index)
        = static_cast<std::byte>((value >> (8U * index)) & 0xFFU);
    }
  }

  //! The CRC-32 a PNG chunk carries (ISO 3309, reflected 0xEDB88320).
  [[nodiscard]] auto Crc32(const std::span<const std::byte> bytes) -> uint32_t
  {
    constexpr auto kPolynomial = uint32_t { 0xEDB88320U };
    auto crc = uint32_t { 0xFFFFFFFFU };
    for (const auto byte : bytes) {
      crc ^= std::to_integer<uint32_t>(byte);
      for (auto bit = 0; bit < 8; ++bit) {
        crc = (crc & 1U) != 0U ? (crc >> 1U) ^ kPolynomial : crc >> 1U;
      }
    }
    return crc ^ 0xFFFFFFFFU;
  }

  constexpr auto kCycle = std::array {
    Bgra { .blue = 0U, .green = 0U, .red = 255U, .alpha = 255U }, // red
    Bgra { .blue = 255U, .green = 255U, .red = 255U, .alpha = 255U }, // white
    Bgra { .blue = 255U, .green = 0U, .red = 0U, .alpha = 255U }, // blue
    Bgra { .blue = 0U, .green = 255U, .red = 0U, .alpha = 255U }, // green
  };

} // namespace

auto MakeBmp(const uint32_t width, const uint32_t height)
  -> std::vector<std::byte>
{
  const auto pixel_count = width * height;
  const auto image_size = pixel_count * kBytesPerPixel;

  auto bytes = std::vector<std::byte> {};
  bytes.reserve(kPixelOffset + image_size);

  const auto push_u8 = [&bytes](const uint8_t value) -> void {
    bytes.push_back(std::byte { value });
  };
  const auto push_u16 = [&push_u8](const uint16_t value) -> void {
    const auto bits = static_cast<uint32_t>(value);
    push_u8(static_cast<uint8_t>(bits & 0xFFU));
    push_u8(static_cast<uint8_t>((bits >> 8U) & 0xFFU));
  };
  const auto push_u32 = [&push_u8](const uint32_t value) -> void {
    push_u8(static_cast<uint8_t>(value & 0xFFU));
    push_u8(static_cast<uint8_t>((value >> 8U) & 0xFFU));
    push_u8(static_cast<uint8_t>((value >> 16U) & 0xFFU));
    push_u8(static_cast<uint8_t>((value >> 24U) & 0xFFU));
  };
  const auto push_i32 = [&push_u32](const int32_t value) -> void {
    push_u32(static_cast<uint32_t>(value));
  };

  // File header.
  push_u8('B');
  push_u8('M');
  push_u32(kPixelOffset + image_size);
  push_u16(0U);
  push_u16(0U);
  push_u32(kPixelOffset);

  // BITMAPINFOHEADER.
  push_u32(kDibHeaderSize);
  push_i32(static_cast<int32_t>(width));
  push_i32(static_cast<int32_t>(height));
  push_u16(1U); // planes
  push_u16(32U); // bits per pixel
  push_u32(0U); // compression: none
  push_u32(image_size);
  push_i32(kPixelsPerMeter);
  push_i32(kPixelsPerMeter);
  push_u32(0U); // palette colors
  push_u32(0U); // important colors

  for (uint32_t index = 0U; index < pixel_count; ++index) {
    const auto pixel = (width == 1U && height == 1U)
      ? kSinglePixel
      : kCycle.at(index % kCycle.size());
    push_u8(pixel.blue);
    push_u8(pixel.green);
    push_u8(pixel.red);
    push_u8(pixel.alpha);
  }

  return bytes;
}

auto MakeWebp(const uint32_t width, const uint32_t height,
  const std::span<const std::byte> rgba) -> std::vector<std::byte>
{
  uint8_t* encoded = nullptr;
  const auto size = WebPEncodeLosslessRGBA(
    // NOLINTNEXTLINE(*-pro-type-reinterpret-cast)
    reinterpret_cast<const uint8_t*>(rgba.data()), static_cast<int>(width),
    static_cast<int>(height), static_cast<int>(width * kRgbaBytes), &encoded);
  const auto owner = std::unique_ptr<uint8_t, WebpDeleter>(encoded);
  EXPECT_NE(size, 0U) << "libwebp refused to encode the image";
  const auto bytes = std::as_bytes(std::span(owner.get(), size));
  return { bytes.begin(), bytes.end() };
}

auto MakeKtx2(const Ktx2Image& image) -> std::vector<std::byte>
{
  auto info = ktxTextureCreateInfo {};
  info.vkFormat = kVkFormatRgba8Unorm;
  info.baseWidth = image.width;
  info.baseHeight = image.height;
  info.baseDepth = 1U;
  info.numDimensions = 2U;
  info.numLevels = 1U;
  info.numLayers = 1U;
  info.numFaces = image.faces;
  info.isArray = KTX_FALSE;
  info.generateMipmaps = KTX_FALSE;
  ktxTexture2* created = nullptr;
  if (ktxTexture2_Create(&info, KTX_TEXTURE_CREATE_ALLOC_STORAGE, &created)
    != KTX_SUCCESS) {
    ADD_FAILURE() << "libktx refused to create the texture";
    return {};
  }
  const auto texture = std::unique_ptr<ktxTexture2, KtxTextureDeleter>(created);

  auto pixels = std::vector<std::byte>(image.rgba.begin(), image.rgba.end());
  if (image.bottom_up) {
    const auto row_bytes = std::size_t { image.width } * kRgbaBytes;
    auto rows = std::vector<std::byte> {};
    rows.reserve(pixels.size());
    for (const auto row : std::views::reverse(
           std::views::iota(std::size_t { 0 }, std::size_t { image.height }))) {
      const auto source = std::span(pixels).subspan(row * row_bytes, row_bytes);
      rows.insert(rows.end(), source.begin(), source.end());
    }
    pixels = std::move(rows);
    constexpr auto kBottomUp = std::to_array("ru");
    if (ktxHashList_AddKVPair(&texture->kvDataHead, KTX_ORIENTATION_KEY,
          static_cast<unsigned int>(kBottomUp.size()), kBottomUp.data())
      != KTX_SUCCESS) {
      ADD_FAILURE() << "libktx refused the orientation";
      return {};
    }
  }
  const auto storage
    = std::as_writable_bytes(std::span(texture->pData, texture->dataSize));
  for (const auto face : std::views::iota(0U, image.faces)) {
    auto offset = ktx_size_t { 0 };
    if (ktxTexture2_GetImageOffset(texture.get(), 0U, 0U, face, &offset)
        != KTX_SUCCESS
      || offset + pixels.size() > storage.size()) {
      ADD_FAILURE() << "libktx has no storage for face " << face;
      return {};
    }
    std::ranges::copy(pixels, storage.subspan(offset).begin());
  }

  if (image.encoding != Ktx2Encoding::kRaw) {
    auto params = ktxBasisParams {};
    params.structSize = sizeof(params);
    params.uastc
      = image.encoding == Ktx2Encoding::kUastc ? KTX_TRUE : KTX_FALSE;
    params.threadCount = 1U;
    if (ktxTexture2_CompressBasisEx(texture.get(), &params) != KTX_SUCCESS) {
      ADD_FAILURE() << "libktx refused to compress the texture";
      return {};
    }
  }

  // libktx writes to memory with malloc; a file keeps ownership with libktx.
  const auto directory = oxygen::testing::ScopedTempDir {};
  const auto path = directory.Path() / "texture.ktx2";
  if (ktxTexture2_WriteToNamedFile(texture.get(), path.string().c_str())
    != KTX_SUCCESS) {
    ADD_FAILURE() << "libktx refused to write the texture";
    return {};
  }
  return ReadBytes(path);
}

auto MakePng(const ImageSize extent, const PngColor color,
  const std::span<const std::byte> pixels, const PngOptions& options)
  -> std::vector<std::byte>
{
  const auto [width, height] = extent;
  const auto context = std::unique_ptr<spng_ctx, SpngContextDeleter>(
    spng_ctx_new(SPNG_CTX_ENCODER));
  auto ihdr = spng_ihdr {};
  ihdr.width = width;
  ihdr.height = height;
  ihdr.bit_depth = options.bit_depth;
  ihdr.color_type = [color] -> uint8_t {
    switch (color) {
    case PngColor::kGray:
      return SPNG_COLOR_TYPE_GRAYSCALE;
    case PngColor::kGrayAlpha:
      return SPNG_COLOR_TYPE_GRAYSCALE_ALPHA;
    case PngColor::kRgb:
      return SPNG_COLOR_TYPE_TRUECOLOR;
    case PngColor::kRgba:
      return SPNG_COLOR_TYPE_TRUECOLOR_ALPHA;
    }
    return SPNG_COLOR_TYPE_TRUECOLOR_ALPHA;
  }();
  auto trns = spng_trns {};
  trns.gray = options.transparent_gray.value_or(0U);
  if (context == nullptr
    || spng_set_option(context.get(), SPNG_ENCODE_TO_BUFFER, 1) != 0
    || spng_set_ihdr(context.get(), &ihdr) != 0
    || (options.transparent_gray.has_value()
      && spng_set_trns(context.get(), &trns) != 0)
    || spng_encode_image(context.get(), pixels.data(), pixels.size(),
         SPNG_FMT_PNG, SPNG_ENCODE_FINALIZE)
      != 0) {
    ADD_FAILURE() << "libspng refused to encode the image";
    return {};
  }
  auto size = std::size_t { 0 };
  auto error = 0;
  const auto encoded = std::unique_ptr<std::byte, CDeleter>(
    static_cast<std::byte*>(spng_get_png_buffer(context.get(), &size, &error)));
  if (encoded == nullptr || error != 0) {
    ADD_FAILURE() << "libspng has no encoded image";
    return {};
  }
  const auto bytes = std::span(encoded.get(), size);
  return { bytes.begin(), bytes.end() };
}

auto SetPngExtent(std::vector<std::byte>& png, const ImageSize extent) -> void
{
  const auto [width, height] = extent;
  // The 8-byte signature, then IHDR: length, type, width, height, ..., CRC.
  constexpr auto kIhdrType = std::size_t { 12U };
  constexpr auto kIhdrWidth = std::size_t { 16U };
  constexpr auto kIhdrHeight = std::size_t { 20U };
  constexpr auto kIhdrChecked = std::size_t { 17U }; // type and 13 data bytes
  constexpr auto kIhdrCrc = kIhdrType + kIhdrChecked;
  ASSERT_GE(png.size(), kIhdrCrc + 4U);
  PutBigEndian(png, kIhdrWidth, width);
  PutBigEndian(png, kIhdrHeight, height);
  PutBigEndian(
    png, kIhdrCrc, Crc32(std::span(png).subspan(kIhdrType, kIhdrChecked)));
}

auto MakeExr(const ImageSize extent, const std::span<const float> rgba,
  const uint32_t parts) -> std::vector<std::byte>
{
  const auto [width, height] = extent;
  // Channels in the alphabetical order EXR files keep: A, B, G, R.
  constexpr auto kChannels = std::array { 'A', 'B', 'G', 'R' };
  constexpr auto kSourceChannel = std::array { 3U, 2U, 1U, 0U };
  const auto pixel_count = std::size_t { width } * height;
  // tinyexr reads each plane as bytes holding its floats.
  auto planes = std::array<std::vector<unsigned char>, kChannels.size()> {};
  auto plane_pointers = std::array<unsigned char*, kChannels.size()> {};
  for (const auto channel : std::views::iota(0U, 4U)) {
    auto& plane = planes.at(channel);
    plane.resize(pixel_count * sizeof(float));
    for (const auto pixel : std::views::iota(std::size_t { 0 }, pixel_count)) {
      const auto value = rgba[(pixel * 4U) + kSourceChannel.at(channel)];
      std::memcpy(&plane.at(pixel * sizeof(float)), &value, sizeof(value));
    }
    plane_pointers.at(channel) = plane.data();
  }

  auto channel_infos = std::array<EXRChannelInfo, kChannels.size()> {};
  auto pixel_types = std::array<int, kChannels.size()> {};
  pixel_types.fill(TINYEXR_PIXELTYPE_FLOAT);
  for (const auto channel : std::views::iota(0U, 4U)) {
    channel_infos.at(channel).name[0] = kChannels.at(channel);
  }

  auto headers = std::vector<EXRHeader>(parts);
  auto images = std::vector<EXRImage>(parts);
  auto header_pointers = std::vector<const EXRHeader*> {};
  for (const auto part : std::views::iota(0U, parts)) {
    auto& header = headers.at(part);
    InitEXRHeader(&header);
    header.num_channels = static_cast<int>(kChannels.size());
    header.channels = channel_infos.data();
    header.pixel_types = pixel_types.data();
    header.requested_pixel_types = pixel_types.data();
    header.compression_type = TINYEXR_COMPRESSIONTYPE_NONE;
    const auto name = std::format("part{}", part);
    std::ranges::copy(name, std::begin(header.name));
    header_pointers.push_back(&header);

    auto& image = images.at(part);
    InitEXRImage(&image);
    image.images = plane_pointers.data();
    image.width = static_cast<int>(width);
    image.height = static_cast<int>(height);
    image.num_channels = static_cast<int>(kChannels.size());
  }

  unsigned char* memory = nullptr;
  const char* error = nullptr;
  const auto size = parts == 1U
    ? SaveEXRImageToMemory(images.data(), headers.data(), &memory, &error)
    : SaveEXRMultipartImageToMemory(
        images.data(), header_pointers.data(), parts, &memory, &error);
  const auto encoded = std::unique_ptr<unsigned char, CDeleter>(memory);
  if (size == 0U || encoded == nullptr) {
    ADD_FAILURE() << "tinyexr refused to encode the image: "
                  << (error != nullptr ? error : "");
    FreeEXRErrorMessage(error);
    return {};
  }
  const auto bytes = std::as_bytes(std::span(encoded.get(), size));
  return { bytes.begin(), bytes.end() };
}

auto SetExrExtent(std::vector<std::byte>& exr, const ImageSize extent) -> void
{
  const auto [width, height] = extent;
  // An attribute is its name, its type, a 4-byte size and its value; a box2i
  // is x min, y min, x max, y max.
  constexpr auto kAttribute = std::string_view { "dataWindow\0box2i\0", 17U };
  constexpr auto kSizeBytes = std::size_t { 4U };
  const auto pattern = std::as_bytes(std::span(kAttribute));
  auto found = 0;
  auto from = std::size_t { 0 };
  while (true) {
    const auto rest = std::span(exr).subspan(from);
    const auto match = std::ranges::search(rest, pattern);
    if (match.empty()) {
      break;
    }
    const auto box = from
      + static_cast<std::size_t>(
        std::ranges::distance(rest.begin(), match.end()))
      + kSizeBytes;
    ASSERT_GE(exr.size(), box + 16U);
    PutLittleEndian(exr, box, 0U);
    PutLittleEndian(exr, box + 4U, 0U);
    PutLittleEndian(exr, box + 8U, width - 1U);
    PutLittleEndian(exr, box + 12U, height - 1U);
    from = box + 16U;
    ++found;
  }
  EXPECT_GT(found, 0) << "the file has no data window";
}

auto MakeHdr(const ImageSize extent, const std::span<const std::byte> rgbe)
  -> std::vector<std::byte>
{
  const auto [width, height] = extent;
  const auto header = std::format(
    "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y {} +X {}\n", height, width);
  const auto text = std::as_bytes(std::span(header));
  auto bytes = std::vector<std::byte>(text.begin(), text.end());
  bytes.insert(bytes.end(), rgbe.begin(), rgbe.end());
  return bytes;
}

namespace {

  //! How a format `MakeImage` builds stores a texel: its channels and the
  //! bytes of each; none for any other format.
  struct TexelLayout final {
    uint32_t channels = 0;
    uint32_t channel_bytes = 0;
  };

  [[nodiscard]] auto LayoutOf(const Format format) noexcept -> TexelLayout
  {
    switch (format) {
    case Format::kRGBA8UNorm:
      return { .channels = 4U, .channel_bytes = 1U };
    case Format::kRGBA32Float:
      return { .channels = 4U, .channel_bytes = 4U };
    case Format::kR8UNorm:
      return { .channels = 1U, .channel_bytes = 1U };
    case Format::kRG8UNorm:
      return { .channels = 2U, .channel_bytes = 1U };
    case Format::kR16UNorm:
      return { .channels = 1U, .channel_bytes = 2U };
    case Format::kRG16UNorm:
      return { .channels = 2U, .channel_bytes = 2U };
    case Format::kRGBA16UNorm:
      return { .channels = 4U, .channel_bytes = 2U };
    default:
      return {};
    }
  }

  //! The byte offset of texel (`x`, `y`) in a slice whose rows lie
  //! `row_pitch` bytes apart.
  [[nodiscard]] auto TexelOffset(const TexelLayout& layout,
    const uint32_t row_pitch, const uint32_t x, const uint32_t y) -> std::size_t
  {
    return (static_cast<std::size_t>(y) * row_pitch)
      + (static_cast<std::size_t>(x) * layout.channels * layout.channel_bytes);
  }

} // namespace

auto MakeImage(const content::import::ScratchImageMeta& meta,
  const TexelFunction& texel) -> content::import::ScratchImage
{
  const auto layout = LayoutOf(meta.format);
  auto image = content::import::ScratchImage::Create(meta);
  if (layout.channels == 0U || !image.IsValid()) {
    ADD_FAILURE() << "MakeImage cannot build a " << to_string(meta.format)
                  << " image of " << meta.width << "x" << meta.height;
    return {};
  }
  for (uint16_t layer = 0; layer < meta.array_layers; ++layer) {
    for (uint32_t z = 0; z < image.SliceCount(0); ++z) {
      const auto row_pitch
        = image.GetSlice({ .array_layer = layer, .mip_level = 0, .slice = z })
            .row_pitch_bytes;
      const auto pixels = image.GetMutableSlice(
        { .array_layer = layer, .mip_level = 0, .slice = z });
      for (uint32_t y = 0; y < meta.height; ++y) {
        for (uint32_t x = 0; x < meta.width; ++x) {
          const auto value = texel({ .x = x, .y = y, .z = z });
          auto at = pixels.subspan(TexelOffset(layout, row_pitch, x, y));
          for (uint32_t c = 0; c < layout.channels; ++c) {
            const auto channel
              = at.subspan(static_cast<std::size_t>(c) * layout.channel_bytes,
                layout.channel_bytes);
            if (meta.format == Format::kRGBA32Float) {
              std::memcpy(channel.data(), &value.at(c), sizeof(float));
            } else {
              const auto max = layout.channel_bytes == 1U ? 255.0F : 65535.0F;
              const auto stored = static_cast<uint16_t>(
                std::lround(std::clamp(value.at(c), 0.0F, 1.0F) * max));
              std::memcpy(channel.data(), &stored, layout.channel_bytes);
            }
          }
        }
      }
    }
  }
  return image;
}

auto TexelAt(const content::import::ScratchImage& image,
  const TexelPosition& at) -> TexelValue
{
  const auto format = image.Meta().format;
  const auto layout = LayoutOf(format);
  if (layout.channels == 0U) {
    ADD_FAILURE() << "TexelAt cannot read a " << to_string(format) << " image";
    return {};
  }
  const auto slice = image.GetSlice(
    { .array_layer = at.layer, .mip_level = at.mip, .slice = at.z });
  const auto texel = slice.pixels.subspan(
    TexelOffset(layout, slice.row_pitch_bytes, at.x, at.y));
  auto value = TexelValue {};
  for (uint32_t c = 0; c < layout.channels; ++c) {
    const auto channel = texel.subspan(
      static_cast<std::size_t>(c) * layout.channel_bytes, layout.channel_bytes);
    if (format == Format::kRGBA32Float) {
      std::memcpy(&value.at(c), channel.data(), sizeof(float));
    } else {
      auto stored = uint16_t { 0 };
      std::memcpy(&stored, channel.data(), layout.channel_bytes);
      const auto max = layout.channel_bytes == 1U ? 255.0F : 65535.0F;
      value.at(c) = static_cast<float>(stored) / max;
    }
  }
  return value;
}

} // namespace oxygen::cooker::test
