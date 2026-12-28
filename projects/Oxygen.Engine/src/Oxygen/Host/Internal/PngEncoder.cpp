//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <fmt/format.h>
#include <spng.h>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Host/Internal/PngEncoder.h>

namespace oxygen::host {

namespace {

  struct ContextDeleter {
    auto operator()(spng_ctx* context) const noexcept -> void
    {
      spng_ctx_free(context);
    }
  };

  //! Frees the buffer that libspng allocates with `malloc`.
  struct BufferDeleter {
    auto operator()(std::byte* buffer) const noexcept -> void
    {
      std::free(buffer); // NOLINT(*-no-malloc,*-owning-memory)
    }
  };

  auto DropAlpha(const std::span<const std::byte> rgba)
    -> std::vector<std::byte>
  {
    constexpr std::size_t kRgbBytes = 3U;
    auto rgb = std::vector<std::byte> {};
    rgb.reserve(rgba.size() / RgbaImage::kBytesPerPixel * kRgbBytes);
    for (auto rest = rgba; !rest.empty();
      rest = rest.subspan(RgbaImage::kBytesPerPixel)) {
      rgb.append_range(rest.first(kRgbBytes));
    }
    return rgb;
  }

} // namespace

auto EncodePng(const RgbaImage& image)
  -> Result<std::vector<std::byte>, std::string>
{
  const auto expected_bytes
    = std::size_t { image.width } * image.height * RgbaImage::kBytesPerPixel;
  if (expected_bytes == 0U || image.bytes.size() != expected_bytes) {
    return Err(fmt::format("an image of {}x{} pixels cannot have {} bytes",
      image.width, image.height, image.bytes.size()));
  }
  const auto rgb = DropAlpha(image.bytes);

  constexpr std::uint8_t kBitDepth = 8U;
  auto header = spng_ihdr {};
  header.width = image.width;
  header.height = image.height;
  header.bit_depth = kBitDepth;
  header.color_type = SPNG_COLOR_TYPE_TRUECOLOR;

  const auto context
    = std::unique_ptr<spng_ctx, ContextDeleter>(spng_ctx_new(SPNG_CTX_ENCODER));
  if (context == nullptr) {
    return Err(std::string("out of memory"));
  }
  auto error = spng_set_option(context.get(), SPNG_ENCODE_TO_BUFFER, 1);
  if (error == 0) {
    error = spng_set_ihdr(context.get(), &header);
  }
  if (error == 0) {
    error = spng_encode_image(context.get(), rgb.data(), rgb.size(),
      SPNG_FMT_PNG, SPNG_ENCODE_FINALIZE);
  }
  auto size = std::size_t { 0U };
  auto encoded = std::unique_ptr<std::byte, BufferDeleter> {};
  if (error == 0) {
    encoded.reset(static_cast<std::byte*>(
      spng_get_png_buffer(context.get(), &size, &error)));
  }
  if (error != 0 || encoded == nullptr) {
    return Err(std::string(spng_strerror(error)));
  }
  const auto png = std::span(encoded.get(), size);
  return Ok(std::vector<std::byte>(png.begin(), png.end()));
}

} // namespace oxygen::host
