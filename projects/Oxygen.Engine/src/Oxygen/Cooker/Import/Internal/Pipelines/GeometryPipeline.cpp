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
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Content/LoaderContext.h>
#include <Oxygen/Content/Loaders/GeometryLoader.h>
#include <Oxygen/Cooker/Import/ImportCodes.h>
#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/Import/ImportReport.h>
#include <Oxygen/Cooker/Import/Internal/AssetReferenceBuilder.h>
#include <Oxygen/Cooker/Import/Internal/ImportPipeline.h>
#include <Oxygen/Cooker/Import/Internal/Pipelines/GeometryPipeline.h>
#include <Oxygen/Cooker/Import/Internal/Pipelines/MeshBuildPipeline.h>
#include <Oxygen/Core/Meta/Data/ResourceIndex.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/GeometryEncoder.h>
#include <Oxygen/Data/MeshType.h>
#include <Oxygen/Data/PakFormat.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/Serio/MemoryStream.h>
#include <Oxygen/Serio/Reader.h>

namespace oxygen::content::import {

namespace {

  [[nodiscard]] auto MakeErrorDiagnostic(std::string code, std::string message,
    std::string_view source_id, std::string_view object_path)
    -> ImportDiagnostic
  {
    return ImportDiagnostic {
      .severity = ImportSeverity::kError,
      .code = std::move(code),
      .message = std::move(message),
      .source_path = std::string(source_id),
      .object_path = std::string(object_path),
    };
  }

  //! Sets the buffer references of `mesh` to those `references` gives the
  //! buffers of `binding`.
  auto BindBuffers(data::pak::geometry::MeshDesc& mesh,
    const MeshBufferBindings& binding, AssetReferenceBuilder& references)
    -> void
  {
    const auto bind
      = [&references](
          const ResourceIndexT index) -> data::ResourceReferenceIndex {
      return index == data::pak::core::kNoResourceIndex
        ? data::kNoResourceReference
        : references.AddResource(data::ResourceKind::kBuffer, index);
    };
    if (mesh.IsProcedural()) {
      return;
    }
    if (static_cast<data::MeshType>(mesh.mesh_type)
      == data::MeshType::kSkinned) {
      auto& skinned = mesh.info.skinned;
      references.AddLogical(skinned.skeleton_asset_key);
      skinned.vertex_buffer = bind(binding.vertex_buffer);
      skinned.index_buffer = bind(binding.index_buffer);
      skinned.joint_index_buffer = bind(binding.joint_index_buffer);
      skinned.joint_weight_buffer = bind(binding.joint_weight_buffer);
      skinned.inverse_bind_buffer = bind(binding.inverse_bind_buffer);
      skinned.joint_remap_buffer = bind(binding.joint_remap_buffer);
      return;
    }
    auto& standard = mesh.info.standard;
    standard.vertex_buffer = bind(binding.vertex_buffer);
    standard.index_buffer = bind(binding.index_buffer);
  }

} // namespace

GeometryPipeline::GeometryPipeline(std::optional<Config> config)
  : config_(config.has_value() ? config.value() : Config {})
  , input_channel_(config_.queue_capacity)
  , output_channel_(config_.queue_capacity)
{
}

GeometryPipeline::~GeometryPipeline()
{
  if (started_) {
    DLOG_IF_F(
      WARNING, HasPending(), "Destroyed with {} pending items", PendingCount());
  }

  input_channel_.Close();
  output_channel_.Close();
}

auto GeometryPipeline::Start(co::Nursery& nursery) -> void
{
  DCHECK_F(!started_, "GeometryPipeline::Start() called more than once");
  started_ = true;

  const auto worker_count = std::max(1U, config_.worker_count);
  for (uint32_t i = 0; i < worker_count; ++i) {
    nursery.Start([this] -> co::Co<> { co_await Worker(); });
  }
}

auto GeometryPipeline::Submit(WorkItem item) -> co::Co<>
{
  const auto source_id = item.source_id;
  if (!co_await counters_.Send(input_channel_, std::move(item))) {
    LOG_F(
      WARNING, "GeometryPipeline::Submit after close dropped '{}'", source_id);
  }
}

auto GeometryPipeline::TrySubmit(WorkItem item) -> bool
{
  return counters_.TrySend(input_channel_, std::move(item));
}

auto GeometryPipeline::Collect() -> co::Co<WorkResult>
{
  auto maybe_result = co_await output_channel_.Receive();
  if (!maybe_result.has_value()) {
    co_return WorkResult {
      .source_id = {},
      .cooked = std::nullopt,
      .descriptor = {},
      .diagnostics = {},
      .success = false,
    };
  }

  counters_.OnCollected(maybe_result->success);

  co_return std::move(*maybe_result);
}

auto GeometryPipeline::Close() -> void { input_channel_.Close(); }

auto GeometryPipeline::HasPending() const noexcept -> bool
{
  return counters_.HasPending();
}

auto GeometryPipeline::PendingCount() const noexcept -> size_t
{
  return counters_.PendingCount();
}

auto GeometryPipeline::GetProgress() const noexcept -> PipelineProgress
{
  return counters_.Progress();
}

auto GeometryPipeline::FinalizeDescriptor(
  const std::span<const MeshBufferBindings> bindings,
  data::GeometryContent content, std::vector<ImportDiagnostic>& diagnostics)
  -> std::optional<GeometryPipeline::FinalizedDescriptor>
{
  if (bindings.size() != content.meshes.size()) {
    diagnostics.push_back(
      MakeErrorDiagnostic(std::string(import_codes::kMeshFinalizeFailed),
        "Descriptor LOD count does not match bindings", "", ""));
    return std::nullopt;
  }

  auto references = AssetReferenceBuilder {};
  for (auto&& [mesh, binding] : std::views::zip(content.meshes, bindings)) {
    BindBuffers(mesh.record, binding, references);
    for (const auto& submesh : mesh.submeshes) {
      references.AddAsset(
        submesh.record.material_asset_key, data::AssetType::kMaterial);
    }
  }
  try {
    return FinalizedDescriptor {
      .bytes = data::EncodeGeometry(content),
      .references = std::move(references).Build(),
    };
  } catch (const std::exception& error) {
    diagnostics.push_back(
      MakeErrorDiagnostic(std::string(import_codes::kMeshFinalizeFailed),
        "Failed to encode the geometry: " + std::string(error.what()), "", ""));
    return std::nullopt;
  }
}

auto GeometryPipeline::Worker() -> co::Co<>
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
    if (item.stop_token.stop_requested()) {
      co_await ReportCancelled(std::move(item));
      continue;
    }

    if (item.on_started) {
      item.on_started();
    }

    const auto cook_start = std::chrono::steady_clock::now();
    std::vector<ImportDiagnostic> diagnostics;
    auto finalized = FinalizeDescriptor(
      item.bindings, std::move(item.cooked.content), diagnostics);

    if (item.stop_token.stop_requested()) {
      co_await ReportCancelled(std::move(item));
      continue;
    }

    if (finalized && item.cooked.surface_provenance) {
      try {
        serio::ReadOnlyMemoryStream stream(finalized->bytes);
        serio::Reader reader(stream);
        const LoaderContext context {
          .current_asset_key = item.cooked.geometry_key,
          .desc_reader = &reader,
          .work_offline = true,
          .parse_only = true,
        };
        const auto geometry = loaders::LoadGeometryAsset(context);
        item.cooked.surface_provenance->inventory = geometry->Surfaces();
      } catch (const std::exception& error) {
        diagnostics.push_back(
          MakeErrorDiagnostic(std::string(import_codes::kMeshDescriptorInvalid),
            std::string("The geometry's own loader refuses its descriptor: ")
              + error.what(),
            item.source_id, ""));
      }
    }
    const bool success = finalized.has_value() && diagnostics.empty();
    WorkResult result {
      .source_id = std::move(item.source_id),
      .cooked = success
        ? std::optional<MeshBuildPipeline::CookedGeometryPayload>(
            std::move(item.cooked))
        : std::nullopt,
      .descriptor = finalized.has_value()
        ? std::move(*finalized)
        : FinalizedDescriptor {},
      .diagnostics = std::move(diagnostics),
      .telemetry = ImportWorkItemTelemetry {
        .cook_duration = MakeDuration(
          cook_start, std::chrono::steady_clock::now()),
      },
      .success = success,
    };
    if (item.on_finished) {
      item.on_finished();
    }
    co_await output_channel_.Send(std::move(result));
  }

  co_return;
}

auto GeometryPipeline::ReportCancelled(WorkItem item) -> co::Co<>
{
  WorkResult canceled {
    .source_id = std::move(item.source_id),
    .cooked = std::nullopt,
    .descriptor = {},
    .diagnostics = {},
    .success = false,
  };
  if (item.on_finished) {
    item.on_finished();
  }
  co_await output_channel_.Send(std::move(canceled));
}

} // namespace oxygen::content::import
