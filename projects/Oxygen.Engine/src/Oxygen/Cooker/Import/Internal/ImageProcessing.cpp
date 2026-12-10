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
#include <cstring>
#include <limits>
#include <numbers>
#include <numeric>
#include <span>
#include <type_traits>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Cooker/Import/Internal/ImageProcessing.h>
#include <Oxygen/Cooker/Import/ScratchImage.h>
#include <Oxygen/Cooker/Import/TextureImportTypes.h>
#include <Oxygen/Core/Detail/FormatUtils.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>

namespace oxygen::content::import {

//===----------------------------------------------------------------------===//
// Texels - RGBA8, RGBA16UNorm and RGBA32Float texel access
//===----------------------------------------------------------------------===//

namespace {

  //! One texel's four channels in its format's own range: 0..255 for RGBA8,
  //! 0..65535 for RGBA16UNorm, the stored value for RGBA32Float.
  using Texel = std::array<float, 4>;

  //! Whether `format` stores float channels.
  [[nodiscard]] auto IsFloat(const Format format) noexcept -> bool
  {
    return format == Format::kRGBA32Float;
  }

  //! The largest channel value of `format`: an opaque alpha.
  [[nodiscard]] auto ChannelMax(const Format format) noexcept -> float
  {
    if (IsFloat(format)) {
      return 1.0F;
    }
    return format == Format::kRGBA16UNorm
      ? static_cast<float>(std::numeric_limits<uint16_t>::max())
      : static_cast<float>(std::numeric_limits<uint8_t>::max());
  }

  //! The byte offset of texel (`x`, `y`) of a subresource whose rows lie
  //! `row_pitch` bytes apart.
  [[nodiscard]] auto TexelOffset(const Format format, const uint64_t row_pitch,
    const uint32_t x, const uint32_t y) -> std::size_t
  {
    return static_cast<std::size_t>(
      (uint64_t { y } * row_pitch) + graphics::detail::RowBytes(format, x));
  }

  //! The four `Channel` values at `offset`, as floats.
  template <typename Channel>
  [[nodiscard]] auto ReadChannels(
    const std::span<const std::byte> bytes, const std::size_t offset) -> Texel
  {
    auto raw = std::array<Channel, 4> {};
    std::memcpy(
      raw.data(), bytes.subspan(offset, sizeof(raw)).data(), sizeof(raw));
    auto texel = Texel {};
    std::ranges::transform(raw, texel.begin(),
      [](const Channel value) -> float { return static_cast<float>(value); });
    return texel;
  }

  [[nodiscard]] auto ReadTexel(const std::span<const std::byte> bytes,
    const Format format, const std::size_t offset) -> Texel
  {
    if (IsFloat(format)) {
      return ReadChannels<float>(bytes, offset);
    }
    if (format == Format::kRGBA16UNorm) {
      return ReadChannels<uint16_t>(bytes, offset);
    }
    return ReadChannels<uint8_t>(bytes, offset);
  }

  //! Writes `texel` as four `Channel` values at `offset`; an integer channel
  //! is rounded to the nearest value it can hold.
  template <typename Channel>
  auto WriteChannels(const std::span<std::byte> bytes, const std::size_t offset,
    const Texel& texel) -> void
  {
    auto raw = std::array<Channel, 4> {};
    if constexpr (std::is_same_v<Channel, float>) {
      raw = texel;
    } else {
      constexpr auto kMax
        = static_cast<float>(std::numeric_limits<Channel>::max());
      std::ranges::transform(
        texel, raw.begin(), [kMax](const float value) -> Channel {
          return static_cast<Channel>(
            std::lround(std::clamp(value, 0.0F, kMax)));
        });
    }
    std::memcpy(
      bytes.subspan(offset, sizeof(raw)).data(), raw.data(), sizeof(raw));
  }

  auto WriteTexel(const std::span<std::byte> bytes, const Format format,
    const std::size_t offset, const Texel& texel) -> void
  {
    if (IsFloat(format)) {
      WriteChannels<float>(bytes, offset, texel);
    } else if (format == Format::kRGBA16UNorm) {
      WriteChannels<uint16_t>(bytes, offset, texel);
    } else {
      WriteChannels<uint8_t>(bytes, offset, texel);
    }
  }

  //! Applies `visit(at)` to every depth slice `at` of every subresource of
  //! `image`, from mip `first_mip` on.
  template <typename Visit>
  auto ForEachSlice(const ScratchImage& image, const uint16_t first_mip,
    const Visit& visit) -> void
  {
    const auto& meta = image.Meta();
    for (uint16_t layer = 0; layer < meta.array_layers; ++layer) {
      for (uint16_t mip = first_mip; mip < meta.mip_levels; ++mip) {
        for (uint32_t slice = 0; slice < image.SliceCount(mip); ++slice) {
          visit(SliceIndex {
            .array_layer = layer,
            .mip_level = mip,
            .slice = slice,
          });
        }
      }
    }
  }

  //! Applies `edit` to every texel of every depth slice of every layer of
  //! `image`, a working-format image, from mip `first_mip` on.
  template <typename Edit>
  auto ForEachTexel(
    ScratchImage& image, const uint16_t first_mip, const Edit& edit) -> void
  {
    const auto format = image.Meta().format;
    DCHECK_F(image::format::IsWorkingFormat(format));
    ForEachSlice(image, first_mip, [&](const SliceIndex& at) -> void {
      const auto view = image.GetSlice(at);
      const auto pixels = image.GetMutableSlice(at);
      for (uint32_t y = 0; y < view.height; ++y) {
        for (uint32_t x = 0; x < view.width; ++x) {
          const auto offset = TexelOffset(format, view.row_pitch_bytes, x, y);
          auto texel = ReadTexel(pixels, format, offset);
          edit(texel);
          WriteTexel(pixels, format, offset, texel);
        }
      }
    });
  }

  //! An image of `source`'s type and extent, every subresource of it, in
  //! `format`.
  [[nodiscard]] auto CreateLike(const ScratchImage& source, const Format format)
    -> ScratchImage
  {
    auto meta = source.Meta();
    meta.format = format;
    return ScratchImage::Create(meta);
  }

  //! An image of `source`'s type and extent in `format`, each texel of it
  //! made by `convert` from the source's bytes at its offset.
  template <typename Convert>
  [[nodiscard]] auto ConvertTexels(const ScratchImage& source,
    const Format format, const Convert& convert) -> ScratchImage
  {
    auto result = CreateLike(source, format);
    if (!result.IsValid()) {
      return {};
    }
    const auto source_format = source.Meta().format;
    ForEachSlice(source, 0U, [&](const SliceIndex& at) -> void {
      const auto from = source.GetSlice(at);
      const auto to_view = result.GetSlice(at);
      const auto to = result.GetMutableSlice(at);
      for (uint32_t y = 0; y < from.height; ++y) {
        for (uint32_t x = 0; x < from.width; ++x) {
          convert(from.pixels.subspan(
                    TexelOffset(source_format, from.row_pitch_bytes, x, y)),
            to.subspan(TexelOffset(format, to_view.row_pitch_bytes, x, y)));
        }
      }
    });
    return result;
  }

} // namespace

//===----------------------------------------------------------------------===//
// image::format - Working and Storage Format Conversion Implementation
//===----------------------------------------------------------------------===//

namespace image::format {

  auto IsWorkingFormat(const Format format) noexcept -> bool
  {
    return format == Format::kRGBA8UNorm || format == Format::kRGBA32Float;
  }

  auto IsUNorm16(const Format format) noexcept -> bool
  {
    return format == Format::kR16UNorm || format == Format::kRG16UNorm
      || format == Format::kRGBA16UNorm;
  }

} // namespace image::format

namespace {

  //! `image`, a grey image of `Channel` values with an alpha channel when
  //! `has_alpha`, as `rgba`: the grey fills red, green and blue, and alpha is
  //! the image's own or opaque.
  template <typename Channel>
  [[nodiscard]] auto ExpandGrey(const ScratchImage& image, const Format rgba,
    const bool has_alpha) -> ScratchImage
  {
    return ConvertTexels(image, rgba,
      [has_alpha](const std::span<const std::byte> from,
        const std::span<std::byte> to) -> void {
        auto grey = Channel {};
        std::memcpy(&grey, from.data(), sizeof(grey));
        auto alpha = std::numeric_limits<Channel>::max();
        if (has_alpha) {
          std::memcpy(&alpha, from.subspan(sizeof(grey)).data(), sizeof(alpha));
        }
        const auto texel = std::array { grey, grey, grey, alpha };
        std::memcpy(to.data(), texel.data(), sizeof(texel));
      });
  }

  //! Stores `units`, each in [0, 1], as the first UNorm `Channel` values of
  //! the texel at `to`, in order.
  template <typename Channel>
  auto StoreUNorm(
    const std::span<std::byte> to, const std::span<const float> units) -> void
  {
    constexpr auto kMax
      = static_cast<float>(std::numeric_limits<Channel>::max());
    auto at = to;
    for (const auto unit : units) {
      const auto value = static_cast<Channel>(std::lround(unit * kMax));
      std::memcpy(at.data(), &value, sizeof(value));
      at = at.subspan(sizeof(value));
    }
  }

} // namespace

namespace image::format {

  auto ToRgba(ScratchImage&& image) -> ScratchImage
  {
    if (!image.IsValid()) {
      return {};
    }
    switch (image.Meta().format) {
    case Format::kRGBA8UNorm:
    case Format::kRGBA16UNorm:
    case Format::kRGBA32Float:
      return std::move(image);
    case Format::kR8UNorm:
      return ExpandGrey<uint8_t>(image, Format::kRGBA8UNorm, false);
    case Format::kRG8UNorm:
      return ExpandGrey<uint8_t>(image, Format::kRGBA8UNorm, true);
    case Format::kR16UNorm:
      return ExpandGrey<uint16_t>(image, Format::kRGBA16UNorm, false);
    case Format::kRG16UNorm:
      return ExpandGrey<uint16_t>(image, Format::kRGBA16UNorm, true);
    default:
      return {};
    }
  }

  auto ToWorkingFormat(ScratchImage&& image) -> ScratchImage
  {
    auto rgba = ToRgba(std::move(image));
    if (rgba.IsValid() && rgba.Meta().format == Format::kRGBA16UNorm) {
      return ToFloat32(rgba);
    }
    return rgba;
  }

  auto ToRgba8(const ScratchImage& image) -> ScratchImage
  {
    if (!image.IsValid() || image.Meta().format != Format::kRGBA32Float) {
      return {};
    }
    constexpr auto kMax = 255.0F;
    return ConvertTexels(image, Format::kRGBA8UNorm,
      [](const std::span<const std::byte> from,
        const std::span<std::byte> to) -> void {
        auto texel = ReadTexel(from, Format::kRGBA32Float, 0U);
        std::ranges::transform(
          texel, texel.begin(), [](const float value) -> float {
            return std::clamp(value, 0.0F, 1.0F) * kMax;
          });
        WriteTexel(to, Format::kRGBA8UNorm, 0U, texel);
      });
  }

  auto ToFloat32(const ScratchImage& image) -> ScratchImage
  {
    const auto format = image.Meta().format;
    if (!image.IsValid()
      || (format != Format::kRGBA8UNorm && format != Format::kRGBA8UNormSRGB
        && format != Format::kRGBA16UNorm)) {
      return {};
    }
    // RGBA8UNormSRGB holds the same bytes as RGBA8UNorm.
    const auto read_format = format == Format::kRGBA16UNorm
      ? Format::kRGBA16UNorm
      : Format::kRGBA8UNorm;
    const auto max = ChannelMax(read_format);
    return ConvertTexels(image, Format::kRGBA32Float,
      [read_format, max](const std::span<const std::byte> from,
        const std::span<std::byte> to) -> void {
        auto texel = ReadTexel(from, read_format, 0U);
        std::ranges::transform(texel, texel.begin(),
          [max](const float value) -> float { return value / max; });
        WriteTexel(to, Format::kRGBA32Float, 0U, texel);
      });
  }

  auto ToUNormChannels(const ScratchImage& image, const Format format)
    -> ScratchImage
  {
    const auto source_format = image.Meta().format;
    if (!image.IsValid() || !IsWorkingFormat(source_format)) {
      return {};
    }
    const auto channels = [format] -> std::size_t {
      switch (format) {
      case Format::kR8UNorm:
      case Format::kR16UNorm:
        return 1U;
      case Format::kRG8UNorm:
      case Format::kRG16UNorm:
        return 2U;
      case Format::kRGBA16UNorm:
        return 4U;
      default:
        return 0U;
      }
    }();
    if (channels == 0U) {
      return {};
    }
    const auto wide = IsUNorm16(format);
    const auto max = ChannelMax(source_format);
    return ConvertTexels(image, format,
      [&](const std::span<const std::byte> from,
        const std::span<std::byte> to) -> void {
        const auto texel = ReadTexel(from, source_format, 0U);
        auto units = std::array<float, 4> {};
        std::ranges::transform(
          texel, units.begin(), [max](const float value) -> float {
            return std::clamp(value / max, 0.0F, 1.0F);
          });
        const auto stored = std::span<const float>(units).first(channels);
        if (wide) {
          StoreUNorm<uint16_t>(to, stored);
        } else {
          StoreUNorm<uint8_t>(to, stored);
        }
      });
  }

} // namespace image::format

//===----------------------------------------------------------------------===//
// image::color - Color Space Conversion Implementation
//===----------------------------------------------------------------------===//

namespace image::color {

  auto SrgbToLinear(const float srgb) noexcept -> float
  {
    if (srgb <= 0.04045F) {
      return srgb / 12.92F;
    }
    return std::pow((srgb + 0.055F) / 1.055F, 2.4F);
  }

  auto LinearToSrgb(const float linear) noexcept -> float
  {
    if (linear <= 0.0031308F) {
      return linear * 12.92F;
    }
    return (1.055F * std::pow(linear, 1.0F / 2.4F)) - 0.055F;
  }

  auto SrgbToLinear(const std::array<float, 4> rgba) noexcept
    -> std::array<float, 4>
  {
    return {
      SrgbToLinear(rgba[0]),
      SrgbToLinear(rgba[1]),
      SrgbToLinear(rgba[2]),
      rgba[3], // Alpha unchanged
    };
  }

  auto LinearToSrgb(const std::array<float, 4> rgba) noexcept
    -> std::array<float, 4>
  {
    return {
      LinearToSrgb(rgba[0]),
      LinearToSrgb(rgba[1]),
      LinearToSrgb(rgba[2]),
      rgba[3], // Alpha unchanged
    };
  }

  namespace {

    void ConvertImageColorSpace(
      ScratchImage& image, float (*convert_fn)(float) noexcept)
    {
      const auto format = image.Meta().format;

      // An RGBA8 channel converts normalized and stays in range.
      const auto max = ChannelMax(format);
      const auto convert = [&](float& channel) -> void {
        channel = IsFloat(format)
          ? convert_fn(channel)
          : std::clamp(convert_fn(channel / max), 0.0F, 1.0F) * max;
      };
      ForEachTexel(image, 0U, [&](Texel& texel) -> void {
        std::ranges::for_each(std::span(texel).first<3>(), convert);
        // Alpha unchanged
      });
    }

  } // namespace

  void ConvertSrgbToLinear(ScratchImage& image)
  {
    ConvertImageColorSpace(image, SrgbToLinear);
  }

  void ConvertLinearToSrgb(ScratchImage& image)
  {
    ConvertImageColorSpace(image, LinearToSrgb);
  }

} // namespace image::color

//===----------------------------------------------------------------------===//
// image::hdr - HDR Processing Implementation
//===----------------------------------------------------------------------===//

namespace image::hdr {

  auto ApplyExposure(const std::array<float, 4> rgba,
    const float exposure) noexcept -> std::array<float, 4>
  {
    const float multiplier = std::exp2(exposure);
    return {
      rgba[0] * multiplier,
      rgba[1] * multiplier,
      rgba[2] * multiplier,
      rgba[3], // Alpha unchanged
    };
  }

  auto AcesTonemap(const std::array<float, 4> rgba) noexcept
    -> std::array<float, 4>
  {
    // ACES fitted curve from Krzysztof Narkowicz
    // https://knarkowicz.wordpress.com/2016/01/06/aces-filmic-tone-mapping-curve/
    constexpr float kA = 2.51F;
    constexpr float kB = 0.03F;
    constexpr float kC = 2.43F;
    constexpr float kD = 0.59F;
    constexpr float kE = 0.14F;

    const auto tonemap = [](float x) noexcept -> float {
      // Clamp negative values
      x = (std::max)(x, 0.0F);
      const float numerator = x * ((kA * x) + kB);
      const float denominator = (x * ((kC * x) + kD)) + kE;
      return std::clamp(numerator / denominator, 0.0F, 1.0F);
    };

    return {
      tonemap(rgba[0]),
      tonemap(rgba[1]),
      tonemap(rgba[2]),
      rgba[3], // Alpha unchanged
    };
  }

  auto BakeToLdr(const ScratchImage& hdr_image, const float exposure)
    -> ScratchImage
  {
    if (!hdr_image.IsValid()
      || hdr_image.Meta().format != Format::kRGBA32Float) {
      return {};
    }

    const auto ldr_max = ChannelMax(Format::kRGBA8UNorm);
    return ConvertTexels(hdr_image, Format::kRGBA8UNorm,
      [&](const std::span<const std::byte> from,
        const std::span<std::byte> to) -> void {
        auto ldr_pixel = AcesTonemap(
          ApplyExposure(ReadTexel(from, Format::kRGBA32Float, 0U), exposure));
        // Quantize to 8-bit
        std::ranges::transform(ldr_pixel, ldr_pixel.begin(),
          [ldr_max](const float value) -> float { return value * ldr_max; });
        WriteTexel(to, Format::kRGBA8UNorm, 0U, ldr_pixel);
      });
  }

} // namespace image::hdr

//===----------------------------------------------------------------------===//
// image::mip - Mip Filter Kernels Implementation
//===----------------------------------------------------------------------===//

namespace image::mip {

  // clang-format off
  auto BesselI0(const float x) noexcept -> float
  {
    // Modified Bessel function I0, by the polynomial approximations of
    // Abramowitz & Stegun 9.8.1 (|x| < 3.75) and 9.8.2 (|x| >= 3.75).
    // Coefficients run from the constant term up.
    constexpr auto kBelow = std::array {
      1.0F, 3.5156229F, 3.0899424F, 1.2067492F, 0.2659732F, 0.0360768F,
      0.0045813F,
    };
    constexpr auto kAbove = std::array {
      0.39894228F,  0.01328592F, 0.00225319F, -0.00157565F, 0.00916281F,
      -0.02057706F, 0.02635537F, -0.01647633F, 0.00392377F,
    };
    constexpr auto kSplit = 3.75F;

    // c0 + t * (c1 + t * (c2 + ...)), innermost term first.
    const auto polynomial
      = [](const auto& coefficients, const float t) -> float {
          return std::accumulate(coefficients.rbegin(), coefficients.rend(),
            0.0F, [t](const float sum, const float c) -> float {
              return (sum * t) + c;
            });
        };

    const float ax = std::abs(x);
    if (ax < kSplit) {
      const float t = x / kSplit;
      return polynomial(kBelow, t * t);
    }
    return (std::exp(ax) / std::sqrt(ax)) * polynomial(kAbove, kSplit / ax);
  }
  // clang-format on

  auto KaiserWindow(const float x, const float alpha) noexcept -> float
  {
    if (std::abs(x) > 1.0F) {
      return 0.0F;
    }

    const float arg = alpha * std::sqrt(1.0F - (x * x));
    return BesselI0(arg) / BesselI0(alpha);
  }

  auto LanczosKernel(const float x) noexcept -> float
  {
    constexpr auto kLobes = 3.0F;
    if (std::abs(x) < 1e-6F) {
      return 1.0F;
    }

    if (std::abs(x) >= kLobes) {
      return 0.0F;
    }

    const float pi_x = std::numbers::pi_v<float> * x;
    const float sinc = std::sin(pi_x) / pi_x;
    const float lanczos_window = std::sin(pi_x / kLobes) / (pi_x / kLobes);
    return sinc * lanczos_window;
  }

  namespace {

    using KernelFunc = float (*)(float);

    [[nodiscard]] auto KaiserKernel(const float x) noexcept -> float
    {
      // Kaiser window with alpha=4.0, width=3 (radius)
      constexpr float kAlpha = 4.0F;
      constexpr float kWidth = 3.0F;
      if (std::abs(x) >= kWidth) {
        return 0.0F;
      }
      return KaiserWindow(x / kWidth, kAlpha);
    }

    //! The kernel `filter` weighs its samples with; none for the box, which
    //! averages each pair.
    [[nodiscard]] auto KernelOf(const MipFilter filter) noexcept -> KernelFunc
    {
      switch (filter) {
      case MipFilter::kKaiser:
        return KaiserKernel;
      case MipFilter::kLanczos:
        return LanczosKernel;
      case MipFilter::kBox:
        break;
      }
      return nullptr;
    }

    //! Resamples one line of `size` texels to `count`: `sample(i)` reads
    //! input texel i, `write(i, texel)` stores output texel i.
    /*!
     A line that keeps its length is copied. Otherwise the box averages each
     pair of texels, the last repeated when the line is odd; a kernel weighs
     the texels within its three-texel radius, scaled to the reduction.
    */
    template <typename Sample, typename Write>
    void ResampleLine(const KernelFunc kernel, const uint32_t size,
      const uint32_t count, const Sample& sample, const Write& write)
    {
      if (size == count) {
        for (uint32_t i = 0; i < count; ++i) {
          write(i, sample(i));
        }
        return;
      }

      if (kernel == nullptr) {
        for (uint32_t i = 0; i < count; ++i) {
          const auto first = sample(i * 2U);
          const auto second = sample((std::min)((i * 2U) + 1U, size - 1U));
          auto average = Texel {};
          std::ranges::transform(first, second, average.begin(),
            [](const float a, const float b) -> float {
              return (a + b) * 0.5F;
            });
          write(i, average);
        }
        return;
      }

      // Kaiser and Lanczos-3 both reach 3 texels.
      constexpr float kKernelWidth = 3.0F;
      const float scale = static_cast<float>(count) / static_cast<float>(size);
      const float support_scale = 1.0F / scale;
      const float radius = kKernelWidth * support_scale;

      for (uint32_t i = 0; i < count; ++i) {
        const float center = (static_cast<float>(i) + 0.5F) / scale;
        const int start = static_cast<int>(std::floor(center - radius));
        const int end = static_cast<int>(std::ceil(center + radius));

        auto value = Texel {};
        float weight_sum = 0.0F;
        for (int j = start; j < end; ++j) {
          const float dist = (static_cast<float>(j) + 0.5F - center);
          const float weight = kernel(dist / support_scale);
          const auto index = static_cast<uint32_t>(
            std::clamp(j, 0, static_cast<int>(size) - 1));
          const Texel texel = sample(index);
          std::ranges::transform(texel, value, value.begin(),
            [weight](const float s, const float accumulated) -> float {
              return accumulated + (s * weight);
            });
          weight_sum += weight;
        }

        if (std::abs(weight_sum) > 1e-6F) {
          const float inverse = 1.0F / weight_sum;
          std::ranges::transform(value, value.begin(),
            [inverse](const float v) -> float { return v * inverse; });
        }
        write(i, value);
      }
    }

    //! A texel grid of `width` x `height` x `depth`, in float precision.
    class TexelGrid final {
    public:
      TexelGrid(
        const uint32_t width, const uint32_t height, const uint32_t depth)
        : width_(width)
        , height_(height)
        , texels_(static_cast<size_t>(width) * height * depth)
      {
      }

      [[nodiscard]] auto At(
        const uint32_t x, const uint32_t y, const uint32_t z) -> Texel&
      {
        return texels_.at(
          (((static_cast<size_t>(z) * height_) + y) * width_) + x);
      }

    private:
      uint32_t width_ = 0;
      uint32_t height_ = 0;
      std::vector<Texel> texels_;
    };

    //! Makes mip `mip` of layer `layer` of `image` from mip `mip - 1`:
    //! separably, across its width, then its height, then its depth.
    void Downsample(ScratchImage& image, const uint16_t layer,
      const uint16_t mip, const KernelFunc kernel)
    {
      const auto format = image.Meta().format;
      const auto from_mip = static_cast<uint16_t>(mip - 1U);
      const auto from = image.GetImage(layer, from_mip);
      const auto from_depth = image.SliceCount(from_mip);
      const auto to = image.GetImage(layer, mip);
      const auto to_depth = image.SliceCount(mip);

      // Across the width: from the source into `rows`.
      auto rows = TexelGrid(to.width, from.height, from_depth);
      for (uint32_t z = 0; z < from_depth; ++z) {
        const auto slice = image.GetSlice(
          { .array_layer = layer, .mip_level = from_mip, .slice = z });
        for (uint32_t y = 0; y < from.height; ++y) {
          ResampleLine(
            kernel, from.width, to.width,
            [&](const uint32_t x) -> Texel {
              return ReadTexel(slice.pixels, format,
                TexelOffset(format, slice.row_pitch_bytes, x, y));
            },
            [&](const uint32_t x, const Texel& texel) -> void {
              rows.At(x, y, z) = texel;
            });
        }
      }

      const auto store = [&](const uint32_t x, const uint32_t y,
                           const uint32_t z, const Texel& texel) -> void {
        WriteTexel(image.GetMutableSlice(
                     { .array_layer = layer, .mip_level = mip, .slice = z }),
          format, TexelOffset(format, to.row_pitch_bytes, x, y), texel);
      };

      // Across the height: into the target, or into `columns` when the depth
      // is resampled next.
      const bool depth_reduces = to_depth != from_depth;
      auto columns = depth_reduces ? TexelGrid(to.width, to.height, from_depth)
                                   : TexelGrid(0U, 0U, 0U);
      for (uint32_t z = 0; z < from_depth; ++z) {
        for (uint32_t x = 0; x < to.width; ++x) {
          ResampleLine(
            kernel, from.height, to.height,
            [&](const uint32_t y) -> Texel { return rows.At(x, y, z); },
            [&](const uint32_t y, const Texel& texel) -> void {
              if (depth_reduces) {
                columns.At(x, y, z) = texel;
              } else {
                store(x, y, z, texel);
              }
            });
        }
      }
      if (!depth_reduces) {
        return;
      }

      // Across the depth: into the target.
      for (uint32_t y = 0; y < to.height; ++y) {
        for (uint32_t x = 0; x < to.width; ++x) {
          ResampleLine(
            kernel, from_depth, to_depth,
            [&](const uint32_t z) -> Texel { return columns.At(x, y, z); },
            [&](const uint32_t z, const Texel& texel) -> void {
              store(x, y, z, texel);
            });
        }
      }
    }

  } // namespace

  auto GenerateChain(const ScratchImage& source, const MipFilter filter,
    const uint32_t target_mip_levels) -> ScratchImage
  {
    const auto& src_meta = source.Meta();
    if (!source.IsValid() || src_meta.mip_levels != 1
      || !format::IsWorkingFormat(src_meta.format)) {
      return {};
    }

    const uint32_t full_mip_count
      = MipChainLength(src_meta.width, src_meta.height, src_meta.depth);
    const uint32_t mip_count = (target_mip_levels == 0)
      ? full_mip_count
      : (std::min)(target_mip_levels, full_mip_count);

    ScratchImageMeta dst_meta = src_meta;
    dst_meta.mip_levels = static_cast<uint16_t>(mip_count);
    ScratchImage result = ScratchImage::Create(dst_meta);
    if (!result.IsValid()) {
      return {};
    }

    const auto kernel = KernelOf(filter);
    for (uint16_t layer = 0; layer < dst_meta.array_layers; ++layer) {
      std::ranges::copy(source.GetImage(layer, 0).pixels,
        result.GetMutablePixels(layer, 0).begin());
      for (uint16_t mip = 1; mip < dst_meta.mip_levels; ++mip) {
        Downsample(result, layer, mip, kernel);
      }
    }
    return result;
  }

} // namespace image::mip

//===----------------------------------------------------------------------===//
// image::content - Content-Specific Processing Implementation
//===----------------------------------------------------------------------===//

namespace image::content {

  auto RenormalizeNormal(const std::array<float, 4> rgba) noexcept
    -> std::array<float, 4>
  {
    // Unpack from [0,1] to [-1,1]
    const float nx = (rgba[0] * 2.0F) - 1.0F;
    const float ny = (rgba[1] * 2.0F) - 1.0F;
    const float nz = (rgba[2] * 2.0F) - 1.0F;

    // Normalize
    const float len = std::sqrt((nx * nx) + (ny * ny) + (nz * nz));
    if (len < 1e-6F) {
      return { 0.5F, 0.5F, 1.0F, rgba[3] }; // Default up normal
    }

    const float inv_len = 1.0F / len;

    // Pack back to [0,1]
    return {
      ((nx * inv_len) + 1.0F) * 0.5F,
      ((ny * inv_len) + 1.0F) * 0.5F,
      ((nz * inv_len) + 1.0F) * 0.5F,
      rgba[3],
    };
  }

  auto GenerateNormalMapMips(const ScratchImage& source, const bool renormalize,
    const uint32_t target_mip_levels) -> ScratchImage
  {
    // Generate mips using box filter (averaging normals)
    auto result
      = mip::GenerateChain(source, MipFilter::kBox, target_mip_levels);

    if (!result.IsValid()) {
      return result;
    }

    if (!renormalize) {
      return result;
    }

    // Renormalize each pixel in each mip (skip mip 0 as it's copied), in
    // [0,1]
    const auto max = ChannelMax(result.Meta().format);
    ForEachTexel(result, 1U, [max](Texel& texel) -> void {
      std::ranges::transform(texel, texel.begin(),
        [max](const float value) -> float { return value / max; });
      texel = RenormalizeNormal(texel);
      std::ranges::transform(texel, texel.begin(),
        [max](const float value) -> float { return value * max; });
    });

    return result;
  }

  void FlipNormalGreen(ScratchImage& image)
  {
    // Flip: [0,1] -> [1,0]
    const auto max = ChannelMax(image.Meta().format);
    ForEachTexel(image, 0U, [max](Texel& texel) -> void {
      auto& green = std::get<1>(texel);
      green = max - green;
    });
  }

  void MoveValueToRed(ScratchImage& image, const TextureChannel channel)
  {
    const auto max = ChannelMax(image.Meta().format);
    const auto source = static_cast<size_t>(channel);
    ForEachTexel(image, 0U, [max, source](Texel& texel) -> void {
      const auto value = texel.at(source);
      texel = { value, value, value, max };
    });
  }

  // A model never says which channel of its opacity map holds the value, so
  // the image decides: any alpha below opaque means the alpha holds it (a
  // cut-out PNG, or a base colour map that is also its own opacity map),
  // else the red holds a grey mask. A mask whose alpha holds something else,
  // even one stray translucent texel, is read from that alpha instead. The
  // check scans the whole map once per cook, stopping at the first
  // translucent texel.
  auto CoverageChannel(const ScratchImage& coverage) -> TextureChannel
  {
    const auto& meta = coverage.Meta();
    const auto opaque = ChannelMax(meta.format);
    const auto view = coverage.GetImage(0, 0);
    for (uint32_t y = 0; y < view.height; ++y) {
      for (uint32_t x = 0; x < view.width; ++x) {
        const auto texel = ReadTexel(view.pixels, meta.format,
          TexelOffset(meta.format, view.row_pitch_bytes, x, y));
        if (texel.at(3) < opaque) {
          return TextureChannel::kAlpha;
        }
      }
    }
    return TextureChannel::kRed;
  }

  auto ReplaceAlpha(ScratchImage& image, const ScratchImage& coverage,
    const CoverageMapping& mapping) -> bool
  {
    const auto& meta = image.Meta();
    const auto& coverage_meta = coverage.Meta();
    const auto supported = [](const Format format) -> bool {
      return format == Format::kRGBA8UNorm || format == Format::kRGBA16UNorm
        || format == Format::kRGBA32Float;
    };
    const auto same_extent = meta.width == coverage_meta.width
      && meta.height == coverage_meta.height;
    const auto single_image = meta.depth == 1U && meta.array_layers == 1U
      && meta.mip_levels == 1U && coverage_meta.depth == 1U
      && coverage_meta.array_layers == 1U && coverage_meta.mip_levels == 1U;
    if (!image.IsValid() || !coverage.IsValid() || !supported(meta.format)
      || !supported(coverage_meta.format) || !same_extent || !single_image) {
      return false;
    }

    const auto image_max = ChannelMax(meta.format);
    const auto coverage_max = ChannelMax(coverage_meta.format);
    const auto source = static_cast<size_t>(CoverageChannel(coverage));
    const auto view = image.GetImage(0, 0);
    const auto pixels = image.GetMutablePixels(0, 0);
    const auto coverage_view = coverage.GetImage(0, 0);
    for (uint32_t y = 0; y < view.height; ++y) {
      for (uint32_t x = 0; x < view.width; ++x) {
        const auto offset
          = TexelOffset(meta.format, view.row_pitch_bytes, x, y);
        auto texel = ReadTexel(pixels, meta.format, offset);
        const auto covered
          = ReadTexel(coverage_view.pixels, coverage_meta.format,
            TexelOffset(
              coverage_meta.format, coverage_view.row_pitch_bytes, x, y));
        texel.at(3)
          = mapping.Alpha(covered.at(source) / coverage_max) * image_max;
        WriteTexel(pixels, meta.format, offset, texel);
      }
    }
    return true;
  }

} // namespace image::content

} // namespace oxygen::content::import
