//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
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

#include <Oxygen/Base/Filesystem.h>
#include <Oxygen/Content/VirtualPath.h>
#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/Import/ImportRequest.h>
#include <Oxygen/Cooker/Import/Internal/ImportSession.h>
#include <Oxygen/Cooker/Import/Internal/SidecarSceneResolver.h>
#include <Oxygen/Cooker/Import/Internal/Utils/MountedCookedSources.h>
#include <Oxygen/Cooker/Import/Internal/Utils/VirtualPathResolution.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/PhysicsSceneAsset.h>
#include <Oxygen/Data/SceneAsset.h>

namespace oxygen::content::import::detail {

namespace {

  struct SceneBindingContextOutcome final {
    std::optional<ResolvedSceneState> state;
    bool failed = false;
  };

  auto AddDiagnostic(ImportSession& session, const ImportRequest& request,
    const ImportSeverity severity, std::string code, std::string message)
    -> void
  {
    session.AddDiagnostic({
      .severity = severity,
      .code = std::move(code),
      .message = std::move(message),
      .source_path = request.source_path.string(),
    });
  }

  auto BuildResolvedSceneStateFromDescriptor(ImportSession& session,
    const ImportRequest& request,
    const SidecarSceneResolverDiagnostics& diagnostics,
    const data::AssetKey scene_key, std::string scene_virtual_path,
    std::string scene_descriptor_relpath,
    std::vector<std::byte> descriptor_bytes, data::AssetReferences references)
    -> std::optional<ResolvedSceneState>
  {
    auto scene_asset = std::optional<data::SceneAsset> {};
    try {
      scene_asset.emplace(
        scene_key, std::span<const std::byte>(descriptor_bytes));
    } catch (const std::exception& ex) {
      AddDiagnostic(session, request, ImportSeverity::kError,
        std::string(diagnostics.target_scene_invalid_code),
        "Target scene descriptor failed validation: " + std::string(ex.what()));
      return std::nullopt;
    }

    auto state = ResolvedSceneState {
      .scene_key = scene_key,
      .scene_virtual_path = std::move(scene_virtual_path),
      .scene_descriptor_relpath = std::move(scene_descriptor_relpath),
      .source_scene_descriptor = std::move(descriptor_bytes),
      .references = std::move(references),
      .node_count = static_cast<uint32_t>(scene_asset->GetNodes().size()),
      .node_layout_hash = data::ComputeNodeLayoutHash(scene_asset->GetNodes()),
      .existing_scripting_components = {},
    };

    const auto existing_components_span
      = scene_asset
          ->GetComponents<data::pak::scripting::ScriptingComponentRecord>();
    state.existing_scripting_components.assign(
      existing_components_span.begin(), existing_components_span.end());

    return state;
  }

  auto ResolveSceneBindingContextFromInflightByVirtualPath(
    ImportSession& session, const ImportRequest& request,
    std::string_view target_scene_virtual_path,
    const SidecarSceneResolverDiagnostics& diagnostics)
    -> SceneBindingContextOutcome
  {
    auto matches = std::vector<const ImportRequest::InflightSceneContext*> {};
    matches.reserve(request.inflight_scene_contexts.size());
    for (const auto& candidate : request.inflight_scene_contexts) {
      if (candidate.virtual_path == target_scene_virtual_path) {
        matches.push_back(&candidate);
      }
    }

    if (matches.size() > 1U) {
      AddDiagnostic(session, request, ImportSeverity::kError,
        std::string(diagnostics.inflight_target_scene_ambiguous_code),
        "Multiple inflight scene contexts match target_scene_virtual_path");
      return SceneBindingContextOutcome {
        .state = std::nullopt,
        .failed = true,
      };
    }
    if (matches.empty()) {
      return SceneBindingContextOutcome {
        .state = std::nullopt,
        .failed = false,
      };
    }

    const auto* match = matches.front();
    if (match->descriptor_relpath.empty()) {
      AddDiagnostic(session, request, ImportSeverity::kError,
        std::string(diagnostics.target_scene_invalid_code),
        "Inflight scene context has empty descriptor_relpath");
      return SceneBindingContextOutcome {
        .state = std::nullopt,
        .failed = true,
      };
    }

    const auto state = BuildResolvedSceneStateFromDescriptor(session, request,
      diagnostics, match->scene_key, match->virtual_path,
      match->descriptor_relpath, match->descriptor_bytes, match->references);
    return SceneBindingContextOutcome {
      .state = state,
      .failed = !state.has_value(),
    };
  }

  auto ResolveSceneBindingContextFromInflightBySceneKey(ImportSession& session,
    const ImportRequest& request, const data::AssetKey& scene_key,
    const SidecarSceneResolverDiagnostics& diagnostics)
    -> SceneBindingContextOutcome
  {
    auto matches = std::vector<const ImportRequest::InflightSceneContext*> {};
    matches.reserve(request.inflight_scene_contexts.size());
    for (const auto& candidate : request.inflight_scene_contexts) {
      if (candidate.scene_key == scene_key) {
        matches.push_back(&candidate);
      }
    }

    if (matches.size() > 1U) {
      AddDiagnostic(session, request, ImportSeverity::kError,
        std::string(diagnostics.inflight_target_scene_ambiguous_code),
        "Multiple inflight scene contexts match the resolved target scene key");
      return SceneBindingContextOutcome {
        .state = std::nullopt,
        .failed = true,
      };
    }
    if (matches.empty()) {
      return SceneBindingContextOutcome {
        .state = std::nullopt,
        .failed = false,
      };
    }

    const auto* match = matches.front();
    if (match->descriptor_relpath.empty()) {
      AddDiagnostic(session, request, ImportSeverity::kError,
        std::string(diagnostics.target_scene_invalid_code),
        "Inflight scene context has empty descriptor_relpath");
      return SceneBindingContextOutcome {
        .state = std::nullopt,
        .failed = true,
      };
    }

    const auto state = BuildResolvedSceneStateFromDescriptor(session, request,
      diagnostics, match->scene_key, match->virtual_path,
      match->descriptor_relpath, match->descriptor_bytes, match->references);
    return SceneBindingContextOutcome {
      .state = state,
      .failed = !state.has_value(),
    };
  }

  //! The relpath a cooked root holds the descriptor of `virtual_path` at:
  //! its identity, below the mount.
  auto IdentityRelPath(const std::string_view virtual_path) -> std::string
  {
    auto relpath = std::string {};
    (void)internal::TryVirtualPathToRelPath(virtual_path, relpath);
    return relpath;
  }

  auto ResolveSceneBindingContextFromCookedInspection(ImportSession& session,
    const ImportRequest& request, const data::AssetKey& scene_key,
    std::span<const internal::MountedCookedSource> mounts,
    const SidecarSceneResolverDiagnostics& diagnostics)
    -> SceneBindingContextOutcome
  {
    using data::AssetType;

    for (const auto& mount : std::views::reverse(mounts)) {
      if (!mount.content.has_value()) {
        continue;
      }
      const auto* scene_asset = mount.content->FindAsset(scene_key);
      if (scene_asset == nullptr) {
        continue;
      }
      if (scene_asset->type != AssetType::kScene) {
        AddDiagnostic(session, request, ImportSeverity::kError,
          std::string(diagnostics.target_scene_not_scene_code),
          "Target scene virtual path does not reference a scene asset");
        return SceneBindingContextOutcome {
          .state = std::nullopt,
          .failed = true,
        };
      }

      auto descriptor_bytes = std::vector<std::byte> {};
      try {
        descriptor_bytes = mount.content->Descriptor(scene_key);
      } catch (const std::exception& ex) {
        AddDiagnostic(session, request, ImportSeverity::kError,
          std::string(diagnostics.target_scene_read_failed_code),
          "Failed reading target scene descriptor: " + std::string(ex.what()));
        return SceneBindingContextOutcome {
          .state = std::nullopt,
          .failed = true,
        };
      }

      const auto state = BuildResolvedSceneStateFromDescriptor(session, request,
        diagnostics, scene_asset->key, scene_asset->virtual_path,
        IdentityRelPath(scene_asset->virtual_path), std::move(descriptor_bytes),
        scene_asset->references);
      return SceneBindingContextOutcome {
        .state = state,
        .failed = !state.has_value(),
      };
    }

    return SceneBindingContextOutcome {
      .state = std::nullopt,
      .failed = false,
    };
  }

  //! The scene `scene_key` as the session's cohort would commit it to the
  //! session's cooked root: the published scene, or the one a session of the
  //! cohort patched since. Read from the storage, since the mounted index of
  //! the cooked root predates the cohort.
  auto ResolveSceneBindingContextFromCohort(ImportSession& session,
    const ImportRequest& request, const data::AssetKey& scene_key,
    const SidecarSceneResolverDiagnostics& diagnostics)
    -> SceneBindingContextOutcome
  {
    const auto asset = session.FindCohortAsset(scene_key);
    if (!asset.has_value()) {
      return SceneBindingContextOutcome {
        .state = std::nullopt,
        .failed = false,
      };
    }
    if (asset->asset_type != data::AssetType::kScene) {
      AddDiagnostic(session, request, ImportSeverity::kError,
        std::string(diagnostics.target_scene_not_scene_code),
        "Target scene virtual path does not reference a scene asset");
      return SceneBindingContextOutcome {
        .state = std::nullopt,
        .failed = true,
      };
    }
    auto descriptor_bytes = std::vector<std::byte> {};
    try {
      descriptor_bytes = session.ReadCohortDescriptor(*asset);
    } catch (const data::CookedFormatError& error) {
      AddDiagnostic(session, request, ImportSeverity::kError,
        std::string(diagnostics.target_scene_read_failed_code),
        std::string("Failed reading target scene descriptor: ") + error.what());
      return SceneBindingContextOutcome {
        .state = std::nullopt,
        .failed = true,
      };
    }

    const auto state
      = BuildResolvedSceneStateFromDescriptor(session, request, diagnostics,
        asset->key, asset->virtual_path, IdentityRelPath(asset->virtual_path),
        std::move(descriptor_bytes), asset->references);
    return SceneBindingContextOutcome {
      .state = state,
      .failed = !state.has_value(),
    };
  }

  //! Whether a cooked context root, which takes precedence over the cooked
  //! root, holds the asset `key`.
  auto HeldByContextRoot(const ImportSession& session,
    std::span<const internal::MountedCookedSource> mounts,
    const data::AssetKey& key) -> bool
  {
    const auto cooked_root = base::PathIdentityKey(session.CookedRoot());
    return std::ranges::any_of(
      mounts, [&](const internal::MountedCookedSource& mount) -> bool {
        const auto is_context_root
          = base::PathIdentityKey(mount.root) != cooked_root;
        return is_context_root && mount.content.has_value()
          && mount.content->FindAsset(key) != nullptr;
      });
  }

} // namespace

auto ReadCookedDescriptor(const internal::MountedCookedSource& mount,
  const data::AssetKey& key) -> std::optional<std::vector<std::byte>>
{
  if (!mount.content.has_value()) {
    return std::nullopt;
  }
  try {
    return mount.content->Descriptor(key);
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

auto ResolveTargetSceneState(ImportSession& session,
  const ImportRequest& request,
  const std::span<const internal::MountedCookedSource> mounts,
  const std::string_view target_scene_virtual_path,
  const SidecarSceneResolverDiagnostics& diagnostics)
  -> std::optional<ResolvedSceneState>
{
  if (const auto error
    = content::ValidateVirtualPath(target_scene_virtual_path);
    error.has_value()) {
    AddDiagnostic(session, request, ImportSeverity::kError,
      std::string(diagnostics.target_scene_virtual_path_invalid_code),
      "Target scene virtual path is invalid: "
        + std::string(target_scene_virtual_path) + " ("
        + std::string(content::to_string(*error)) + ")");
    return std::nullopt;
  }

  const auto inflight_path_outcome
    = ResolveSceneBindingContextFromInflightByVirtualPath(
      session, request, target_scene_virtual_path, diagnostics);
  if (inflight_path_outcome.state.has_value()) {
    return inflight_path_outcome.state;
  }
  if (inflight_path_outcome.failed) {
    return std::nullopt;
  }

  // A cooked context root takes precedence, and is read as it is mounted. A
  // scene of the cooked root is read as its cohort would commit it, so an
  // edit or a retirement of a session of the cohort is read with it: the
  // mounted index of the cooked root predates them.
  if (const auto scene_key
    = data::AssetKey::FromVirtualPath(target_scene_virtual_path);
    !HeldByContextRoot(session, mounts, scene_key)) {
    const auto cohort_outcome = ResolveSceneBindingContextFromCohort(
      session, request, scene_key, diagnostics);
    if (!cohort_outcome.state.has_value() && !cohort_outcome.failed) {
      AddDiagnostic(session, request, ImportSeverity::kError,
        std::string(diagnostics.target_scene_missing_code),
        "Target scene virtual path was not found: '"
          + std::string(target_scene_virtual_path)
          + "' is listed by neither the cooked root nor a cooked context "
            "root");
    }
    return cohort_outcome.state;
  }

  // The scene is the sidecar's own identity, looked up as any reference is.
  const auto identity = internal::ResolvedReference {
    .written = std::string(target_scene_virtual_path),
    .resolved = std::string(target_scene_virtual_path),
  };
  const auto found
    = internal::LookupReference(mounts, request, identity, std::nullopt);
  if (!found.has_value()) {
    AddDiagnostic(session, request, ImportSeverity::kError,
      std::string(diagnostics.target_scene_missing_code),
      "Target scene virtual path was not found: "
        + internal::DescribeLookup(identity, found.error()));
    return std::nullopt;
  }

  const auto inflight_key_outcome
    = ResolveSceneBindingContextFromInflightBySceneKey(
      session, request, found->key, diagnostics);
  if (inflight_key_outcome.state.has_value()) {
    return inflight_key_outcome.state;
  }
  if (inflight_key_outcome.failed) {
    return std::nullopt;
  }

  const auto cooked_outcome = ResolveSceneBindingContextFromCookedInspection(
    session, request, found->key, mounts, diagnostics);
  if (cooked_outcome.state.has_value()) {
    return cooked_outcome.state;
  }
  if (cooked_outcome.failed) {
    return std::nullopt;
  }

  AddDiagnostic(session, request, ImportSeverity::kError,
    std::string(diagnostics.target_scene_missing_code),
    "Resolved target scene key is not present in cooked scene context");
  return std::nullopt;
}

} // namespace oxygen::content::import::detail
