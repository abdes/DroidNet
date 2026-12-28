//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <spng.h>

#include <Oxygen/Host/Internal/PngEncoder.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::host::EncodePng;
using oxygen::host::RgbaImage;

struct DecoderDeleter {
  auto operator()(spng_ctx* context) const noexcept -> void
  {
    spng_ctx_free(context);
  }
};

//! The colours of the encoded image survive, and its alpha does not: a view
//! whose alpha is zero is not transparent.
NOLINT_TEST(PngEncoder, KeepsColoursAndDropsAlpha)
{
  // Arrange: red with full, and blue with no alpha.
  const auto image = RgbaImage {
    .bytes
    = { std::byte { 255 }, std::byte { 0 }, std::byte { 0 }, std::byte { 255 },
      std::byte { 0 }, std::byte { 0 }, std::byte { 255 }, std::byte { 0 }, },
    .width = 2U,
    .height = 1U,
  };

  // Act
  const auto png = EncodePng(image);

  // Assert
  ASSERT_TRUE(png.has_value()) << png.error();
  const auto context
    = std::unique_ptr<spng_ctx, DecoderDeleter>(spng_ctx_new(0));
  ASSERT_EQ(spng_set_png_buffer(context.get(), png->data(), png->size()), 0);
  auto header = spng_ihdr {};
  ASSERT_EQ(spng_get_ihdr(context.get(), &header), 0);
  EXPECT_EQ(header.width, 2U);
  EXPECT_EQ(header.height, 1U);
  auto pixels = std::array<std::uint8_t, 8U> {};
  ASSERT_EQ(spng_decode_image(
              context.get(), pixels.data(), pixels.size(), SPNG_FMT_RGBA8, 0),
    0);
  EXPECT_EQ(
    pixels, (std::array<std::uint8_t, 8U> { 255, 0, 0, 255, 0, 0, 255, 255 }));
}

//! An image whose bytes do not fit its size is refused.
NOLINT_TEST(PngEncoder, RefusesAnImageOfTheWrongSize)
{
  const auto empty = EncodePng(RgbaImage {});
  const auto short_image = EncodePng(RgbaImage {
    .bytes = std::vector<std::byte>(4U),
    .width = 2U,
    .height = 1U,
  });

  EXPECT_FALSE(empty.has_value());
  EXPECT_FALSE(short_image.has_value());
}

} // namespace
