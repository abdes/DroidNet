//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/LoaderContext.h>
#include <Oxygen/Content/Loaders/GeometryLoader.h>
#include <Oxygen/Cooker/Import/IAsyncFileReader.h>
#include <Oxygen/Cooker/Import/ImportCodes.h>
#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/Import/ImportProgress.h>
#include <Oxygen/Cooker/Import/ImportReport.h>
#include <Oxygen/Cooker/Import/ImportRequest.h>
#include <Oxygen/Cooker/Import/Internal/AssetReferenceBuilder.h>
#include <Oxygen/Cooker/Import/Internal/Emitters/AssetEmitter.h>
#include <Oxygen/Cooker/Import/Internal/ImportSession.h>
#include <Oxygen/Cooker/Import/Internal/Jobs/SceneDescriptorImportJob.h>
#include <Oxygen/Cooker/Import/Internal/Pipelines/PhysicsSidecarImportPipeline.h>
#include <Oxygen/Cooker/Import/Internal/Pipelines/ScenePipeline.h>
#include <Oxygen/Cooker/Import/Internal/SceneBuild.h>
#include <Oxygen/Cooker/Import/Internal/ScenePhysicsFollowers.h>
#include <Oxygen/Cooker/Import/Internal/SceneScripts.h>
#include <Oxygen/Cooker/Import/Internal/SceneSource.h>
#include <Oxygen/Cooker/Import/Internal/Utils/MountedCookedSources.h>
#include <Oxygen/Cooker/Import/Internal/Utils/TextureReferenceResolver.h>
#include <Oxygen/Cooker/Import/Internal/Utils/VirtualPathResolution.h>
#include <Oxygen/Cooker/Import/SourceMounts.h>
#include <Oxygen/Core/Detail/FormatUtils.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/DescriptorExtensions.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/PakFormat.h>
#include <Oxygen/Data/PakFormatSerioWriters.h>
#include <Oxygen/Data/PakFormat_core.h>
#include <Oxygen/Data/PakFormat_world.h>
#include <Oxygen/Data/PhysicsSceneAsset.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/Data/SceneComposition.h>
#include <Oxygen/Data/SceneIds.h>
#include <Oxygen/Data/Schema/Generated.SceneComponents.h>
#include <Oxygen/Data/StableId.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Serio/ByteBuffer.h>
#include <Oxygen/Serio/MemoryStream.h>
#include <Oxygen/Serio/Reader.h>
#include <Oxygen/Serio/Writer.h>

namespace oxygen::content::import::detail {

namespace {

  struct SceneDescriptorExecutionContext final {
    // NOLINTBEGIN(*-avoid-const-or-ref-data-members)
    ImportSession& session;
    const ImportRequest& request;
    // NOLINTEND(*-avoid-const-or-ref-data-members)
    std::vector<internal::MountedCookedSource> mounts;
    std::unordered_map<std::string, std::pair<data::AssetKey, data::AssetType>>
      index_cache;
    std::unordered_map<data::AssetKey, std::unique_ptr<data::GeometryAsset>>
      geometries;
  };

  struct LinkedSceneDescriptor final {
    std::string scene_name;
    SceneBuild build;
    std::vector<data::AssetKey> geometry_keys;
    std::vector<SceneEnvironmentSystem> environment_systems;
    data::AssetReferences environment_references;
  };

  class SceneDescriptorAdapter final {
  public:
    explicit SceneDescriptorAdapter(SceneBuild build)
      : build_(std::move(build))
    {
    }

    [[nodiscard]] auto BuildSceneStage(const SceneStageInput& stage_input,
      std::vector<ImportDiagnostic>& diagnostics) const -> SceneStageResult
    {
      if (stage_input.stop_token.stop_requested()) {
        diagnostics.push_back({
          .severity = ImportSeverity::kError,
          .code = std::string(import_codes::kCanceled),
          .message = "Import canceled",
          .source_path = std::string(stage_input.source_id),
          .object_path = {},
        });
        return {};
      }

      return SceneStageResult {
        .build = build_,
        .success = true,
      };
    }

  private:
    SceneBuild build_;
  };

  auto AddDiagnostic(ImportSession& session, const ImportRequest& request,
    const ImportSeverity severity, std::string code, std::string message,
    std::string json_pointer = {}) -> void
  {
    session.AddDiagnostic({
      .severity = severity,
      .code = std::move(code),
      .message = std::move(message),
      .source_path = request.source_path.string(),
      .json_pointer = std::move(json_pointer),
    });
  }

  auto AddDiagnostics(
    ImportSession& session, std::vector<ImportDiagnostic> diagnostics) -> void
  {
    for (auto& diagnostic : diagnostics) {
      session.AddDiagnostic(std::move(diagnostic));
    }
  }

  auto MakeDuration(const std::chrono::steady_clock::time_point start,
    const std::chrono::steady_clock::time_point end)
    -> std::chrono::microseconds
  {
    return std::chrono::duration_cast<std::chrono::microseconds>(end - start);
  }

  //! The physics sidecars the job's own cooked root lists for the scene in
  //! flight `scene` that were cooked for other nodes.
  auto FindPhysicsFollowers(const ImportSession& session,
    const std::span<const internal::MountedCookedSource> mounts,
    const ImportRequest::InflightSceneContext& scene)
    -> std::vector<internal::ScenePhysicsFollower>
  {
    const auto own_root = session.CookedRoot().lexically_normal();
    for (const auto& mount : mounts) {
      if (mount.content.has_value()
        && mount.root.lexically_normal() == own_root) {
        const auto layout = data::ComputeNodeLayoutHash(
          data::SceneAsset(scene.scene_key, scene.descriptor_bytes).GetNodes());
        return internal::FindScenePhysicsFollowers(
          *mount.content, scene.scene_key, layout);
      }
    }
    return {};
  }

  auto FinalizeInto(ImportSession& session, ImportReport& report) -> co::Co<>
  {
    report = co_await session.Finalize();
  }

  //! Adds to the scene's `report` what cooking a sidecar that follows it
  //! reported: its diagnostics, and its outputs when it published.
  /*!
   A publication failure reaches every session of the cohort alike, so a
   diagnostic the scene already reports is not repeated.
  */
  auto MergeFollowerReport(ImportReport& report, ImportReport follower) -> void
  {
    const auto reported = [&report](const ImportDiagnostic& diagnostic) {
      return std::ranges::any_of(
        report.diagnostics, [&diagnostic](const ImportDiagnostic& held) {
          return held.severity == diagnostic.severity
            && held.code == diagnostic.code
            && held.message == diagnostic.message
            && held.source_path == diagnostic.source_path;
        });
    };
    for (auto& diagnostic : follower.diagnostics) {
      if (reported(diagnostic)) {
        continue;
      }
      switch (diagnostic.severity) {
      case ImportSeverity::kInfo:
        ++report.packaging.diagnostics_info;
        break;
      case ImportSeverity::kWarning:
        ++report.packaging.diagnostics_warning;
        break;
      case ImportSeverity::kError:
        ++report.packaging.diagnostics_error;
        break;
      }
      report.diagnostics.push_back(std::move(diagnostic));
    }
    if (follower.success) {
      for (auto& output : follower.outputs) {
        const auto listed = std::ranges::any_of(
          report.outputs, [&output](const ImportOutputRecord& held) -> bool {
            return held.path == output.path;
          });
        if (!listed) {
          report.outputs.push_back(std::move(output));
        }
      }
      report.packaging.outputs_written
        = static_cast<uint32_t>(report.outputs.size());
      report.packaging.index_written
        = report.packaging.index_written || follower.packaging.index_written;
    }
    report.success = report.success && follower.success;
  }

  template <typename RecordT>
  auto PackRecordBytes(const RecordT& record) -> std::vector<std::byte>
  {
    const auto bytes = std::as_bytes(std::span<const RecordT, 1>(&record, 1));
    return { bytes.begin(), bytes.end() };
  }

  //! An asset a reference of the scene names.
  struct SceneReference final {
    data::AssetKey key;
    data::AssetType type = data::AssetType::kUnknown;
    //! The virtual path the written text resolves to.
    std::string resolved;
  };

  //! Resolves a reference as written in the scene file, then looks up the
  //! asset it names. Reports the refusal and returns nothing when it fails.
  auto LookupSceneReference(SceneDescriptorExecutionContext& context,
    const std::string_view written,
    const std::optional<data::AssetType> expected_type,
    std::string json_pointer) -> std::optional<SceneReference>
  {
    const auto reference
      = internal::ResolveJobReference(context.request, written);
    if (!reference.has_value()) {
      context.session.AddDiagnostic(internal::RefuseReference(
        context.request, written, reference.error(), std::move(json_pointer)));
      return std::nullopt;
    }
    const auto type_mismatch
      = [&](const data::AssetType found, const std::string& detail) -> void {
      AddDiagnostic(context.session, context.request, ImportSeverity::kError,
        std::string(import_codes::kSceneDescriptorReferenceTypeMismatch),
        "Reference type mismatch; expected "
          + std::string(data::to_string(*expected_type)) + " but found "
          + std::string(data::to_string(found)) + ": " + detail,
        std::move(json_pointer));
    };
    if (const auto it = context.index_cache.find(reference->resolved);
      it != context.index_cache.end()) {
      if (expected_type.has_value() && it->second.second != *expected_type) {
        type_mismatch(it->second.second,
          "'" + reference->written + "' resolves to " + reference->resolved);
        return std::nullopt;
      }
      return SceneReference {
        .key = it->second.first,
        .type = it->second.second,
        .resolved = reference->resolved,
      };
    }

    const auto found = internal::LookupReference(
      context.mounts, context.request, *reference, expected_type);
    if (found.has_value()) {
      context.index_cache.insert_or_assign(
        reference->resolved, std::make_pair(found->key, found->type));
      return SceneReference {
        .key = found->key,
        .type = found->type,
        .resolved = reference->resolved,
      };
    }
    const auto& refused = found.error();
    switch (refused.reason) {
    case internal::AssetReferenceRefusal::kUnmounted:
      context.session.AddDiagnostic(internal::RefuseUnmountedReference(
        context.request, *reference, std::move(json_pointer)));
      break;
    case internal::AssetReferenceRefusal::kMissing:
      AddDiagnostic(context.session, context.request, ImportSeverity::kError,
        std::string(import_codes::kSceneDescriptorReferenceMissing),
        "Reference was not found: "
          + internal::DescribeLookup(*reference, refused),
        std::move(json_pointer));
      break;
    case internal::AssetReferenceRefusal::kTypeMismatch:
      if (refused.found_type.has_value()) {
        type_mismatch(
          *refused.found_type, internal::DescribeLookup(*reference, refused));
      }
      break;
    }
    return std::nullopt;
  }

  //! A cooked descriptor looked up in the mounted sources' listings.
  struct ListedDescriptor final {
    //! Whether a mounted source lists the asset.
    bool listed = false;
    //! The descriptor bytes; empty when a listed descriptor cannot be read.
    std::optional<std::vector<std::byte>> bytes;
  };

  //! Reads the descriptor of an asset a mounted source lists, newest first.
  auto ReadListedDescriptor(const SceneDescriptorExecutionContext& context,
    const data::AssetKey& key) -> ListedDescriptor
  {
    for (const auto& mount : std::views::reverse(context.mounts)) {
      if (!mount.content || mount.content->FindAsset(key) == nullptr) {
        continue;
      }
      try {
        return ListedDescriptor {
          .listed = true,
          .bytes = mount.content->Descriptor(key),
        };
      } catch (const std::exception&) {
        return ListedDescriptor { .listed = true, .bytes = std::nullopt };
      }
    }
    return ListedDescriptor {};
  }

  auto LoadSurfaceInventories(SceneDescriptorExecutionContext& context,
    const internal::SceneSource& source) -> bool
  {
    for (size_t i = 0; i < source.renderables.size(); ++i) {
      const auto& renderable = source.renderables.at(i);
      const auto names_a_surface = std::ranges::any_of(renderable.overrides,
        [](const internal::SceneSource::Override& entry) -> bool {
          return entry.property->part_kind == data::schema::PartKind::kSurface;
        });
      if (!names_a_surface) {
        continue;
      }
      const auto& path = renderable.geometry;
      const auto geometry_pointer
        = (nlohmann::json::json_pointer {} / "renderables" / i / "geometry_ref")
            .to_string();
      const auto resolved = LookupSceneReference(
        context, path, data::AssetType::kGeometry, geometry_pointer);
      if (!resolved) {
        return false;
      }
      if (context.geometries.contains(resolved->key)) {
        continue;
      }
      // The lookup found the geometry in an index, which holds its descriptor.
      const auto listed_bytes
        = ReadListedDescriptor(context, resolved->key).bytes;
      if (!listed_bytes.has_value()) {
        AddDiagnostic(context.session, context.request, ImportSeverity::kError,
          std::string(
            import_codes::kSceneDescriptorGeometryInventoryUnavailable),
          "Cannot read geometry '" + path + "' for surface validation",
          geometry_pointer);
        return false;
      }
      try {
        serio::ReadOnlyMemoryStream stream {
          std::span<const std::byte> { *listed_bytes },
        };
        serio::Reader reader(stream);
        const LoaderContext loader_context {
          .current_asset_key = resolved->key,
          .desc_reader = &reader,
          .work_offline = true,
          .parse_only = true,
        };
        context.geometries.emplace(
          resolved->key, loaders::LoadGeometryAsset(loader_context));
      } catch (const std::exception& error) {
        AddDiagnostic(context.session, context.request, ImportSeverity::kError,
          std::string(import_codes::kSceneDescriptorGeometryInventoryInvalid),
          "Geometry '" + path + "' is invalid: " + error.what(),
          geometry_pointer);
        return false;
      }
    }
    return true;
  }

  //! What an environment record uses a texture for.
  enum class EnvironmentTextureUse : uint8_t {
    kMeteringMask,
    kCubemap,
  };

  //! Textures resolved for the scene's environment records: the scene's own
  //! texture-table entries or other sources' textures by key.
  struct EnvironmentTextureIndices final {
    data::TextureTarget metering_mask;
    data::TextureTarget fog_cubemap;
    data::TextureTarget sky_light_cubemap;
    data::TextureTarget sky_sphere_cubemap;
  };

  auto EnvironmentTextureFormatInvalidCode(const EnvironmentTextureUse use)
    -> std::string_view
  {
    return use == EnvironmentTextureUse::kCubemap
      ? import_codes::kSceneDescriptorCubemapFormatInvalid
      : import_codes::kSceneDescriptorMaskFormatInvalid;
  }

  //! Returns why `desc` cannot serve `use`, or nothing when it can.
  auto EnvironmentTextureFormatError(
    const data::pak::core::TextureResourceDesc& desc,
    const EnvironmentTextureUse use) -> std::optional<std::string_view>
  {
    const auto format = static_cast<Format>(desc.format);
    const bool known_format
      = format != Format::kUnknown && format <= Format::kMaxFormat;
    if (use == EnvironmentTextureUse::kCubemap) {
      if (!known_format
        || desc.texture_type != static_cast<uint8_t>(TextureType::kTextureCube)
        || desc.width == 0U || desc.width != desc.height || desc.depth != 1U
        || desc.array_layers != kCubeFaceCount) {
        return "Sky cubemap requires a cube texture with six square faces";
      }
      return std::nullopt;
    }
    if (!known_format
      || desc.texture_type != static_cast<uint8_t>(TextureType::kTexture2D)
      || desc.width == 0U || desc.height == 0U || desc.depth != 1U
      || desc.array_layers != 1U) {
      return "Metering mask requires a valid linear 2D color texture";
    }
    const auto& info = graphics::detail::GetFormatInfo(format);
    if (info.is_srgb || info.has_depth || info.has_stencil || !info.has_red
      || info.kind == graphics::detail::FormatKind::kInteger) {
      return "Metering mask requires a linear non-integer color format with a "
             "red channel";
    }
    return std::nullopt;
  }

  //! Resolves a texture an environment record binds. A deleted texture leaves
  //! the scene without it until fixed; other failures report an error and
  //! return nothing.
  auto ResolveEnvironmentTexture(observer_ptr<ImportSession> session,
    observer_ptr<const ImportRequest> request,
    const std::span<const internal::MountedCookedSource> mounts,
    std::string text, std::string json_pointer, const EnvironmentTextureUse use)
    -> co::Co<std::optional<data::TextureTarget>>
  {
    const auto reference
      = co_await internal::ResolveTextureReference(session, request, mounts,
        {
          .text = std::move(text),
          .json_pointer = json_pointer,
          .descriptor_invalid_code
          = import_codes::kSceneDescriptorTextureDescriptorInvalid,
          .descriptor_missing_code
          = import_codes::kSceneDescriptorTextureDescriptorMissing,
          .allow_missing = true,
        });
    if (!reference) {
      co_return std::nullopt;
    }
    if (reference->missing) {
      co_return data::TextureTarget {};
    }
    if (const auto error
      = EnvironmentTextureFormatError(reference->descriptor, use)) {
      AddDiagnostic(*session, *request, ImportSeverity::kError,
        std::string(EnvironmentTextureFormatInvalidCode(use)),
        std::string(*error), json_pointer);
      co_return std::nullopt;
    }
    co_return reference->target;
  }

  auto BuildPostProcessSystemRecord(SceneDescriptorExecutionContext& context,
    const internal::SceneSource::PostProcess& source,
    const data::ResourceReferenceIndex mask_index)
    -> std::optional<SceneEnvironmentSystem>
  {
    auto record = source.record;
    record.auto_exposure_metering_mask = mask_index;
    serio::MemoryStream stream;
    serio::Writer writer(stream);
    const auto packed = writer.ScopedAlignment(1);
    if (!serio::Store(writer, record)) {
      AddDiagnostic(context.session, context.request, ImportSeverity::kError,
        std::string(import_codes::kSceneDescriptorPostProcessInvalid),
        "Post-process values or record boundaries are invalid",
        "/environment/post_process_volume");
      return std::nullopt;
    }
    for (const auto& key : source.curve) {
      if (!writer.Write(data::pak::world::ExposureCompensationKeyRecord {
            .metered_ev = key.metered_ev,
            .compensation_ev = key.compensation_ev,
          })) {
        AddDiagnostic(context.session, context.request, ImportSeverity::kError,
          std::string(import_codes::kSceneDescriptorExposureCurveWriteFailed),
          "Could not serialize exposure compensation curve",
          "/environment/post_process_volume/auto_exposure_compensation_curve");
        return std::nullopt;
      }
    }
    const auto bytes = stream.Data();
    return SceneEnvironmentSystem {
      .system_type = static_cast<uint32_t>(
        data::pak::world::EnvironmentComponentType::kPostProcessVolume),
      .record_bytes = { bytes.begin(), bytes.end() },
    };
  }

  //! The cooked geometry `key` names, parsed for its surfaces; null when it
  //! is not cooked or cannot be parsed.
  auto ReadGeometry(const SceneDescriptorExecutionContext& context,
    const data::AssetKey& key) -> std::shared_ptr<const data::GeometryAsset>
  {
    auto bytes = ReadListedDescriptor(context, key).bytes;
    if (!bytes) {
      return nullptr;
    }
    try {
      serio::ReadOnlyMemoryStream stream(bytes.value());
      serio::Reader reader(stream);
      const LoaderContext loader_context {
        .current_asset_key = key,
        .desc_reader = &reader,
        .work_offline = true,
        .parse_only = true,
      };
      return loaders::LoadGeometryAsset(loader_context);
    } catch (const std::exception&) {
      return nullptr;
    }
  }

  using SceneMap = std::unordered_map<data::AssetKey,
    std::shared_ptr<const data::SceneAsset>>;

  //! An instance of the scene being cooked: its node, cooked key and source.
  struct CookedInstance final {
    data::AssetKey key;
    observer_ptr<internal::SceneSource::Instance> source;
  };

  //! Reads the cooked scenes reachable through `instances`. A scene not
  //! cooked yet is absent: its own cook checks it.
  auto ReadInstancedScenes(SceneDescriptorExecutionContext& context,
    std::span<const CookedInstance> instances) -> std::optional<SceneMap>
  {
    struct Pending final {
      data::AssetKey key;
      std::string_view json_pointer;
    };
    auto pending = std::vector<Pending> {};
    for (const auto& instance : instances) {
      pending.push_back(
        { .key = instance.key, .json_pointer = instance.source->json_pointer });
    }
    auto scenes = SceneMap {};
    auto visited = std::unordered_set<data::AssetKey> {};
    while (!pending.empty()) {
      const auto [key, json_pointer] = pending.back();
      pending.pop_back();
      if (!visited.insert(key).second) {
        continue;
      }
      auto listed = ReadListedDescriptor(context, key);
      if (!listed.listed) {
        continue;
      }
      if (!listed.bytes) {
        AddDiagnostic(context.session, context.request, ImportSeverity::kError,
          std::string(import_codes::kSceneDescriptorInstanceUnreadable),
          "Cannot read an instanced scene: " + data::to_string(key),
          std::string(json_pointer));
        return std::nullopt;
      }
      try {
        auto scene = std::make_shared<const data::SceneAsset>(
          key, std::move(*listed.bytes));
        for (const auto& nested :
          scene->GetComponents<data::pak::world::SceneInstanceRecord>()) {
          pending.push_back(
            { .key = nested.scene_key, .json_pointer = json_pointer });
        }
        scenes.emplace(key, std::move(scene));
      } catch (const std::exception& error) {
        AddDiagnostic(context.session, context.request, ImportSeverity::kError,
          std::string(import_codes::kSceneDescriptorInstanceInvalid),
          "An instanced scene is invalid; re-cook it: "
            + std::string(error.what()),
          std::string(json_pointer));
        return std::nullopt;
      }
    }
    return scenes;
  }

  //! The change a descriptor instance makes, as composition reads it. Only
  //! a value a node's records hold is needed: asset-sourced values are
  //! linked later and resolve by node and part alone.
  auto ToSceneChange(const internal::SceneSource::InstanceChange& source)
    -> data::SceneChange
  {
    auto record = data::pak::world::OverrideRecord {
      .override_id = source.change.property->id,
      .part_id = source.change.part_id,
      .layout_revision = source.change.layout_revision,
    };
    if (const auto* encoded
      = std::get_if<data::pak::world::OverrideValue>(&source.change.value)) {
      record.value = *encoded;
    } else if (const auto* flag = std::get_if<bool>(&source.change.value)) {
      record.value.as_bool = *flag ? 1U : 0U;
    }
    return { .path = source.path, .change = record };
  }

  //! The composed node `path` names below the instance root, if any.
  auto FindComposedNode(const data::ComposedScene& composed,
    std::span<const data::NodeId> path) -> const data::ComposedNode*
  {
    for (const auto& occurrence : composed.occurrences) {
      for (const auto& node : occurrence.nodes) {
        if (std::ranges::equal(node.path, path)) {
          return &node;
        }
      }
    }
    return nullptr;
  }

  //! Warns that the change `change` of an instance of `scene` does not
  //! resolve, for `reason`, naming its node path and property.
  auto WarnUnresolvedChange(SceneDescriptorExecutionContext& context,
    const std::string_view scene,
    const internal::SceneSource::InstanceChange& change,
    const data::UnresolvedReason reason) -> void
  {
    auto path = std::string {};
    for (const auto& id : change.path) {
      path += "/" + data::to_string(id);
    }
    const auto& property = *change.change.property;
    const auto property_name
      = std::string(property.component_kind) + std::string(property.key);
    const auto node_missing = reason == data::UnresolvedReason::kNodeMissing;
    AddDiagnostic(context.session, context.request, ImportSeverity::kWarning,
      std::string(node_missing
          ? import_codes::kSceneDescriptorInstanceOverrideNodeMissing
          : import_codes::kSceneDescriptorInstanceOverrideTargetMissing),
      node_missing
        ? "The change of '" + property_name + "' names the node path '" + path
          + "', which the instanced scene '" + std::string(scene)
          + "' does not hold; it has no effect until the node is back"
        : "The node '" + path + "' of the instanced scene '"
          + std::string(scene) + "' has no '" + property_name
          + "'; the change has no effect until the node has it",
      change.change.json_pointer);
  }

  //! Composes each instance of the scene with the cooked instanced scenes.
  /*!
   A cycle, or a change whose value its record refuses, fails the cook. A
   change that does not resolve, or names a surface its geometry does not
   declare, is a warning and left out; so is a starting camera below an
   instance root that names no camera. An instance of a scene not cooked yet
   is not checked.
  */
  auto ComposeInstances(SceneDescriptorExecutionContext& context,
    const data::AssetKey& scene_key, internal::SceneSource& source) -> bool
  {
    auto instances = std::vector<CookedInstance> {};
    for (auto& instance : source.instances) {
      const auto resolved = LookupSceneReference(context, instance.scene,
        data::AssetType::kScene, instance.json_pointer);
      if (!resolved.has_value()) {
        return false;
      }
      // Linking refuses a scene that instances itself.
      if (resolved->key != scene_key) {
        instances.push_back(
          { .key = resolved->key, .source = observer_ptr { &instance } });
      }
    }
    auto scenes = ReadInstancedScenes(context, instances);
    if (!scenes.has_value()) {
      return false;
    }
    const auto resolve =
      [&scenes](
        const data::AssetKey& key) -> std::shared_ptr<const data::SceneAsset> {
      const auto found = scenes->find(key);
      return found != scenes->end() ? found->second : nullptr;
    };
    auto geometries = std::unordered_map<data::AssetKey,
      std::shared_ptr<const data::GeometryAsset>> {};
    const auto ancestors = std::array { scene_key };
    auto valid = true;
    for (const auto& [key, instance] : instances) {
      auto changes = std::vector<data::SceneChange> {};
      changes.reserve(instance->changes.size());
      for (const auto& change : instance->changes) {
        changes.push_back(ToSceneChange(change));
      }
      const auto composed = data::ComposeInstance(
        {
          .source = key,
          .instance_root = instance->node_index,
          .changes = changes,
          .ancestors = ancestors,
        },
        resolve);
      for (const auto& issue : composed.issues) {
        if (issue.code == data::CompositionIssueCode::kSceneMissing) {
          continue;
        }
        const auto cycle = issue.code == data::CompositionIssueCode::kCycle;
        AddDiagnostic(context.session, context.request, ImportSeverity::kError,
          cycle ? std::string(import_codes::kSceneDescriptorInstanceCycle)
                : std::string(import_codes::kSceneDescriptorInstanceInvalid),
          cycle ? "An instanced scene instances a scene on its own path"
                : "An instanced scene cannot be composed: "
              + std::string(data::to_string(issue.code)),
          instance->json_pointer);
        valid = false;
      }
      if (composed.occurrences.empty()) {
        continue;
      }

      // Left out: changes that do not resolve, and surface changes whose
      // geometry does not declare the surface.
      auto kept = std::vector<internal::SceneSource::InstanceChange> {};
      for (auto&& [index, change] : std::views::enumerate(instance->changes)) {
        const auto& as_composed = changes.at(static_cast<size_t>(index));
        const auto unresolved = std::ranges::find_if(composed.unresolved,
          [&](const data::UnresolvedChange& entry) -> bool {
            const auto* record = std::get_if<data::pak::world::OverrideRecord>(
              &entry.change.change);
            const auto& own
              = std::get<data::pak::world::OverrideRecord>(as_composed.change);
            return record != nullptr && entry.change.path == as_composed.path
              && record->override_id == own.override_id
              && record->part_id == own.part_id;
          });
        if (unresolved != composed.unresolved.end()) {
          WarnUnresolvedChange(
            context, instance->scene, change, unresolved->reason);
          continue;
        }
        if (change.change.property->part_kind
          == data::schema::PartKind::kSurface) {
          const auto* node = FindComposedNode(composed, change.path);
          if (node != nullptr && node->renderable.has_value()) {
            const auto geometry_key = node->renderable->geometry_key;
            if (!geometries.contains(geometry_key)) {
              geometries.emplace(
                geometry_key, ReadGeometry(context, geometry_key));
            }
            const auto& geometry = geometries.at(geometry_key);
            if (geometry
              && geometry->FindSurface(change.change.part_id) == nullptr) {
              AddDiagnostic(context.session, context.request,
                ImportSeverity::kWarning,
                std::string(import_codes::kSceneDescriptorSurfaceInvalid),
                "The change targets a surface the geometry does not declare; "
                "it has no effect until the geometry declares the surface "
                "again",
                change.change.json_pointer);
              continue;
            }
          }
        }
        kept.push_back(std::move(change));
      }
      instance->changes = std::move(kept);

      auto& camera = source.build.starting_camera;
      if (camera.node_index == instance->node_index
        && !source.starting_camera_path.empty()) {
        const auto* node
          = FindComposedNode(composed, source.starting_camera_path);
        if (node == nullptr
          || (!node->perspective_camera.has_value()
            && !node->orthographic_camera.has_value())) {
          AddDiagnostic(context.session, context.request,
            ImportSeverity::kWarning,
            std::string(import_codes::kSceneStartingCameraUnresolved),
            "The starting camera names no camera of the instanced scene; the "
            "scene starts through its first camera",
            "/starting_camera");
          camera = { .node_index = data::pak::world::kNoStartingCamera };
          source.starting_camera_path.clear();
        }
      }
    }
    return valid;
  }

  //! Encodes the value of one override as its property's value type,
  //! resolving an asset against the mounts.
  auto LinkOverrideValue(SceneDescriptorExecutionContext& context,
    const internal::SceneSource::Override& source,
    data::pak::world::OverrideRecord& record, SceneBuild& build) -> bool
  {
    const auto& property = *source.property;
    // SceneSource read each value as its property's value type, and encoded
    // the change of every property a node's records hold.
    if (const auto* encoded
      = std::get_if<data::pak::world::OverrideValue>(&source.value)) {
      record.value = *encoded;
    } else if (const auto* flag = std::get_if<bool>(&source.value)) {
      DCHECK_F(property.type == data::schema::ValueType::kBool);
      record.value.as_bool = *flag ? 1U : 0U;
    } else if (const auto* asset
      = std::get_if<internal::SceneSource::AssetReference>(&source.value)) {
      DCHECK_F(property.type == data::schema::ValueType::kAsset);
      const auto resolved = LookupSceneReference(
        context, asset->virtual_path, property.asset_type, source.json_pointer);
      if (!resolved.has_value()) {
        return false;
      }
      record.value.as_asset = resolved->key;
    } else {
      DCHECK_F(property.type == data::schema::ValueType::kLodPolicy);
      record.value.as_record_index = data::pak::world::OverrideRecordIndex {
        static_cast<uint32_t>(build.override_lod_policies.size()),
      };
      build.override_lod_policies.push_back(
        std::get<data::pak::geometry::LodPolicyRecord>(source.value));
    }
    build.overrides.push_back(record);
    return true;
  }

  //! Links one override of a renderable of this scene. A surface the geometry
  //! no longer declares keeps the override in the descriptor and leaves it out
  //! of the cooked scene, with a warning.
  auto LinkOverride(SceneDescriptorExecutionContext& context,
    const internal::SceneSource::Renderable& renderable,
    const data::AssetKey& geometry_key,
    const internal::SceneSource::Override& source, SceneBuild& build) -> bool
  {
    const auto& property = *source.property;
    auto record = data::pak::world::OverrideRecord {
      .target = { .node_index = renderable.node_index },
      .override_id = property.id,
    };
    switch (property.part_kind) {
    case data::schema::PartKind::kNone:
      DCHECK_F(source.part_id.IsNil());
      break;
    case data::schema::PartKind::kSurface: {
      const auto& geometry = *context.geometries.at(geometry_key);
      if (geometry.FindSurface(source.part_id) == nullptr) {
        AddDiagnostic(context.session, context.request,
          ImportSeverity::kWarning,
          std::string(import_codes::kSceneDescriptorSurfaceInvalid),
          "The override targets a surface the geometry does not declare; it "
          "has no effect until the geometry declares the surface again",
          source.json_pointer);
        return true;
      }
      record.part_id = source.part_id;
      record.layout_revision = geometry.Surfaces().layout_revision;
      break;
    }
    }
    return LinkOverrideValue(context, source, record, build);
  }

  //! Links one change of a node an instance brings in. It keeps its authored
  //! surface and layout revision: the instanced scene owns the geometry.
  auto LinkInstanceChange(SceneDescriptorExecutionContext& context,
    const uint32_t instance_root,
    const internal::SceneSource::InstanceChange& change, SceneBuild& build)
    -> bool
  {
    auto record = data::pak::world::OverrideRecord {
      .target = {
        .node_index = instance_root,
        .node_path = build.node_paths.Intern(change.path),
      },
      .override_id = change.change.property->id,
      .part_id = change.change.part_id,
      .layout_revision = change.change.layout_revision,
    };
    return LinkOverrideValue(context, change.change, record, build);
  }

  auto LinkSceneDescriptor(SceneDescriptorExecutionContext& context,
    internal::SceneSource source, const EnvironmentTextureIndices& textures)
    -> std::optional<LinkedSceneDescriptor>
  {
    auto prepared = LinkedSceneDescriptor {
      .scene_name = std::move(source.name),
      .build = std::move(source.build),
      .geometry_keys = {},
      .environment_systems = {},
      .environment_references = {},
    };
    // The job placed the scene at its identity before linking it.
    const auto& scene_virtual_path = context.request.asset_virtual_path;
    if (!source.starting_camera_path.empty()) {
      prepared.build.starting_camera.node_path
        = prepared.build.node_paths.Intern(source.starting_camera_path);
    }
    prepared.build.renderables.reserve(source.renderables.size());
    prepared.geometry_keys.reserve(source.renderables.size());
    for (size_t i = 0; i < source.renderables.size(); ++i) {
      const auto& source_renderable = source.renderables.at(i);
      const auto geometry_pointer
        = (nlohmann::json::json_pointer {} / "renderables" / i / "geometry_ref")
            .to_string();
      const auto resolved_geometry
        = LookupSceneReference(context, source_renderable.geometry,
          data::AssetType::kGeometry, geometry_pointer);
      if (!resolved_geometry.has_value()) {
        return std::nullopt;
      }
      for (const auto& source_override : source_renderable.overrides) {
        if (!LinkOverride(context, source_renderable, resolved_geometry->key,
              source_override, prepared.build)) {
          return std::nullopt;
        }
      }
      auto renderable = data::pak::world::RenderableRecord {};
      renderable.node_index = source_renderable.node_index;
      renderable.geometry_key = resolved_geometry->key;
      prepared.build.renderables.push_back(renderable);
      prepared.geometry_keys.push_back(renderable.geometry_key);
    }

    const auto scene_key = data::AssetKey::FromVirtualPath(scene_virtual_path);
    prepared.build.instances.reserve(source.instances.size());
    for (auto& instance : source.instances) {
      const auto resolved = LookupSceneReference(context, instance.scene,
        data::AssetType::kScene, instance.json_pointer);
      if (!resolved.has_value()) {
        return std::nullopt;
      }
      if (resolved->key == scene_key) {
        AddDiagnostic(context.session, context.request, ImportSeverity::kError,
          std::string(import_codes::kSceneDescriptorInstanceCycle),
          "A scene cannot instance itself", std::move(instance.json_pointer));
        return std::nullopt;
      }
      for (const auto& change : instance.changes) {
        if (!LinkInstanceChange(
              context, instance.node_index, change, prepared.build)) {
          return std::nullopt;
        }
      }
      prepared.build.instances.push_back({
        .node_index = instance.node_index,
        .scene_key = resolved->key,
      });
    }
    auto starting_contexts = std::unordered_set<data::AssetKey> {};
    for (auto& starting : source.starting_input_contexts) {
      const auto resolved = LookupSceneReference(context, starting.context,
        data::AssetType::kInputMappingContext, starting.json_pointer);
      if (!resolved.has_value()) {
        return std::nullopt;
      }
      if (!starting_contexts.insert(resolved->key).second) {
        AddDiagnostic(context.session, context.request, ImportSeverity::kError,
          std::string(
            import_codes::kSceneDescriptorStartingInputContextDuplicate),
          "An input context can start only once",
          std::move(starting.json_pointer));
        return std::nullopt;
      }
      prepared.build.starting_input_contexts.push_back({
        .context_key = resolved->key,
        .priority = starting.priority,
      });
    }

    AssetReferenceBuilder references;
    const auto bind_texture = [&references](const data::TextureTarget& target)
      -> data::ResourceReferenceIndex { return references.AddTexture(target); };
    if (source.post_process.has_value()) {
      auto system = BuildPostProcessSystemRecord(
        context, *source.post_process, bind_texture(textures.metering_mask));
      if (!system.has_value()) {
        return std::nullopt;
      }
      prepared.environment_systems.push_back(std::move(*system));
    }
    if (source.background.has_value()) {
      prepared.environment_systems.push_back({
        .system_type = static_cast<uint32_t>(
          data::pak::world::EnvironmentComponentType::kBackground),
        .record_bytes = PackRecordBytes(*source.background),
      });
    }
    if (source.atmosphere.has_value()) {
      prepared.environment_systems.push_back({
        .system_type = static_cast<uint32_t>(
          data::pak::world::EnvironmentComponentType::kSkyAtmosphere),
        .record_bytes = PackRecordBytes(*source.atmosphere),
      });
    }
    if (source.fog.has_value()) {
      auto& fog = source.fog->record;
      fog.inscattering_color_cubemap = bind_texture(textures.fog_cubemap);
      prepared.environment_systems.push_back({
        .system_type = static_cast<uint32_t>(
          data::pak::world::EnvironmentComponentType::kFog),
        .record_bytes = PackRecordBytes(fog),
      });
    }
    if (source.sky_light.has_value()) {
      auto& sky = source.sky_light->record;
      sky.cubemap = bind_texture(textures.sky_light_cubemap);
      prepared.environment_systems.push_back({
        .system_type = static_cast<uint32_t>(
          data::pak::world::EnvironmentComponentType::kSkyLight),
        .record_bytes = PackRecordBytes(sky),
      });
    }
    if (source.sky_sphere.has_value()) {
      auto& sphere = source.sky_sphere->record;
      sphere.cubemap = bind_texture(textures.sky_sphere_cubemap);
      prepared.environment_systems.push_back({
        .system_type = static_cast<uint32_t>(
          data::pak::world::EnvironmentComponentType::kSkySphere),
        .record_bytes = PackRecordBytes(sphere),
      });
    }
    prepared.environment_references = std::move(references).Build();
    for (const auto& reference : source.references) {
      if (!LookupSceneReference(context, reference.virtual_path, reference.type,
            reference.json_pointer)
            .has_value()) {
        return std::nullopt;
      }
    }
    return prepared;
  }

} // namespace

auto SceneDescriptorImportJob::ExecuteAsync() -> co::Co<ImportReport>
{
  DLOG_F(INFO, "Starting scene descriptor job: job_id={} path={}", JobId(),
    Request().source_path.string());

  const auto job_start = std::chrono::steady_clock::now();
  auto telemetry = ImportTelemetry {};
  // The lambda is awaited in place and the session outlives it.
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

  EnsureCookedRoot();
  auto& session = Session();

  const auto& descriptor = Request().scene_descriptor;
  if (!descriptor.has_value()) {
    AddDiagnostic(session, Request(), ImportSeverity::kError,
      std::string(import_codes::kSceneDescriptorRequestInvalid),
      "SceneDescriptorImportJob requires request.scene_descriptor payload");
    ReportPhaseProgress(
      ImportPhase::kFailed, 1.0F, "Invalid scene descriptor request");
    co_return co_await FinalizeWithTelemetry(session);
  }

  auto diagnostics = std::vector<ImportDiagnostic> {};
  auto source = internal::SceneSource::FromDescriptor(
    descriptor->descriptor_json, Request().source_path, diagnostics);
  AddDiagnostics(session, std::move(diagnostics));
  if (!source.has_value()) {
    ReportPhaseProgress(
      ImportPhase::kFailed, 1.0F, "Scene descriptor preparation failed");
    co_return co_await FinalizeWithTelemetry(session);
  }
  auto placement
    = internal::PlaceAsset(Request(), data::kSceneDescriptorExtension);
  if (!placement.has_value()) {
    session.AddDiagnostic(std::move(placement.error()));
    ReportPhaseProgress(
      ImportPhase::kFailed, 1.0F, "Scene virtual path refused");
    co_return co_await FinalizeWithTelemetry(session);
  }

  auto context = SceneDescriptorExecutionContext {
    .session = session,
    .request = Request(),
    .mounts = {},
    .index_cache = {},
    .geometries = {},
  };
  context.mounts = internal::LoadMountedCookedSources(
    session, Request(), import_codes::kSceneDescriptorIndexLoadFailed);

  if (!CookedReader() || !LoadSurfaceInventories(context, *source)) {
    co_return co_await FinalizeWithTelemetry(session);
  }

  auto textures = EnvironmentTextureIndices {};
  // The lambda is awaited in place and its references outlive each call.
  const auto resolve_texture
    = [&](const std::optional<std::string>& path, std::string json_pointer,
        const EnvironmentTextureUse use,
        data::TextureTarget& target) -> co::Co<bool> {
    if (!path.has_value()) {
      co_return true;
    }
    const auto resolved = co_await ResolveEnvironmentTexture(
      observer_ptr { &session }, observer_ptr { &Request() }, context.mounts,
      *path, std::move(json_pointer), use);
    if (!resolved.has_value()) {
      co_return false;
    }
    target = *resolved;
    co_return true;
  };
  if (source->post_process.has_value()
    && !co_await resolve_texture(source->post_process->metering_mask,
      "/environment/post_process_volume/auto_exposure_metering_mask",
      EnvironmentTextureUse::kMeteringMask, textures.metering_mask)) {
    co_return co_await FinalizeWithTelemetry(session);
  }
  if (source->fog.has_value()
    && !co_await resolve_texture(source->fog->cubemap,
      "/environment/fog/inscattering_color_cubemap_ref",
      EnvironmentTextureUse::kCubemap, textures.fog_cubemap)) {
    co_return co_await FinalizeWithTelemetry(session);
  }
  if (source->sky_light.has_value()
    && !co_await resolve_texture(source->sky_light->cubemap,
      "/environment/sky_light/cubemap_ref", EnvironmentTextureUse::kCubemap,
      textures.sky_light_cubemap)) {
    co_return co_await FinalizeWithTelemetry(session);
  }
  if (source->sky_sphere.has_value()
    && !co_await resolve_texture(source->sky_sphere->cubemap,
      "/environment/sky_sphere/cubemap_ref", EnvironmentTextureUse::kCubemap,
      textures.sky_sphere_cubemap)) {
    co_return co_await FinalizeWithTelemetry(session);
  }
  if (!ComposeInstances(context,
        data::AssetKey::FromVirtualPath(placement->virtual_path), *source)) {
    ReportPhaseProgress(
      ImportPhase::kFailed, 1.0F, "Scene descriptor instances do not compose");
    co_return co_await FinalizeWithTelemetry(session);
  }
  auto prepared_opt
    = LinkSceneDescriptor(context, std::move(*source), textures);
  if (!prepared_opt.has_value()) {
    ReportPhaseProgress(
      ImportPhase::kFailed, 1.0F, "Scene descriptor build failed");
    co_return co_await FinalizeWithTelemetry(session);
  }
  if (session.HasErrors()) {
    ReportPhaseProgress(
      ImportPhase::kFailed, 1.0F, "Scene descriptor import failed");
    co_return co_await FinalizeWithTelemetry(session);
  }

  auto& prepared = *prepared_opt;
  auto request_for_pipeline = Request();
  request_for_pipeline.source_path = std::filesystem::path(prepared.scene_name);
  auto& pipeline = CreatePipeline<ScenePipeline>(*ThreadPool(),
    ScenePipeline::Config {
      .queue_capacity = Concurrency().scene.queue_capacity,
      .worker_count = Concurrency().scene.workers,
    });

  auto adapter
    = std::make_shared<SceneDescriptorAdapter>(std::move(prepared.build));
  auto item = ScenePipeline::WorkItem::MakeWorkItem(std::move(adapter),
    Request().source_path.string(), prepared.geometry_keys,
    prepared.environment_systems, std::move(request_for_pipeline),
    observer_ptr { &GetNamingService() }, StopToken());
  item.environment_references = std::move(prepared.environment_references);
  item.placement = std::move(*placement);

  co_await pipeline.Submit(std::move(item));
  pipeline.Close();

  auto result = co_await pipeline.Collect();
  if (result.telemetry.cook_duration.has_value()) {
    session.AddCookDuration(*result.telemetry.cook_duration);
  }
  if (result.telemetry.load_duration.has_value()) {
    session.AddLoadDuration(*result.telemetry.load_duration);
  }
  if (result.telemetry.io_duration.has_value()) {
    session.AddIoDuration(*result.telemetry.io_duration);
  }
  AddDiagnostics(session, std::move(result.diagnostics));

  if (!result.success || !result.cooked.has_value()) {
    ReportPhaseProgress(
      ImportPhase::kFailed, 1.0F, "Scene descriptor import failed");
    co_return co_await FinalizeWithTelemetry(session);
  }

  auto& cooked = *result.cooked;
  // The scene keeps the scripts its scripting sidecars gave the scene it
  // replaces, read under the scene's lock until the scene is registered, so
  // a sidecar of the cohort is not lost.
  co_await session.LockDescriptor(cooked.scene_key);
  if (!internal::KeepListedSceneScripts(session, cooked.scene_key,
        Request().source_path.string(), cooked.descriptor_bytes,
        cooked.references)) {
    ReportPhaseProgress(
      ImportPhase::kFailed, 1.0F, "Scene descriptor import failed");
    co_return co_await FinalizeWithTelemetry(session);
  }
  const auto in_flight = ImportRequest::InflightSceneContext {
    .scene_key = cooked.scene_key,
    .virtual_path = cooked.virtual_path,
    .source_path = Request().source_mount_path,
    .descriptor_relpath = cooked.descriptor_relpath,
    .descriptor_bytes = cooked.descriptor_bytes,
    .references = cooked.references,
  };
  const auto physics_followers
    = FindPhysicsFollowers(session, context.mounts, in_flight);
  // The mounts keep files of the cooked root open; the commit writes it.
  context.mounts.clear();
  const auto followers
    = co_await CookPhysicsFollowers(session, physics_followers, in_flight);

  const auto emit_start = std::chrono::steady_clock::now();
  session.AssetEmitter().Emit(cooked.scene_key, data::AssetType::kScene,
    cooked.virtual_path, cooked.descriptor_relpath, cooked.descriptor_bytes,
    std::move(cooked.references));
  session.AddEmitDuration(
    MakeDuration(emit_start, std::chrono::steady_clock::now()));

  // The scene and the sidecars that follow it end their sessions together:
  // each commit waits for the whole cohort.
  auto report = ImportReport {};
  auto follower_reports = std::vector<ImportReport>(followers.size());
  auto finalizations = std::vector<co::Co<>> {};
  finalizations.reserve(followers.size() + 1U);
  finalizations.push_back([](const auto& finalize, ImportSession& own,
                            ImportReport& out) -> co::Co<> {
    out = co_await finalize(own);
  }(FinalizeWithTelemetry, session, report));
  for (size_t index = 0; index < followers.size(); ++index) {
    finalizations.push_back(
      FinalizeInto(*followers.at(index), follower_reports.at(index)));
  }
  co_await co::AllOf(std::move(finalizations));
  for (auto& follower_report : follower_reports) {
    MergeFollowerReport(report, std::move(follower_report));
  }
  ReportPhaseProgress(
    report.success ? ImportPhase::kComplete : ImportPhase::kFailed, 1.0F,
    report.success ? "Import complete" : "Import failed");
  co_return report;
}

auto SceneDescriptorImportJob::FinalizeSession(ImportSession& session)
  -> co::Co<ImportReport>
{
  co_return co_await session.Finalize();
}

auto SceneDescriptorImportJob::CookPhysicsFollowers(ImportSession& session,
  const std::span<const internal::ScenePhysicsFollower> followers,
  const ImportRequest::InflightSceneContext& scene)
  -> co::Co<std::vector<observer_ptr<ImportSession>>>
{
  auto companions = std::vector<observer_ptr<ImportSession>> {};
  struct FollowerCook final {
    ImportRequest request;
    serio::ByteBuffer source_bytes;
  };
  auto cooks = std::vector<FollowerCook> {};
  for (const auto& follower : followers) {
    auto findings = std::vector<ImportDiagnostic> {};
    auto located = std::optional<MountedSource> {};
    if (Request().source_mounts != nullptr) {
      located = Request().source_mounts->LocateSource(
        CommittedPath {
          .text = follower.source_mount_path,
          .json_pointer = {},
        },
        findings);
    }
    if (!located.has_value()) {
      AddDiagnostics(session, std::move(findings));
      AddDiagnostic(session, Request(), ImportSeverity::kError,
        std::string(import_codes::kSceneDescriptorPhysicsSourceUnlocated),
        "The physics sidecar '" + follower.virtual_path
          + "' of this scene must be cooked again, and its source '"
          + follower.source_mount_path
          + "' is in no source mount of this import");
      continue;
    }
    auto bytes = co_await FileReader()->ReadFile(located->file);
    if (!bytes.has_value()) {
      AddDiagnostic(session, Request(), ImportSeverity::kError,
        std::string(import_codes::kSceneDescriptorPhysicsSourceReadFailed),
        "The physics sidecar '" + follower.virtual_path
          + "' of this scene must be cooked again, and its source '"
          + located->file.string()
          + "' cannot be read: " + bytes.error().message());
      continue;
    }
    auto diagnostics = std::vector<ImportDiagnostic> {};
    auto request = internal::BuildScenePhysicsFollowerRequest(
      Request(), follower, located->file, scene, diagnostics);
    AddDiagnostics(session, std::move(diagnostics));
    if (request.has_value()) {
      cooks.push_back({
        .request = std::move(*request),
        .source_bytes = std::move(*bytes),
      });
    }
  }
  if (cooks.empty() || session.HasErrors()) {
    co_return companions;
  }

  auto& pipeline = CreatePipeline<PhysicsSidecarImportPipeline>(
    PhysicsSidecarImportPipeline::Config {
      .queue_capacity = Concurrency().scene.queue_capacity,
      .worker_count = Concurrency().scene.workers,
    });
  for (auto& cook : cooks) {
    auto source_id = cook.request.source_path.string();
    auto& companion = CompanionSession(std::move(cook.request));
    companions.emplace_back(&companion);
    co_await pipeline.Submit(PhysicsSidecarImportPipeline::WorkItem {
      .source_id = std::move(source_id),
      .source_bytes = std::move(cook.source_bytes),
      .session = observer_ptr { &companion },
      .stop_token = StopToken(),
    });
    // A sidecar that failed reports on its own session, whose commit then
    // leaves the scene's refused as stale.
    const auto cooked = co_await pipeline.Collect();
    if (cooked.telemetry.cook_duration.has_value()) {
      session.AddCookDuration(*cooked.telemetry.cook_duration);
    }
  }
  pipeline.Close();
  co_return companions;
}

} // namespace oxygen::content::import::detail
