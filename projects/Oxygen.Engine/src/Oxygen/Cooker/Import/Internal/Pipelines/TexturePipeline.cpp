//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Cooker/Import/IAsyncFileReader.h>
#include <Oxygen/Cooker/Import/ImportCodes.h>
#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/Import/Internal/ImageProcessing.h>
#include <Oxygen/Cooker/Import/Internal/ImportPipeline.h>
#include <Oxygen/Cooker/Import/Internal/Pipelines/TexturePipeline.h>
#include <Oxygen/Cooker/Import/Internal/TextureCooker.h>
#include <Oxygen/Cooker/Import/Internal/Utils/SourceReadDiagnostics.h>
#include <Oxygen/Cooker/Import/ScratchImage.h>
#include <Oxygen/Cooker/Import/TextureImportDesc.h>
#include <Oxygen/Cooker/Import/TextureImportError.h>
#include <Oxygen/Cooker/Import/TextureImportTypes.h>
#include <Oxygen/Cooker/Import/TexturePackingPolicy.h>
#include <Oxygen/Cooker/Import/TextureSourceAssembly.h>
#include <Oxygen/Core/Detail/FormatUtils.h>
#include <Oxygen/Core/Types/ColorSpace.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/ThreadPool.h>
#include <Oxygen/Serio/ByteBuffer.h>

namespace oxygen::content::import {

namespace {

  //! Reports that the cook of `source_id` failed with `error`: a warning when
  //! a placeholder replaces the texture, an error otherwise.
  [[nodiscard]] auto MakeCookFailedDiagnostic(TextureImportError error,
    std::string_view source_id, const bool placeholder_used) -> ImportDiagnostic
  {
    ImportDiagnostic diag {
      .severity
      = placeholder_used ? ImportSeverity::kWarning : ImportSeverity::kError,
      .code = std::string(import_codes::kTextureCookFailed),
      .message = std::string("Texture cook failed: ") + to_string(error) + " ("
        + std::string(source_id) + ")",
      .source_path = std::string(source_id),
      .object_path = {},
    };
    return diag;
  }

  //! Reports that `policy_id` names no packing policy, so `source_id` is not
  //! cooked.
  [[nodiscard]] auto MakePackingPolicyDiagnostic(
    std::string_view policy_id, std::string_view source_id) -> ImportDiagnostic
  {
    ImportDiagnostic diag {
      .severity = ImportSeverity::kError,
      .code = std::string(import_codes::kTexturePackingPolicyUnknown),
      .message = std::string("Unknown packing policy '")
        + std::string(policy_id) + "'; the texture is not cooked.",
      .source_path = std::string(source_id),
      .object_path = {},
    };
    return diag;
  }

  //! Describe the values half-float narrowing changed, for the import report.
  [[nodiscard]] auto MakeHalfNarrowingDiagnostic(
    const HalfNarrowingStats& stats, std::string_view source_id)
    -> ImportDiagnostic
  {
    auto message = std::string("Half-float storage changed ");
    auto parts = std::vector<std::string> {};
    if (stats.overflowed != 0) {
      parts.push_back(std::to_string(stats.overflowed)
        + " component(s) above 65504, clamped (source peak "
        + std::to_string(stats.peak) + "; use rgba32f to keep the range)");
    }
    if (stats.non_finite != 0) {
      parts.push_back(
        std::to_string(stats.non_finite) + " NaN/infinite component(s) to 0");
    }
    if (stats.negative != 0) {
      parts.push_back(std::to_string(stats.negative)
        + " negative radiance component(s) to 0");
    }
    for (std::size_t i = 0; i < parts.size(); ++i) {
      message += (i == 0 ? "" : "; ") + parts[i];
    }
    return ImportDiagnostic {
      .severity = ImportSeverity::kWarning,
      .code = std::string(import_codes::kTextureHalfNarrowing),
      .message = std::move(message) + ".",
      .source_path = std::string(source_id),
      .object_path = {},
    };
  }

  [[nodiscard]] auto MakeWarningDiagnostic(std::string code,
    std::string message, std::string_view source_id,
    std::string_view object_path) -> ImportDiagnostic
  {
    return ImportDiagnostic {
      .severity = ImportSeverity::kWarning,
      .code = std::move(code),
      .message = std::move(message),
      .source_path = std::string(source_id),
      .object_path = std::string(object_path),
    };
  }

  [[nodiscard]] auto MakeErrorDiagnosticMessage(std::string code,
    std::string message, std::string_view source_id,
    std::string_view object_path) -> ImportDiagnostic
  {
    return ImportDiagnostic {
      .severity = ImportSeverity::kError,
      .code = std::move(code),
      .message = std::move(message),
      .source_path = std::string(source_id),
      .object_path = std::string(object_path),
    };
  }

  struct CookOutcome {
    Result<CookedTexturePayload, TextureImportError> cooked;
    std::optional<std::chrono::microseconds> decode_duration;
    //! What the cook reports besides its result, such as a coverage image it
    //! could not use.
    std::vector<ImportDiagnostic> diagnostics;
  };

  //! Reports that the coverage image of the texture `source_id` is not used,
  //! and why.
  auto CoverageUnused(const TexturePipeline::CoverageSource& coverage,
    const std::string_view source_id, const std::string_view why)
    -> ImportDiagnostic
  {
    return MakeWarningDiagnostic(
      std::string(import_codes::kTextureCoverageUnused),
      "The coverage image '" + coverage.source_id + "' " + std::string(why)
        + "; the texture keeps its own alpha",
      source_id, coverage.source_path.string());
  }

  //! Replaces the alpha of the decoded `image` with the coverage `coverage`
  //! holds.
  /*!
   The coverage decodes as linear data, whatever the image's colour space.
   A coverage image that is missing, does not decode or differs in size
   leaves the image as it is, with a warning in `diagnostics`.

   The image keeps its precision (`image::format::ToRgba`), so a 16-bit
   image is not taken for HDR by the cook.

   @return The image as RGBA, or kUnsupportedFormat for a format it cannot
     be expanded from.
  */
  auto ApplyCoverage(ScratchImage&& image,
    const TexturePipeline::CoverageSource& coverage,
    const TextureImportDesc& desc, std::vector<ImportDiagnostic>& diagnostics)
    -> Result<ScratchImage, TextureImportError>
  {
    auto rgba = image::format::ToRgba(std::move(image));
    if (!rgba.IsValid()) {
      return Err(TextureImportError::kUnsupportedFormat);
    }
    if (coverage.source.bytes.empty()) {
      diagnostics.push_back(
        CoverageUnused(coverage, desc.source_id, "cannot be read"));
      return Ok(std::move(rgba));
    }
    auto coverage_desc = desc;
    coverage_desc.source_id = coverage.source_id;
    coverage_desc.intent = TextureIntent::kOpacity;
    coverage_desc.source_color_space = ColorSpace::kLinear;
    coverage_desc.value_channel.reset();
    auto decoded = detail::DecodeSource(coverage.source.bytes, coverage_desc);
    const auto coverage_rgba
      = decoded ? image::format::ToRgba(std::move(*decoded)) : ScratchImage {};
    if (!coverage_rgba.IsValid()) {
      diagnostics.push_back(
        CoverageUnused(coverage, desc.source_id, "does not decode"));
      return Ok(std::move(rgba));
    }
    if (!image::content::ReplaceAlpha(rgba, coverage_rgba, coverage.mapping)) {
      diagnostics.push_back(CoverageUnused(
        coverage, desc.source_id, "differs from the texture in size"));
    }
    return Ok(std::move(rgba));
  }

  //! The format a source preserved as decoded is stored in, a grey image's
  //! expanded to RGBA. Float stays float and 16-bit stays 16-bit, linear;
  //! 8-bit colour keeps the source's encoding, so sRGB texels are stored as
  //! they are, not requantized to 8-bit linear.
  [[nodiscard]] auto PreservedFormat(
    const Format decoded, const ColorSpace source_space) noexcept -> Format
  {
    if (decoded == Format::kRGBA32Float) {
      return Format::kRGBA32Float;
    }
    if (image::format::IsUNorm16(decoded)) {
      return Format::kRGBA16UNorm;
    }
    return source_space == ColorSpace::kSRGB ? Format::kRGBA8UNormSRGB
                                             : Format::kRGBA8UNorm;
  }

  //! Resolve storage policy after decoding, then apply the existing cooker.
  [[nodiscard]] auto CookDecodedImage(ScratchImage&& image,
    TextureImportDesc desc, const ITexturePackingPolicy& policy,
    const TexturePipeline::OutputFormatPolicy output_format_policy,
    std::optional<std::chrono::microseconds> decode_duration) -> CookOutcome
  {
    const auto& meta = image.Meta();
    const bool preserve_source = output_format_policy
        == TexturePipeline::OutputFormatPolicy::kPreserveSource
      || (output_format_policy
          == TexturePipeline::OutputFormatPolicy::kMaterialPreset
        && graphics::detail::IsHdr(meta.format));
    if (preserve_source) {
      desc.output_format
        = PreservedFormat(meta.format, desc.source_color_space);
      desc.bc7_quality = Bc7Quality::kNone;
    }

    return {
      .cooked = CookTexture(std::move(image), desc, policy),
      .decode_duration = decode_duration,
    };
  }

  //! Decode and cook a single source payload.
  /*!
   Converts an encoded texture payload into a cooked texture. Supports
   optional equirectangular-to-cubemap conversion and cubemap layout
   extraction.

   @param source Encoded payload bytes.
   @param desc Import description for the texture.
   @param policy Packing policy used by the cooker.
   @param output_format_policy Source, material preset, or explicit storage
  policy.
   @param equirect_to_cubemap Whether to convert from equirectangular.
   @param cubemap_face_size Output face size for cubemap conversion.
   @param cubemap_layout Layout for cubemap face extraction.
   @return Cooked texture payload with decode duration if applicable.

  ### Performance Characteristics

  - Time Complexity: O(width * height) plus decode cost.
  - Memory: O(width * height) for decoded images.
  - Optimization: Decode and cook performed once per payload.

   @note Decode cost depends on the input format and decoder.
  */
  [[nodiscard]] auto CookFromBytes(const TexturePipeline::SourceBytes& source,
    const TextureImportDesc& desc, const ITexturePackingPolicy& policy,
    const TexturePipeline::OutputFormatPolicy output_format_policy,
    const bool equirect_to_cubemap, const uint32_t cubemap_face_size,
    const CubeMapImageLayout cubemap_layout) -> CookOutcome
  {
    if (source.bytes.empty()) {
      return {
        .cooked = Err(TextureImportError::kFileNotFound),
        .decode_duration = {},
      };
    }

    if (equirect_to_cubemap) {
      const auto decode_start = std::chrono::steady_clock::now();
      auto decoded = detail::DecodeSource(source.bytes, desc);
      const auto decode_end = std::chrono::steady_clock::now();
      const auto decode_duration
        = std::chrono::duration_cast<std::chrono::microseconds>(
          decode_end - decode_start);
      if (!decoded) {
        return {
          .cooked = Err(decoded.error()),
          .decode_duration = decode_duration,
        };
      }

      auto panorama = image::format::ToRgba(std::move(*decoded));
      if (!panorama.IsValid()) {
        return {
          .cooked = Err(TextureImportError::kUnsupportedFormat),
          .decode_duration = decode_duration,
        };
      }

      EquirectToCubeOptions options {
        .face_size = cubemap_face_size,
        .sample_filter = desc.mip_filter,
      };
      auto cube = ConvertEquirectangularToCube(panorama, options);
      if (!cube) {
        return {
          .cooked = Err(cube.error()),
          .decode_duration = decode_duration,
        };
      }

      return CookDecodedImage(
        std::move(*cube), desc, policy, output_format_policy, decode_duration);
    }

    if (cubemap_layout != CubeMapImageLayout::kUnknown) {
      const auto decode_start = std::chrono::steady_clock::now();
      auto decoded = detail::DecodeSource(source.bytes, desc);
      const auto decode_end = std::chrono::steady_clock::now();
      const auto decode_duration
        = std::chrono::duration_cast<std::chrono::microseconds>(
          decode_end - decode_start);
      if (!decoded) {
        return {
          .cooked = Err(decoded.error()),
          .decode_duration = decode_duration,
        };
      }

      auto cube = ExtractCubeFacesFromLayout(*decoded, cubemap_layout);
      if (!cube) {
        return {
          .cooked = Err(cube.error()),
          .decode_duration = decode_duration,
        };
      }

      return CookDecodedImage(
        std::move(*cube), desc, policy, output_format_policy, decode_duration);
    }

    const auto decode_start = std::chrono::steady_clock::now();
    auto decoded = detail::DecodeSource(source.bytes, desc);
    const auto decode_end = std::chrono::steady_clock::now();
    const auto decode_duration
      = std::chrono::duration_cast<std::chrono::microseconds>(
        decode_end - decode_start);
    if (!decoded) {
      return {
        .cooked = Err(decoded.error()),
        .decode_duration = decode_duration,
      };
    }

    return CookDecodedImage(
      std::move(*decoded), desc, policy, output_format_policy, decode_duration);
  }

  //! Decode, validate, assemble, and cook a set of source slices.
  /*!
   Decodes a source set, validates subresource metadata, and assembles the
   target texture (2D array, cube, or 3D volume) before cooking.

   @param source_set Source set containing decoded subresources.
   @param desc Import description for the texture.
   @param policy Packing policy used by the cooker.
   @param output_format_policy Source, material preset, or explicit storage
  policy.
   @return Cooked texture payload with accumulated decode duration.

  ### Performance Characteristics

  - Time Complexity: O(n * width * height) plus decode cost.
  - Memory: O(n * width * height) for decoded sources.
  - Optimization: Validates and assembles in a single pass.

   @note All sources must be single-mip and dimensionally consistent.
  */
  [[nodiscard]] auto CookFromSourceSet(const TextureSourceSet& source_set,
    const TextureImportDesc& desc, const ITexturePackingPolicy& policy,
    const TexturePipeline::OutputFormatPolicy output_format_policy)
    -> CookOutcome
  {
    const auto decode_start = std::chrono::steady_clock::now();
    auto assembled = detail::DecodeSourceSet(source_set, desc);
    const auto decode_duration
      = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - decode_start);
    if (!assembled) {
      return {
        .cooked = Err(assembled.error()),
        .decode_duration = decode_duration,
      };
    }

    auto assembled_desc = desc;
    assembled_desc.texture_type = assembled->Meta().texture_type;
    return CookDecodedImage(std::move(*assembled), assembled_desc, policy,
      output_format_policy, decode_duration);
  }

  //! Decodes `source`, gives it the alpha `coverage` holds, and cooks it.
  [[nodiscard]] auto CookWithCoverage(
    const TexturePipeline::SourceBytes& source,
    const TexturePipeline::CoverageSource& coverage,
    const TextureImportDesc& desc, const ITexturePackingPolicy& policy,
    const TexturePipeline::OutputFormatPolicy output_format_policy)
    -> CookOutcome
  {
    if (source.bytes.empty()) {
      return {
        .cooked = Err(TextureImportError::kFileNotFound),
        .decode_duration = {},
      };
    }
    const auto decode_start = std::chrono::steady_clock::now();
    auto diagnostics = std::vector<ImportDiagnostic> {};
    auto decoded = detail::DecodeSource(source.bytes, desc);
    if (decoded) {
      decoded = ApplyCoverage(std::move(*decoded), coverage, desc, diagnostics);
    }
    const auto decode_duration
      = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - decode_start);
    if (!decoded) {
      return {
        .cooked = Err(decoded.error()),
        .decode_duration = decode_duration,
        .diagnostics = std::move(diagnostics),
      };
    }
    auto outcome = CookDecodedImage(
      std::move(*decoded), desc, policy, output_format_policy, decode_duration);
    outcome.diagnostics = std::move(diagnostics);
    return outcome;
  }

  [[nodiscard]] auto CookFromSourceContent(
    TexturePipeline::SourceContent source,
    const std::optional<TexturePipeline::CoverageSource>& coverage,
    TextureImportDesc desc, const ITexturePackingPolicy& policy,
    const TexturePipeline::OutputFormatPolicy output_format_policy,
    const bool equirect_to_cubemap, const uint32_t cubemap_face_size,
    const CubeMapImageLayout cubemap_layout) -> CookOutcome
  {
    DLOG_F(1, "Cook source content");
    if (coverage.has_value()) {
      const auto* bytes = std::get_if<TexturePipeline::SourceBytes>(&source);
      const auto single_image = bytes != nullptr && !equirect_to_cubemap
        && cubemap_layout == CubeMapImageLayout::kUnknown;
      if (single_image) {
        return CookWithCoverage(
          *bytes, *coverage, desc, policy, output_format_policy);
      }
      const auto source_id = desc.source_id;
      auto outcome = CookFromSourceContent(std::move(source), std::nullopt,
        std::move(desc), policy, output_format_policy, equirect_to_cubemap,
        cubemap_face_size, cubemap_layout);
      outcome.diagnostics.push_back(CoverageUnused(*coverage, source_id,
        "applies only to a texture of one encoded image"));
      return outcome;
    }
    return std::visit(
      [&](auto& value) -> CookOutcome {
        using ValueT = std::decay_t<decltype(value)>;

        if constexpr (std::is_same_v<ValueT, TexturePipeline::SourceBytes>) {
          return CookFromBytes(value, desc, policy, output_format_policy,
            equirect_to_cubemap, cubemap_face_size, cubemap_layout);
        } else if constexpr (std::is_same_v<ValueT, TextureSourceSet>) {
          return CookFromSourceSet(value, desc, policy, output_format_policy);
        } else {
          return CookDecodedImage(
            std::move(value), desc, policy, output_format_policy, {});
        }
      },
      source);
  }

  //! What reading a texture's source produced: its diagnostics, and whether
  //! the source limit refused the source, which fails the texture without a
  //! fallback or a placeholder.
  struct SourceLoad {
    std::vector<ImportDiagnostic> diagnostics;
    bool too_large = false;
  };

  //! Reads `path` into `target`, or the first of `fallbacks` that exists
  //! when it is missing; the texture `source_id` names the diagnostics.
  auto ReadSourceBytes(TexturePipeline::SourceBytes& target,
    const std::filesystem::path& path,
    const std::span<const std::filesystem::path> fallbacks,
    const std::string& source_id, const observer_ptr<IAsyncFileReader> reader,
    const std::function<void(std::chrono::microseconds)>& on_io_duration)
    -> co::Co<SourceLoad>
  {
    const auto MakeDuration
      = [](const std::chrono::steady_clock::time_point start,
          const std::chrono::steady_clock::time_point end)
      -> std::chrono::microseconds {
      return std::chrono::duration_cast<std::chrono::microseconds>(end - start);
    };

    auto load = SourceLoad {};
    auto& diagnostics = load.diagnostics;

    const auto source_path_string = path.string();
    if (reader == nullptr) {
      diagnostics.push_back(
        MakeErrorDiagnosticMessage(std::string(import_codes::kFileReader),
          "Import session has no async file reader", source_id,
          source_path_string));
      co_return load;
    }

    const auto read_start = std::chrono::steady_clock::now();
    auto read_result = co_await reader.get()->ReadFile(path);
    // An oversized source is not missing: no file found by name stands in.
    if (!read_result.has_value()) {
      if (auto too_large = detail::SourceTooLargeDiagnostic(
            read_result.error(), path, reader->SourceLimit())) {
        diagnostics.push_back(std::move(*too_large));
        load.too_large = true;
        co_return load;
      }
    }
    if (!read_result.has_value()
      && read_result.error() != std::errc::operation_canceled) {
      for (const auto& fallback_path : fallbacks) {
        auto fallback = co_await reader.get()->ReadFile(fallback_path);
        if (fallback.has_value()) {
          diagnostics.push_back(MakeWarningDiagnostic(
            std::string(import_codes::kTextureFoundByName),
            "Texture file is missing; using '" + fallback_path.string()
              + "' instead",
            source_id, source_path_string));
          read_result = std::move(fallback);
          break;
        }
      }
    }
    const auto read_end = std::chrono::steady_clock::now();
    if (on_io_duration) {
      on_io_duration(MakeDuration(read_start, read_end));
    }
    if (!read_result.has_value()) {
      const auto message = "Failed to read texture file '" + source_path_string
        + "': " + read_result.error().message();
      diagnostics.push_back(
        MakeWarningDiagnostic(std::string(import_codes::kTextureLoadFailed),
          message, source_id, source_path_string));
      LOG_F(INFO,
        "TexturePipeline::Worker read failed: source_id='{}' path='{}'",
        source_id, source_path_string);
      co_return load;
    }

    auto bytes
      = std::make_shared<serio::ByteBuffer>(std::move(read_result.value()));
    target.bytes = std::as_const(*bytes).Bytes();
    target.owner = std::static_pointer_cast<const void>(bytes);
    LOG_F(INFO,
      "TexturePipeline::Worker read ok: source_id='{}' path='{}' bytes={}",
      source_id, source_path_string, bytes->Size().get());
    co_return load;
  }

  auto LoadSourceBytesIfNeeded(TexturePipeline::WorkItem& item,
    const observer_ptr<IAsyncFileReader> reader,
    const std::function<void(std::chrono::microseconds)>& on_io_duration)
    -> co::Co<SourceLoad>
  {
    auto* source_bytes
      = std::get_if<TexturePipeline::SourceBytes>(&item.source);
    if (source_bytes == nullptr || !source_bytes->bytes.empty()
      || item.source_path.empty()) {
      co_return SourceLoad {};
    }
    co_return co_await ReadSourceBytes(*source_bytes, item.source_path,
      item.fallback_source_paths, item.source_id, reader, on_io_duration);
  }

  //! Reads the coverage image of `item`, if it has one to read.
  /*!
   The coverage is optional: an image that cannot be read, too large ones
   included, only costs the texture its coverage, with a warning; it never
   fails the texture.
  */
  auto LoadCoverageBytesIfNeeded(TexturePipeline::WorkItem& item,
    const observer_ptr<IAsyncFileReader> reader,
    const std::function<void(std::chrono::microseconds)>& on_io_duration)
    -> co::Co<std::vector<ImportDiagnostic>>
  {
    if (!item.coverage.has_value() || !item.coverage->source.bytes.empty()
      || item.coverage->source_path.empty()) {
      co_return std::vector<ImportDiagnostic> {};
    }
    auto& coverage = *item.coverage;
    auto load = co_await ReadSourceBytes(coverage.source, coverage.source_path,
      coverage.fallback_source_paths, item.source_id, reader, on_io_duration);
    if (!coverage.source.bytes.empty()) {
      co_return std::move(load.diagnostics);
    }
    // The too-large error is the texture's only when the texture is too large.
    auto diagnostics = load.too_large ? std::vector<ImportDiagnostic> {}
                                      : std::move(load.diagnostics);
    diagnostics.push_back(CoverageUnused(coverage, item.source_id,
      load.too_large ? "is larger than the source limit" : "cannot be read"));
    item.coverage.reset();
    co_return diagnostics;
  }

  auto RunCookTaskForItem(TexturePipeline::WorkItem& item,
    co::ThreadPool& thread_pool, const ITexturePackingPolicy& policy)
    -> co::Co<CookOutcome>
  {
    auto desc = item.desc;
    desc.source_id = item.source_id;
    desc.stop_token = item.stop_token;

    auto source_ptr = std::make_shared<TexturePipeline::SourceContent>(
      std::move(item.source));
    co_return co_await thread_pool.Run(
      [source_ptr, coverage = std::move(item.coverage), desc = std::move(desc),
        policy = &policy, output_format_policy = item.output_format_policy,
        equirect_to_cubemap = item.equirect_to_cubemap,
        cubemap_face_size = item.cubemap_face_size,
        cubemap_layout = item.cubemap_layout, stop_token = item.stop_token](
        co::ThreadPool::CancelToken canceled) -> CookOutcome {
        DLOG_F(1, "Cook task begin");
        if (stop_token.stop_requested() || canceled) {
          return {
            .cooked = Err(TextureImportError::kCancelled),
            .decode_duration = {},
          };
        }
        return CookFromSourceContent(std::move(*source_ptr), coverage, desc,
          *policy, output_format_policy, equirect_to_cubemap, cubemap_face_size,
          cubemap_layout);
      });
  }

  [[nodiscard]] auto ComputeCookDuration(
    const std::chrono::microseconds total_cook,
    const std::optional<std::chrono::microseconds> decode_duration)
    -> std::chrono::microseconds
  {
    if (!decode_duration.has_value()) {
      return total_cook;
    }
    return (total_cook > *decode_duration) ? (total_cook - *decode_duration)
                                           : total_cook;
  }

  struct FinalizedTextureWork {
    TexturePipeline::WorkResult output;
    std::optional<TextureImportError> cook_error;
  };

  [[nodiscard]] auto FinalizeCookedTextureWork(TexturePipeline::WorkItem& item,
    const bool unknown_policy, std::vector<ImportDiagnostic> read_diagnostics,
    CookOutcome cooked, const std::chrono::microseconds total_cook)
    -> FinalizedTextureWork
  {
    auto finalized = FinalizedTextureWork {
      .output = TexturePipeline::WorkResult {
        .source_id = std::move(item.source_id),
        .texture_id = std::move(item.texture_id),
        .name = std::move(item.name),
        .source_key = item.source_key,
        .cooked = std::nullopt,
        .used_placeholder = false,
        .diagnostics = {},
        .success = false,
      },
      .cook_error = std::nullopt,
    };

    if (!read_diagnostics.empty()) {
      finalized.output.diagnostics.insert(finalized.output.diagnostics.end(),
        std::make_move_iterator(read_diagnostics.begin()),
        std::make_move_iterator(read_diagnostics.end()));
    }
    // A request names a packing policy it knows; an unknown one is a broken
    // request, never replaced by a placeholder.
    if (unknown_policy) {
      finalized.output.diagnostics.push_back(MakePackingPolicyDiagnostic(
        item.packing_policy_id, finalized.output.source_id));
      finalized.cook_error = TextureImportError::kInvalidOutputFormat;
      return finalized;
    }
    finalized.output.diagnostics.insert(finalized.output.diagnostics.end(),
      std::make_move_iterator(cooked.diagnostics.begin()),
      std::make_move_iterator(cooked.diagnostics.end()));

    finalized.output.telemetry.decode_duration = cooked.decode_duration;
    finalized.output.telemetry.cook_duration
      = ComputeCookDuration(total_cook, cooked.decode_duration);

    if (cooked.cooked.has_value()) {
      if (cooked.cooked->half_narrowing.Changed()) {
        finalized.output.diagnostics.push_back(MakeHalfNarrowingDiagnostic(
          cooked.cooked->half_narrowing, finalized.output.source_id));
      }
      finalized.output.cooked = std::move(cooked.cooked.value());
      finalized.output.success = true;
      return finalized;
    }

    const auto error = cooked.cooked.error();
    finalized.cook_error = error;
    // The read diagnostics already report an oversized source; it is never
    // replaced by a placeholder.
    if (error == TextureImportError::kCancelled
      || error == TextureImportError::kSourceTooLarge) {
      return finalized;
    }

    finalized.output.used_placeholder
      = item.failure_policy == TexturePipeline::FailurePolicy::kPlaceholder;
    finalized.output.diagnostics.push_back(MakeCookFailedDiagnostic(
      error, finalized.output.source_id, finalized.output.used_placeholder));
    return finalized;
  }

} // namespace

TexturePipeline::TexturePipeline(
  co::ThreadPool& thread_pool, std::optional<Config> config)
  : thread_pool_(thread_pool)
  , config_(config.has_value() ? config.value() : Config {})
  , input_channel_(config_.queue_capacity)
  , output_channel_(config_.queue_capacity)
{
}

TexturePipeline::~TexturePipeline()
{
  if (started_) {
    DLOG_IF_F(
      WARNING, HasPending(), "Destroyed with {} pending items", PendingCount());
  }

  input_channel_.Close();
  output_channel_.Close();
}

auto TexturePipeline::Start(co::Nursery& nursery) -> void
{
  DCHECK_F(!started_, "TexturePipeline::Start() called more than once");
  started_ = true;

  const auto worker_count = std::max(1U, config_.worker_count);
  for (uint32_t i = 0; i < worker_count; ++i) {
    nursery.Start([this] -> co::Co<> { co_await Worker(); });
  }
}

auto TexturePipeline::Submit(WorkItem item) -> co::Co<>
{
  const auto source_id = item.source_id;
  if (!co_await counters_.Send(input_channel_, std::move(item))) {
    LOG_F(
      WARNING, "TexturePipeline::Submit after close dropped '{}'", source_id);
  }
}

auto TexturePipeline::TrySubmit(WorkItem item) -> bool
{
  return counters_.TrySend(input_channel_, std::move(item));
}

auto TexturePipeline::Collect() -> co::Co<WorkResult>
{
  auto maybe_result = co_await output_channel_.Receive();
  if (!maybe_result.has_value()) {
    const auto progress = counters_.Progress();
    LOG_F(INFO,
      "TexturePipeline::Collect closed: pending={} submitted={} completed={} "
      "failed={}",
      counters_.PendingCount(), progress.submitted, progress.completed,
      progress.failed);
    co_return WorkResult {
      .source_id = {},
      .texture_id = {},
      .name = {},
      .source_key = nullptr,
      .cooked = {},
      .used_placeholder = false,
      .diagnostics = {},
      .success = false,
    };
  }

  LOG_F(INFO,
    "TexturePipeline::Collect result: source_id='{}' texture_id='{}' "
    "source_key={} success={} placeholder={}",
    maybe_result->source_id, maybe_result->texture_id, maybe_result->source_key,
    maybe_result->success, maybe_result->used_placeholder);
  counters_.OnCollected(maybe_result->success);
  co_return std::move(*maybe_result);
}

auto TexturePipeline::Close() -> void { input_channel_.Close(); }

auto TexturePipeline::HasPending() const noexcept -> bool
{
  return counters_.HasPending();
}

auto TexturePipeline::PendingCount() const noexcept -> size_t
{
  return counters_.PendingCount();
}

auto TexturePipeline::GetProgress() const noexcept -> PipelineProgress
{
  return counters_.Progress();
}

auto TexturePipeline::Worker() -> co::Co<>
{
  const auto MakeDuration
    = [](const std::chrono::steady_clock::time_point start,
        const std::chrono::steady_clock::time_point end)
    -> std::chrono::microseconds {
    return std::chrono::duration_cast<std::chrono::microseconds>(end - start);
  };

  while (true) {
    auto maybe_item = co_await input_channel_.Receive();
    if (!maybe_item.has_value()) {
      break;
    }

    auto item = std::move(*maybe_item);
    LOG_F(INFO,
      "TexturePipeline::Worker start: source_id='{}' texture_id='{}' "
      "source_key={} source_path='{}' stop_requested={} format_policy={}",
      item.source_id, item.texture_id, item.source_key,
      item.source_path.string(), item.stop_token.stop_requested(),
      static_cast<unsigned>(item.output_format_policy));
    if (item.stop_token.stop_requested()) {
      co_await ReportCancelled(std::move(item));
      continue;
    }

    if (item.on_started) {
      item.on_started();
    }
    auto NotifyFinished = [&item] -> void {
      if (item.on_finished) {
        item.on_finished();
      }
    };

    auto load = co_await LoadSourceBytesIfNeeded(
      item, config_.file_reader, config_.on_io_duration);
    auto coverage_diagnostics = co_await LoadCoverageBytesIfNeeded(
      item, config_.file_reader, config_.on_io_duration);
    load.diagnostics.insert(load.diagnostics.end(),
      std::make_move_iterator(coverage_diagnostics.begin()),
      std::make_move_iterator(coverage_diagnostics.end()));

    const auto policy = FindPackingPolicy(item.packing_policy_id);
    const bool unknown_policy = policy == nullptr;
    const bool can_cook = !load.too_large && !unknown_policy;
    const auto cook_start = std::chrono::steady_clock::now();
    auto cooked = can_cook
      ? co_await RunCookTaskForItem(item, thread_pool_, *policy)
      : CookOutcome {
          .cooked = Err(TextureImportError::kSourceTooLarge),
          .decode_duration = {},
        };
    const auto cook_end = std::chrono::steady_clock::now();

    auto finalized = FinalizeCookedTextureWork(item, unknown_policy,
      std::move(load.diagnostics), std::move(cooked),
      MakeDuration(cook_start, cook_end));

    if (!finalized.cook_error.has_value()) {
      LOG_F(INFO,
        "TexturePipeline::Worker cooked: source_id='{}' texture_id='{}' "
        "source_key={} success=true",
        finalized.output.source_id, finalized.output.texture_id,
        finalized.output.source_key);
    } else if (*finalized.cook_error == TextureImportError::kCancelled) {
      LOG_F(INFO,
        "TexturePipeline::Worker cancelled: source_id='{}' texture_id='{}' "
        "source_key={}",
        finalized.output.source_id, finalized.output.texture_id,
        finalized.output.source_key);
    } else if (finalized.output.used_placeholder) {
      LOG_F(INFO,
        "TexturePipeline::Worker placeholder: source_id='{}' texture_id='{}' "
        "source_key={}",
        finalized.output.source_id, finalized.output.texture_id,
        finalized.output.source_key);
    } else {
      LOG_F(INFO,
        "TexturePipeline::Worker failed: source_id='{}' texture_id='{}' "
        "source_key={} error={}",
        finalized.output.source_id, finalized.output.texture_id,
        finalized.output.source_key, static_cast<int>(*finalized.cook_error));
    }

    NotifyFinished();
    co_await output_channel_.Send(std::move(finalized.output));
  }

  co_return;
}

auto TexturePipeline::ReportCancelled(WorkItem item) -> co::Co<>
{
  WorkResult canceled {
    .source_id = std::move(item.source_id),
    .texture_id = std::move(item.texture_id),
    .name = std::move(item.name),
    .source_key = item.source_key,
    .cooked = std::nullopt,
    .used_placeholder = false,
    .diagnostics = {},
    .success = false,
  };
  if (item.on_finished) {
    item.on_finished();
  }
  co_await output_channel_.Send(std::move(canceled));
}

} // namespace oxygen::content::import
