//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Cooker/Import/IAsyncFileReader.h>
#include <Oxygen/Cooker/Import/ImportCodes.h>
#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/Import/ImportOptions.h>
#include <Oxygen/Cooker/Import/ImportProgress.h>
#include <Oxygen/Cooker/Import/ImportReport.h>
#include <Oxygen/Cooker/Import/ImportRequest.h>
#include <Oxygen/Cooker/Import/Internal/Emitters/ResourceDescriptorEmitter.h>
#include <Oxygen/Cooker/Import/Internal/Emitters/TextureEmitter.h>
#include <Oxygen/Cooker/Import/Internal/ImageDecode.h>
#include <Oxygen/Cooker/Import/Internal/ImportSession.h>
#include <Oxygen/Cooker/Import/Internal/Jobs/TextureImportJob.h>
#include <Oxygen/Cooker/Import/Internal/Jobs/TextureImportPolicy.h>
#include <Oxygen/Cooker/Import/Internal/Pipelines/TexturePipeline.h>
#include <Oxygen/Cooker/Import/Internal/TextureSourceAssembly_internal.h>
#include <Oxygen/Cooker/Import/Internal/Utils/SourceReadDiagnostics.h>
#include <Oxygen/Cooker/Import/TextureImportDesc.h>
#include <Oxygen/Cooker/Import/TextureImportError.h>
#include <Oxygen/Cooker/Import/TextureImportTypes.h>
#include <Oxygen/Cooker/Import/TextureSourceAssembly.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Data/PakFormat.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Serio/ByteBuffer.h>
#include <Oxygen/Serio/Error.h>

namespace {

using oxygen::Format;
using oxygen::kCubeFaceCount;
using oxygen::TextureType;
using oxygen::content::import::Bc7Quality;
using oxygen::content::import::CubeMapImageLayout;
using oxygen::content::import::ImportOptions;
using oxygen::content::import::ImportTelemetry;
using oxygen::content::import::IsHdrFormat;
using oxygen::content::import::TextureImportDesc;
using oxygen::content::import::TextureImportError;
using oxygen::content::import::TextureIntent;

auto IsColorIntent(const TextureIntent intent) -> bool
{
  switch (intent) {
  case TextureIntent::kAlbedo:
  case TextureIntent::kEmissive:
    return true;
  case TextureIntent::kNormalTS:
  case TextureIntent::kRoughness:
  case TextureIntent::kMetallic:
  case TextureIntent::kAO:
  case TextureIntent::kOpacity:
  case TextureIntent::kORMPacked:
  case TextureIntent::kHdrEnvironment:
  case TextureIntent::kHdrLightProbe:
  case TextureIntent::kData:
  case TextureIntent::kHeightMap:
    return false;
  }

  return false;
}

[[nodiscard]] auto IsBc7Format(const Format format) noexcept -> bool
{
  return format == Format::kBC7UNorm || format == Format::kBC7UNormSRGB;
}

[[nodiscard]] auto NormalizeBc7Quality(
  const Format format, const Bc7Quality quality) noexcept -> Bc7Quality
{
  return IsBc7Format(format) ? quality : Bc7Quality::kNone;
}

[[nodiscard]] auto NormalizeTextureId(const std::filesystem::path& source_path)
  -> std::string
{
  auto normalized = source_path.lexically_normal();
  normalized.make_preferred();
  return normalized.generic_string();
}

[[nodiscard]] auto BuildPreflightDesc(
  const ImportOptions::TextureTuning& tuning, const bool is_hdr_input,
  const TextureType type) -> TextureImportDesc
{
  TextureImportDesc desc {};
  desc.texture_type = type;
  desc.width = 1;
  desc.height = 1;
  desc.depth = 1;
  const bool is_cube = type == TextureType::kTextureCube
    || type == TextureType::kTextureCubeArray;
  desc.array_layers = is_cube ? kCubeFaceCount : 1;
  desc.intent = tuning.intent;
  desc.source_color_space = tuning.source_color_space;
  desc.flip_y_on_decode = tuning.flip_y_on_decode;
  desc.force_rgba_on_decode = tuning.force_rgba_on_decode;
  desc.flip_normal_green = tuning.flip_normal_green;
  desc.renormalize_normals_in_mips = tuning.renormalize_normals_in_mips;
  desc.exposure_ev = tuning.exposure_ev;
  desc.hdr_handling = tuning.hdr_handling;
  desc.bake_hdr_to_ldr = tuning.bake_hdr_to_ldr;
  desc.max_size = tuning.max_size;

  if (tuning.enabled) {
    desc.mip_policy = tuning.mip_policy;
    desc.max_mip_levels = tuning.max_mip_levels;
    desc.mip_filter = tuning.mip_filter;
    desc.output_format = IsColorIntent(desc.intent) ? tuning.color_output_format
                                                    : tuning.data_output_format;
    desc.bc7_quality
      = NormalizeBc7Quality(desc.output_format, tuning.bc7_quality);
  } else {
    desc.output_format = Format::kRGBA8UNorm;
    desc.bc7_quality = Bc7Quality::kNone;
  }

  if (desc.intent == TextureIntent::kHdrEnvironment
    || desc.intent == TextureIntent::kHdrLightProbe) {
    const bool is_float_output = desc.output_format == Format::kRGBA16Float
      || desc.output_format == Format::kRGBA32Float
      || desc.output_format == Format::kR11G11B10Float;
    if (!is_float_output && !is_hdr_input) {
      desc.bake_hdr_to_ldr = true;
    }
  }

  return desc;
}

[[nodiscard]] auto ValidatePreflight(const ImportOptions::TextureTuning& tuning,
  std::span<const std::byte> bytes, std::string_view extension,
  const TextureType type) -> std::optional<TextureImportError>
{
  const bool is_hdr_input = IsHdrFormat(bytes, extension);
  auto desc = BuildPreflightDesc(tuning, is_hdr_input, type);
  return desc.Validate();
}

} // namespace

namespace oxygen::content::import::detail {

/*!
 Execute a standalone texture import workflow.

 Loads the source, cooks it through the texture pipeline, and emits the
 cooked texture and its descriptor.
*/
auto TextureImportJob::ExecuteAsync() -> co::Co<ImportReport>
{
  // Refuses an identity in no mount before any work.
  static_cast<void>(Request().GetTextureDescriptorRelPath());

  DLOG_F(INFO, "Starting job: job_id={} path={}", JobId(),
    Request().source_path.string());

  const auto job_start = std::chrono::steady_clock::now();
  ImportTelemetry telemetry {};
  const auto MakeDuration
    = [](const std::chrono::steady_clock::time_point start,
        const std::chrono::steady_clock::time_point end)
    -> std::chrono::microseconds {
    return std::chrono::duration_cast<std::chrono::microseconds>(end - start);
  };
  const auto FinalizeWithTelemetry
    = [&](ImportSession& session) -> co::Co<ImportReport> {
    const auto finalize_start = std::chrono::steady_clock::now();
    auto report = co_await FinalizeSession(session);
    const auto finalize_end = std::chrono::steady_clock::now();
    telemetry.finalize_duration = MakeDuration(finalize_start, finalize_end);
    telemetry.total_duration = MakeDuration(job_start, finalize_end);
    telemetry.io_duration = session.IoDuration();
    telemetry.source_load_duration = session.SourceLoadDuration();
    telemetry.decode_duration = session.DecodeDuration();
    telemetry.load_duration
      = session.SourceLoadDuration() + session.LoadDuration();
    telemetry.cook_duration = session.CookDuration();
    telemetry.emit_duration = session.EmitDuration();
    report.telemetry = telemetry;
    co_return report;
  };

  {
    [[maybe_unused]] const auto& tuning = Request().options.texture_tuning;
    DLOG_SCOPE_F(INFO, "Texture tuning");
    DLOG_F(INFO, "  enabled: {}", tuning.enabled);
    DLOG_F(INFO, "  intent: {}", tuning.intent);
    DLOG_F(INFO, "  color_space: {}", tuning.source_color_space);
    DLOG_F(INFO, "  output_format: {}", tuning.color_output_format);
    DLOG_F(INFO, "  data_format: {}", tuning.data_output_format);
    DLOG_F(INFO, "  mip_policy: {}", tuning.mip_policy);
    DLOG_F(INFO, "  mip_filter: {}", tuning.mip_filter);
    DLOG_F(INFO, "  bc7_quality: {}", tuning.bc7_quality);
    DLOG_F(INFO, "  max_mips: {}", tuning.max_mip_levels);
    DLOG_F(INFO, "  packing_policy: {}", tuning.packing_policy_id);
    DLOG_F(INFO, "  cubemap: {}", tuning.import_cubemap);
    DLOG_F(INFO, "  equirect_to_cube: {}", tuning.equirect_to_cubemap);
    DLOG_F(INFO, "  cube_face_size: {}", tuning.cubemap_face_size);
    DLOG_F(INFO, "  cube_layout: {}", tuning.cubemap_layout);
    DLOG_F(INFO, "  flip_y: {}", tuning.flip_y_on_decode);
    DLOG_F(INFO, "  flip_normal_green: {}", tuning.flip_normal_green);
    DLOG_F(INFO, "  renormalize: {}", tuning.renormalize_normals_in_mips);
    DLOG_F(INFO, "  hdr_handling: {}", tuning.hdr_handling);
    DLOG_F(INFO, "  exposure: {} EV", tuning.exposure_ev);
    DLOG_F(INFO, "  force_rgba: {}", tuning.force_rgba_on_decode);
  }

  EnsureCookedRoot();

  auto& session = Session();

  auto& pipeline = CreatePipeline<TexturePipeline>(*ThreadPool(),
    TexturePipeline::Config {
      .file_reader = {},
      .on_io_duration = {},
    });

  ReportPhaseProgress(ImportPhase::kLoading, 0.0F, "Loading texture source...");
  const auto load_start = std::chrono::steady_clock::now();
  auto source = co_await LoadSource(session);
  const auto load_end = std::chrono::steady_clock::now();
  session.AddSourceLoadDuration(MakeDuration(load_start, load_end));
  if (source.io_duration.has_value()) {
    session.AddIoDuration(*source.io_duration);
  }
  if (!source.success) {
    ReportPhaseProgress(ImportPhase::kFailed, 1.0F, "Texture load failed");
    co_return co_await FinalizeWithTelemetry(session);
  }

  DLOG_F(INFO, "Texture source loaded: type={} sources={}", source.texture_type,
    source.source_set.has_value() ? source.source_set->Count() : 1U);

  const auto item_name = Request().source_path.filename().string();
  ReportPhaseProgress(ImportPhase::kWorking, 0.0F, "Cooking texture...");
  ReportItemProgress(ProgressEventKind::kItemStarted, ImportPhase::kWorking,
    0.4F, "Texture item started", "Texture", item_name);
  auto cooked = co_await CookTexture(source, session, pipeline);
  if (cooked.telemetry.decode_duration.has_value()) {
    session.AddDecodeDuration(*cooked.telemetry.decode_duration);
  }
  if (cooked.telemetry.load_duration.has_value()) {
    session.AddLoadDuration(*cooked.telemetry.load_duration);
  }
  if (cooked.telemetry.cook_duration.has_value()) {
    session.AddCookDuration(*cooked.telemetry.cook_duration);
  }
  if (!cooked.payload.has_value() && !cooked.used_fallback) {
    ReportPhaseProgress(ImportPhase::kFailed, 1.0F, "Texture cook failed");
    co_return co_await FinalizeWithTelemetry(session);
  }

  if (cooked.payload.has_value()) {
    ReportPhaseProgress(ImportPhase::kFinalizing, 0.7F, "Emitting texture...");
    const auto emit_start = std::chrono::steady_clock::now();
    if (!co_await EmitTexture(std::move(*cooked.payload), session)) {
      ReportPhaseProgress(ImportPhase::kFailed, 1.0F, "Texture emit failed");
      co_return co_await FinalizeWithTelemetry(session);
    }
    const auto emit_end = std::chrono::steady_clock::now();
    telemetry.emit_duration = MakeDuration(emit_start, emit_end);
  } else if (cooked.used_fallback) {
    const auto emit_start = std::chrono::steady_clock::now();
    auto& emitter = session.TextureEmitter();
    emitter.EnsureFallbackTexture();
    const auto descriptor
      = emitter.TryGetDescriptor(data::pak::core::kFallbackResourceIndex);
    if (!descriptor.has_value()) {
      session.AddDiagnostic({
        .severity = ImportSeverity::kError,
        .code = std::string(import_codes::kTextureFallbackDescriptorMissing),
        .message = "Missing fallback texture descriptor",
        .source_path = Request().source_path.string(),
        .object_path = {},
      });
      co_return co_await FinalizeWithTelemetry(session);
    }
    auto fallback_descriptor_emit_failed = false;
    try {
      EmitDescriptor(
        session, data::pak::core::kFallbackResourceIndex, *descriptor);
    } catch (const std::exception& ex) {
      session.AddDiagnostic({
        .severity = ImportSeverity::kError,
        .code = std::string(import_codes::kTextureFallbackDescriptorEmitFailed),
        .message = std::string("Failed to emit fallback texture descriptor: ")
          + ex.what(),
        .source_path = Request().source_path.string(),
        .object_path = {},
      });
      fallback_descriptor_emit_failed = true;
    }
    if (fallback_descriptor_emit_failed) {
      co_return co_await FinalizeWithTelemetry(session);
    }
    const auto emit_end = std::chrono::steady_clock::now();
    session.AddEmitDuration(MakeDuration(emit_start, emit_end));
  }

  ReportItemProgress(ProgressEventKind::kItemFinished, ImportPhase::kWorking,
    1.0F, "Texture item finished", "Texture", item_name);
  ReportPhaseProgress(ImportPhase::kFinalizing, 0.9F, "Finalizing import...");
  auto report = co_await FinalizeWithTelemetry(session);

  ReportPhaseProgress(
    report.success ? ImportPhase::kComplete : ImportPhase::kFailed, 1.0F,
    report.success ? "Import complete" : "Import failed");

  co_return report;
}

namespace {

  //! Reads `path`, adding its time to `io_duration`; a failed read is
  //! reported to `session` and gives nothing.
  auto ReadTextureFile(IAsyncFileReader& reader,
    const std::filesystem::path& path, ImportSession& session,
    std::chrono::microseconds& io_duration)
    -> co::Co<std::optional<serio::ByteBuffer>>
  {
    const auto read_start = std::chrono::steady_clock::now();
    auto read_result = co_await reader.ReadFile(path);
    io_duration += std::chrono::duration_cast<std::chrono::microseconds>(
      std::chrono::steady_clock::now() - read_start);
    if (read_result.has_value()) {
      co_return std::move(read_result.value());
    }

    const auto error = read_result.error();
    if (auto too_large
      = SourceTooLargeDiagnostic(error, path, reader.SourceLimit())) {
      session.AddDiagnostic(std::move(*too_large));
    } else {
      session.AddDiagnostic({
        .severity = ImportSeverity::kError,
        .code = std::string(import_codes::kTextureReadFailed),
        .message = error.message(),
        .source_path = path.string(),
        .object_path = {},
      });
    }
    co_return std::nullopt;
  }

  //! Checks the tuning against the source `bytes` of `path`, reporting a
  //! descriptor it refuses to `session`.
  auto PreflightAccepts(const ImportOptions::TextureTuning& tuning,
    const serio::ByteBuffer& bytes, const std::filesystem::path& path,
    const TextureType type, ImportSession& session) -> bool
  {
    const auto error = ValidatePreflight(
      tuning, bytes.Bytes(), path.extension().string(), type);
    if (!error.has_value()) {
      return true;
    }
    session.AddDiagnostic({
      .severity = ImportSeverity::kError,
      .code = std::string(import_codes::kTextureDescInvalid),
      .message
      = std::string("Invalid texture descriptor: ") + to_string(*error),
      .source_path = path.string(),
      .object_path = {},
    });
    return false;
  }

  //! The texture type explicit sources assemble: a volume when any has a
  //! depth slice, a cube or cube array when the tuning imports a cube, an
  //! array when any has a layer past 0, and 2D otherwise.
  auto SourceSetType(const std::span<const ImportSource> mappings,
    const bool import_cubemap) -> TextureType
  {
    uint32_t layers = 0U;
    bool has_slices = false;
    for (const auto& mapping : mappings) {
      layers
        = (std::max)(layers, uint32_t { mapping.subresource.array_layer } + 1U);
      has_slices = has_slices || mapping.subresource.depth_slice != 0U;
    }
    if (has_slices) {
      return TextureType::kTexture3D;
    }
    if (import_cubemap) {
      return layers > kCubeFaceCount ? TextureType::kTextureCubeArray
                                     : TextureType::kTextureCube;
    }
    return layers > 1U ? TextureType::kTexture2DArray : TextureType::kTexture2D;
  }

} // namespace

//! Load the texture bytes: one source file, six discovered cube faces, or the
//! request's explicit subresource sources.
auto TextureImportJob::LoadSource(ImportSession& session)
  -> co::Co<TextureSource>
{
  TextureSource source {};
  source.source_id = Request().source_path.string();

  auto reader = FileReader();
  if (reader == nullptr) {
    session.AddDiagnostic({
      .severity = ImportSeverity::kError,
      .code = std::string(import_codes::kTextureReaderMissing),
      .message = "Async file reader is not available",
      .source_path = Request().source_path.string(),
      .object_path = {},
    });
    co_return source;
  }

  std::chrono::microseconds io_duration { 0 };
  const auto Finish = [&](TextureSource& target) -> TextureSource&& {
    if (io_duration.count() > 0) {
      target.io_duration = io_duration;
    }
    return std::move(target);
  };
  const auto& tuning = Request().options.texture_tuning;

  // Explicit subresource sources, or the six faces found beside the source.
  std::vector<ImportSource> mappings = Request().additional_sources;
  if (mappings.empty() && tuning.import_cubemap && !tuning.equirect_to_cubemap
    && tuning.cubemap_layout == CubeMapImageLayout::kUnknown) {
    auto discovered
      = co_await DiscoverCubeFacePaths(Request().source_path, *reader);
    if (!discovered.has_value()) {
      session.AddDiagnostic({
        .severity = ImportSeverity::kError,
        .code = discovered.error() == serio::Error::kNotFound
          ? std::string(import_codes::kTextureCubemapFacesMissing)
          : std::string(import_codes::kTextureReadFailed),
        .message = discovered.error().message(),
        .source_path = Request().source_path.string(),
        .object_path = {},
      });
      co_return Finish(source);
    }
    uint16_t face = 0U;
    for (const auto& face_path : discovered.value()) {
      mappings.push_back({
        .path = face_path,
        .subresource = SubresourceId {
          .array_layer = face++,
          .mip_level = 0U,
          .depth_slice = 0U,
        },
      });
    }
  }

  if (!mappings.empty()) {
    source.texture_type = SourceSetType(mappings, tuning.import_cubemap);
    TextureSourceSet sources;
    for (const auto& mapping : mappings) {
      auto bytes
        = co_await ReadTextureFile(*reader, mapping.path, session, io_duration);
      if (!bytes.has_value()
        || !PreflightAccepts(
          tuning, *bytes, mapping.path, source.texture_type, session)) {
        co_return Finish(source);
      }
      if (!source.is_hdr_input.has_value()) {
        source.is_hdr_input
          = IsHdrFormat(bytes->Bytes(), mapping.path.extension().string());
      }
      sources.Add({
        .bytes = std::move(*bytes),
        .subresource = mapping.subresource,
        .source_id = mapping.path.string(),
      });
    }
    source.source_set = std::move(sources);
    source.success = true;
    co_return Finish(source);
  }

  // One source file: a 2D texture, or a cube from a panorama or face layout.
  const bool is_cube_image = tuning.equirect_to_cubemap
    || tuning.cubemap_layout != CubeMapImageLayout::kUnknown;
  if (tuning.equirect_to_cubemap && tuning.cubemap_face_size == 0U) {
    session.AddDiagnostic({
      .severity = ImportSeverity::kError,
      .code = std::string(import_codes::kTextureCubemapFaceSizeMissing),
      .message = "Cubemap face size is required for equirect conversion",
      .source_path = Request().source_path.string(),
      .object_path = {},
    });
    co_return Finish(source);
  }
  source.texture_type
    = is_cube_image ? TextureType::kTextureCube : TextureType::kTexture2D;
  auto bytes = co_await ReadTextureFile(
    *reader, Request().source_path, session, io_duration);
  if (!bytes.has_value()
    || !PreflightAccepts(
      tuning, *bytes, Request().source_path, source.texture_type, session)) {
    co_return Finish(source);
  }
  source.is_hdr_input
    = IsHdrFormat(bytes->Bytes(), Request().source_path.extension().string());
  source.bytes = std::make_shared<serio::ByteBuffer>(std::move(*bytes));
  source.success = true;
  co_return Finish(source);
}

//! Cook the texture via the async TexturePipeline.
auto TextureImportJob::CookTexture(
  TextureSource& source, ImportSession& session, TexturePipeline& pipeline)
  -> co::Co<CookedTextureResult>
{
  const auto& tuning = Request().options.texture_tuning;
  const auto packing_policy_id = PackingPolicyForTextureTuning(tuning);

  // The decoded sources set the extent; the cook validates the result.
  auto desc = BuildPreflightDesc(
    tuning, source.is_hdr_input.value_or(false), source.texture_type);
  desc.source_id = source.source_id;
  desc.width = 0;
  desc.height = 0;

  {
    DLOG_SCOPE_F(INFO, "Texture descriptor");
    DLOG_F(INFO, "  type: {}", desc.texture_type);
    DLOG_F(INFO, "  intent: {}", desc.intent);
    DLOG_F(INFO, "  color_space: {}", desc.source_color_space);
    DLOG_F(INFO, "  size: {}x{}", desc.width, desc.height);
    DLOG_F(INFO, "  depth: {}", desc.depth);
    DLOG_F(INFO, "  layers: {}", desc.array_layers);
    DLOG_F(INFO, "  output_format: {}", desc.output_format);
    DLOG_F(INFO, "  mip_policy: {}", desc.mip_policy);
    DLOG_F(INFO, "  max_mips: {}", desc.max_mip_levels);
    DLOG_F(INFO, "  mip_filter: {}", desc.mip_filter);
    DLOG_F(INFO, "  packing: {}", packing_policy_id);
  }

  const auto texture_id = NormalizeTextureId(Request().source_path);

  TexturePipeline::WorkItem item {};
  item.source_id = source.source_id;
  item.texture_id = texture_id.empty() ? source.source_id : texture_id;
  item.desc = desc;
  item.packing_policy_id = packing_policy_id;
  item.output_format_policy = tuning.enabled
    ? TexturePipeline::OutputFormatPolicy::kExplicit
    : TexturePipeline::OutputFormatPolicy::kPreserveSource;
  item.failure_policy = FailurePolicyForTextureTuning(tuning);
  item.equirect_to_cubemap = tuning.equirect_to_cubemap;
  item.cubemap_face_size = tuning.cubemap_face_size;
  item.cubemap_layout = tuning.cubemap_layout;
  if (source.source_set.has_value()) {
    item.source = std::move(source.source_set.value());
  } else if (source.bytes != nullptr) {
    TexturePipeline::SourceBytes raw_source {
      .bytes = source.bytes->Bytes(),
      .owner = std::static_pointer_cast<const void>(source.bytes),
    };
    item.source = std::move(raw_source);
  } else {
    session.AddDiagnostic({
      .severity = ImportSeverity::kError,
      .code = std::string(import_codes::kTextureSourceMissing),
      .message = "Texture source data is missing",
      .source_path = Request().source_path.string(),
      .object_path = {},
    });
    co_return CookedTextureResult {};
  }
  item.stop_token = StopToken();

  co_await pipeline.Submit(std::move(item));
  pipeline.Close();

  auto result = co_await pipeline.Collect();
  for (const auto& diagnostic : result.diagnostics) {
    session.AddDiagnostic(diagnostic);
  }

  if (!result.success || !result.cooked.has_value()) {
    if (result.used_placeholder) {
      session.AddDiagnostic({
        .severity = ImportSeverity::kWarning,
        .code = std::string(import_codes::kTexturePlaceholderUsed),
        .message = "Texture cooking failed; using fallback texture",
        .source_path = Request().source_path.string(),
        .object_path = {},
      });
      // Ensure the texture emitter is initialized for fallback index use.
      [[maybe_unused]] auto& texture_emitter = session.TextureEmitter();
      co_return {
        .payload = std::nullopt,
        .telemetry = result.telemetry,
        .used_fallback = true,
      };
    }

    session.AddDiagnostic({
      .severity = ImportSeverity::kError,
      .code = std::string(import_codes::kTextureCookFailed),
      .message = "Texture pipeline did not return a cooked payload",
      .source_path = Request().source_path.string(),
      .object_path = {},
    });
    co_return {
      .payload = std::nullopt,
      .telemetry = result.telemetry,
      .used_fallback = false,
    };
  }

  co_return {
    .payload = std::move(result.cooked),
    .telemetry = result.telemetry,
    .used_fallback = false,
  };
}

//! Emit the cooked texture via TextureEmitter.
auto TextureImportJob::EmitTexture(
  CookedTexturePayload cooked, ImportSession& session) -> co::Co<bool>
{
  try {
    auto& emitter = session.TextureEmitter();
    const auto emit_start = std::chrono::steady_clock::now();
    const auto index = emitter.Emit(std::move(cooked));
    const auto descriptor = emitter.TryGetDescriptor(index);
    if (!descriptor.has_value()) {
      session.AddDiagnostic({
        .severity = ImportSeverity::kError,
        .code = std::string(import_codes::kTextureJobDescriptorMissing),
        .message = "Missing descriptor for emitted texture index "
          + std::to_string(index),
        .source_path = Request().source_path.string(),
        .object_path = {},
      });
      co_return false;
    }
    EmitDescriptor(
      session, data::pak::core::ResourceIndexT { index }, *descriptor);
    const auto emit_end = std::chrono::steady_clock::now();
    session.AddEmitDuration(
      std::chrono::duration_cast<std::chrono::microseconds>(
        emit_end - emit_start));
    DLOG_F(INFO, "Texture emitted at index={}", index);
    co_return true;
  } catch (const std::exception& ex) {
    session.AddDiagnostic({
      .severity = ImportSeverity::kError,
      .code = std::string(import_codes::kTextureEmitFailed),
      .message = std::string("Texture emission failed: ") + ex.what(),
      .source_path = Request().source_path.string(),
      .object_path = {},
    });
    co_return false;
  }
}

//! Apply the effective layout to both ordinary and fallback texture
//! descriptors.
auto TextureImportJob::EmitDescriptor(ImportSession& session,
  const data::pak::core::ResourceIndexT index,
  const data::pak::core::TextureResourceDesc& descriptor) -> void
{
  static_cast<void>(session.ResourceDescriptorEmitter().EmitTexture(
    Request().asset_virtual_path, index, descriptor));
}

//! Finalize the session and return the import report.
auto TextureImportJob::FinalizeSession(ImportSession& session)
  -> co::Co<ImportReport>
{
  co_return co_await session.Finalize();
}

} // namespace oxygen::content::import::detail
