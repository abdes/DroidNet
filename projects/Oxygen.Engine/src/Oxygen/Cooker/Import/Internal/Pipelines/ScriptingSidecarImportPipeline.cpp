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
#include <cstring>
#include <exception>
#include <expected>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/LoaderContext.h>
#include <Oxygen/Content/Loaders/ScriptLoader.h>
#include <Oxygen/Content/VirtualPath.h>
#include <Oxygen/Cooker/Cooked/CookedContent.h>
#include <Oxygen/Cooker/Cooked/CookerStorage.h>
#include <Oxygen/Cooker/Import/ImportCodes.h>
#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/Import/ImportOptions.h>
#include <Oxygen/Cooker/Import/Internal/AssetReferenceBuilder.h>
#include <Oxygen/Cooker/Import/Internal/Emitters/AssetEmitter.h>
#include <Oxygen/Cooker/Import/Internal/ImportPipeline.h>
#include <Oxygen/Cooker/Import/Internal/ImportSession.h>
#include <Oxygen/Cooker/Import/Internal/LooseCookedIndexRegistry.h>
#include <Oxygen/Cooker/Import/Internal/Pipelines/ScriptingSidecarImportPipeline.h>
#include <Oxygen/Cooker/Import/Internal/SceneScripts.h>
#include <Oxygen/Cooker/Import/Internal/ScriptSource.h>
#include <Oxygen/Cooker/Import/Internal/ScriptingSidecarSource.h>
#include <Oxygen/Cooker/Import/Internal/SidecarSceneResolver.h>
#include <Oxygen/Cooker/Import/Internal/Utils/MountedCookedSources.h>
#include <Oxygen/Cooker/Import/Internal/Utils/VirtualPathResolution.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/PakFormat.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/Data/SceneComposition.h>
#include <Oxygen/Data/SceneIds.h>
#include <Oxygen/Data/Schema/Generated.SceneComponents.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Data/StableId.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/Scripting/Analysis/ScriptAnalyzer.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Serio/MemoryStream.h>
#include <Oxygen/Serio/Reader.h>

namespace oxygen::content::import {
namespace {

  namespace script = data::pak::scripting;
  namespace world = data::pak::world;
  using SidecarResolvedSceneState = detail::ResolvedSceneState;

  //! The prefix of the sidecar's codes, such as `index_load_failed`.
  const auto kScriptSidecarResolverDiagnostics
    = detail::SidecarSceneResolverDiagnostics {
        .inflight_target_scene_ambiguous_code
        = import_codes::kScriptSidecarInflightTargetSceneAmbiguous,
        .target_scene_invalid_code
        = import_codes::kScriptSidecarTargetSceneInvalid,
        .target_scene_not_scene_code
        = import_codes::kScriptSidecarTargetSceneNotScene,
        .target_scene_read_failed_code
        = import_codes::kScriptSidecarTargetSceneReadFailed,
        .target_scene_virtual_path_invalid_code
        = import_codes::kScriptSidecarTargetSceneVirtualPathInvalid,
        .target_scene_missing_code
        = import_codes::kScriptSidecarTargetSceneMissing,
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

  //! A location in the sidecar document.
  using JsonPointer = nlohmann::json::json_pointer;

  auto AddDiagnosticAtPath(ImportSession& session, const ImportRequest& request,
    const ImportSeverity severity, std::string code, std::string message,
    const JsonPointer& location) -> void
  {
    session.AddDiagnostic({
      .severity = severity,
      .code = std::move(code),
      .message = std::move(message),
      .source_path = request.source_path.string(),
      .json_pointer = location.to_string(),
    });
  }

  using SidecarParam = ScriptingSidecarParam;
  using SidecarBindingRow = ScriptingSidecarBindingRow;
  using SidecarInstanceRow = ScriptingSidecarInstanceRow;
  using SidecarDocument = ScriptingSidecarDocument;
  using internal::InstanceParamChange;
  using internal::SceneScriptData;
  using internal::SlotWithParams;

  //! Cooked scenes by key.
  using SceneMap = std::unordered_map<data::AssetKey,
    std::shared_ptr<const data::SceneAsset>>;

  //! The scenes a scene's instances bring in, as the mounted cooked roots
  //! hold them.
  struct InstancedScenes final {
    SceneMap scenes;
    //! The mounted scenes that cannot be read, with the reason.
    std::map<data::AssetKey, std::string> unreadable;
  };

  //! What a script declares of one parameter: its key and the kind of value
  //! it takes, with the asset kind of an asset parameter.
  struct ScriptDeclaration final {
    std::string key;
    script::ScriptParamType type = script::ScriptParamType::kNone;
    data::AssetType asset_type = data::AssetType::kUnknown;
  };

  //! What a scene has to know of a script.
  struct DeclaredScript final {
    std::vector<ScriptDeclaration> params;
    //! The names of its state.
    std::vector<std::string> state;
  };

  //! The declarations of a script, or why they cannot be read.
  using ScriptDeclarations = std::expected<DeclaredScript, std::string>;

  //! The declarations of each mounted script a sidecar references or a slot
  //! of an instanced scene runs. A script that is not mounted is absent.
  using ScriptDeclarationMap = std::map<data::AssetKey, ScriptDeclarations>;

  struct MountedAsset final {
    observer_ptr<const internal::MountedCookedSource> context;
    observer_ptr<const cooked::CookedAsset> entry;
  };

  //! Finds an asset in the mounted cooked roots, the last mounted one first.
  auto FindMountedAsset(
    std::span<const internal::MountedCookedSource> cooked_contexts,
    const data::AssetKey& key) -> std::optional<MountedAsset>
  {
    for (const auto& context : std::views::reverse(cooked_contexts)) {
      if (!context.content.has_value()) {
        continue;
      }
      if (const auto* asset = context.content->FindAsset(key);
        asset != nullptr) {
        return MountedAsset {
          .context = observer_ptr { &context },
          .entry = observer_ptr { asset },
        };
      }
    }
    return std::nullopt;
  }

  //! Reads the declarations of the mounted script `mounted` through the
  //! runtime's parse-only loader, which owns the descriptor's format.
  auto ReadScriptDeclarations(const MountedAsset& mounted) -> ScriptDeclarations
  {
    const auto& entry = *mounted.entry;
    if (entry.type != data::AssetType::kScript) {
      return std::unexpected("it is a "
        + std::string(data::to_string(entry.type)) + " asset, not a script");
    }
    const auto bytes
      = detail::ReadCookedDescriptor(*mounted.context, entry.key);
    if (!bytes.has_value()) {
      return std::unexpected(std::string("its descriptor cannot be read"));
    }
    auto script_asset = std::unique_ptr<data::ScriptAsset> {};
    try {
      serio::ReadOnlyMemoryStream stream(*bytes);
      serio::Reader reader(stream);
      script_asset = loaders::LoadScriptAsset(LoaderContext {
        .current_asset_key = entry.key,
        .desc_reader = &reader,
        .asset_references = observer_ptr { &entry.references },
        .work_offline = true,
        .parse_only = true,
      });
    } catch (const std::exception& error) {
      return std::unexpected(std::string(error.what()));
    }

    auto declared = DeclaredScript {};
    for (const auto& name :
      script_asset->Declarations().state | std::views::keys) {
      declared.state.push_back(name);
    }
    for (const auto& [key, value] : script_asset->Parameters()) {
      // The record a declaration is cooked as names the kind of its value.
      auto strings = data::DescriptorStringsBuilder {};
      const auto record
        = data::MakeScriptParamRecord(key, value.get(), strings);
      if (!record.has_value()) {
        return std::unexpected(
          "its parameter '" + std::string(key) + "' has no cooked form");
      }
      const auto is_asset = record->type == script::ScriptParamType::kAsset;
      declared.params.push_back(ScriptDeclaration {
        .key = std::string(key),
        .type = record->type,
        .asset_type = is_asset ? record->value.as_asset.asset_type
                               : data::AssetType::kUnknown,
      });
    }
    return declared;
  }

  //! Adds the declarations of the script `key`, or why they cannot be read,
  //! unless the script is not mounted or already added.
  auto AddScriptDeclarations(
    std::span<const internal::MountedCookedSource> cooked_contexts,
    const data::AssetKey& key, ScriptDeclarationMap& declarations) -> void
  {
    if (declarations.contains(key)) {
      return;
    }
    if (const auto mounted = FindMountedAsset(cooked_contexts, key)) {
      declarations.emplace(key, ReadScriptDeclarations(*mounted));
    }
  }

  //! The declarations of every script the sidecar's rows bind. A row whose
  //! script does not resolve adds nothing; the scene builder reports it.
  auto CollectScriptDeclarations(const ImportRequest& request,
    std::span<const internal::MountedCookedSource> cooked_contexts,
    const SidecarDocument& parsed) -> ScriptDeclarationMap
  {
    auto declarations = ScriptDeclarationMap {};
    for (const auto& row : parsed.rows) {
      const auto reference
        = internal::ResolveJobReference(request, row.script_virtual_path);
      if (!reference.has_value()) {
        continue;
      }
      const auto found = internal::LookupReference(
        cooked_contexts, request, *reference, data::AssetType::kScript);
      if (found.has_value()) {
        AddScriptDeclarations(cooked_contexts, found->key, declarations);
      }
    }
    return declarations;
  }

  //! The cooked scenes reachable through `scene`'s instances. A scene that is
  //! not mounted is absent, and changes below it are checked when the scene
  //! is instantiated; a mounted scene that cannot be read is listed with the
  //! reason.
  auto ReadInstancedScenes(
    std::span<const internal::MountedCookedSource> cooked_contexts,
    const data::SceneAsset& scene) -> InstancedScenes
  {
    auto instanced_scenes = InstancedScenes {};
    auto& scenes = instanced_scenes.scenes;
    auto pending = std::vector<data::AssetKey> {};
    for (const auto& record :
      scene.GetComponents<world::SceneInstanceRecord>()) {
      pending.push_back(record.scene_key);
    }
    auto visited = std::unordered_set<data::AssetKey> { scene.GetAssetKey() };
    while (!pending.empty()) {
      const auto key = pending.back();
      pending.pop_back();
      if (!visited.insert(key).second) {
        continue;
      }
      const auto mounted = FindMountedAsset(cooked_contexts, key);
      if (!mounted) {
        continue;
      }
      auto& unreadable = instanced_scenes.unreadable;
      if (mounted->entry->type != data::AssetType::kScene) {
        unreadable.emplace(key,
          "it is a " + std::string(data::to_string(mounted->entry->type))
            + " asset, not a scene");
        continue;
      }
      auto read = detail::ReadCookedDescriptor(*mounted->context, key);
      if (!read.has_value()) {
        unreadable.emplace(key, "its descriptor cannot be read");
        continue;
      }
      try {
        auto instanced
          = std::make_shared<const data::SceneAsset>(key, std::move(*read));
        for (const auto& record :
          instanced->GetComponents<world::SceneInstanceRecord>()) {
          pending.push_back(record.scene_key);
        }
        scenes.emplace(key, std::move(instanced));
      } catch (const std::exception& error) {
        unreadable.emplace(key, error.what());
      }
    }
    return instanced_scenes;
  }

  //! Adds the declarations of the scripts the slots of `instanced` run. A
  //! script that is not mounted is left out; a change that reaches its slot
  //! is reported then.
  auto AddInstancedScriptDeclarations(
    std::span<const internal::MountedCookedSource> cooked_contexts,
    const SceneMap& instanced, ScriptDeclarationMap& declarations) -> void
  {
    for (const auto& scene : instanced | std::views::values) {
      for (const auto& component :
        scene->GetComponents<script::ScriptingComponentRecord>()) {
        for (const auto& slot : scene->ReadScriptSlots(
               component.slot_start_index, component.slot_count)) {
          AddScriptDeclarations(
            cooked_contexts, slot.script_asset_key, declarations);
        }
      }
    }
  }

  class SceneScriptBuilder final {
  public:
    SceneScriptBuilder(ImportSession& session, const ImportRequest& request,
      const SidecarDocument& parsed, const uint32_t node_count,
      std::span<const internal::MountedCookedSource> cooked_contexts,
      const data::SceneAsset& scene, const ScriptDeclarationMap& declarations,
      const InstancedScenes& instanced)
      : session_(&session)
      , request_(&request)
      , parsed_(&parsed)
      , node_count_(node_count)
      , cooked_contexts_(cooked_contexts)
      , scene_(&scene)
      , declarations_(&declarations)
      , instanced_(&instanced)
    {
    }

    auto Build() -> std::optional<SceneScriptData>
    {
      using data::pak::core::OffsetT;

      auto merged_bindings = internal::ReadSceneScriptBindings(*scene_);

      auto incoming_bindings
        = std::map<uint32_t, std::vector<SlotWithParams>> {};
      auto scripts_of_nodes
        = std::map<uint32_t, std::vector<scripting::ScriptOfNode>> {};
      for (const auto& row : parsed_->rows) {
        const auto location = JsonPointer {} / "bindings" / row.source_index;
        if (row.node_index >= node_count_) {
          AddDiagnosticAtPath(*session_, *request_, ImportSeverity::kError,
            std::string(import_codes::kScriptSidecarNodeRefUnresolved),
            "Node index is out of bounds for target scene",
            location / "node_index");
          continue;
        }

        const auto script_reference
          = internal::ResolveJobReference(*request_, row.script_virtual_path);
        if (!script_reference.has_value()) {
          session_->AddDiagnostic(internal::RefuseReference(*request_,
            row.script_virtual_path, script_reference.error(),
            (location / "script_virtual_path").to_string()));
          continue;
        }
        const auto found = internal::LookupReference(cooked_contexts_,
          *request_, *script_reference, data::AssetType::kScript);
        if (!found.has_value()) {
          ReportRefusedReference(*script_reference, found.error(),
            {
              .subject = "The script",
              .missing = import_codes::kScriptSidecarScriptRefUnresolved,
              .type_mismatch
              = import_codes::kScriptSidecarScriptRefNotScriptAsset,
            },
            location / "script_virtual_path");
          continue;
        }
        const auto resolved_script_key = found->key;

        const auto* declared = ReadableDeclarations(resolved_script_key,
          row.script_virtual_path, location / "script_virtual_path");
        if (declared == nullptr) {
          continue;
        }
        auto params = ValidateOverrides(row, location, declared->params);
        if (!params) {
          continue;
        }
        scripts_of_nodes[row.node_index].push_back({
          .name = row.script_virtual_path,
          .state = { declared->state.begin(), declared->state.end() },
        });

        auto payload = SlotWithParams {};
        payload.slot.slot_id = row.slot_id;
        payload.slot.script_asset_key = resolved_script_key;
        payload.slot.params_array_offset = 0;
        payload.slot.params_count = 0;
        payload.slot.execution_order = row.execution_order;
        payload.slot.flags = script::ScriptSlotFlags::kNone;
        payload.params = std::move(*params);
        incoming_bindings[row.node_index].push_back(std::move(payload));
      }
      CheckScriptsOfNodes(scripts_of_nodes);

      if (session_->HasErrors()) {
        return std::nullopt;
      }

      for (auto& [node_index, slots] : incoming_bindings) {
        std::ranges::sort(slots, {},
          [](const SlotWithParams& slot) -> auto { return slot.slot.slot_id; });
        merged_bindings.insert_or_assign(node_index, std::move(slots));
      }

      auto changes = BuildInstanceChanges();
      if (!changes) {
        return std::nullopt;
      }
      auto serialized = internal::SerializeSceneScriptBindings(merged_bindings);
      if (!serialized.has_value()) {
        AddDiagnostic(*session_, *request_, ImportSeverity::kError,
          std::string(serialized.error().code),
          std::move(serialized.error().message));
        return std::nullopt;
      }
      serialized->instance_changes = std::move(*changes);
      return std::move(*serialized);
    }

  private:
    //! Reports the scripts that cannot be on one node together.
    auto CheckScriptsOfNodes(
      const std::map<uint32_t, std::vector<scripting::ScriptOfNode>>& nodes)
      -> void
    {
      const auto analyzer = scripting::ScriptAnalyzer {};
      for (const auto& [node_index, scripts] : nodes) {
        for (const auto& found : analyzer.AnalyzeNode(scripts)) {
          AddDiagnosticAtPath(*session_, *request_,
            ToImportSeverity(found.severity),
            std::string(import_codes::kScriptCodePrefix)
              + scripting::to_string(found.code),
            "Node " + std::to_string(node_index) + ": " + found.message,
            JsonPointer {} / "bindings");
        }
      }
    }

    [[nodiscard]] auto IsInstanceRoot(const uint32_t node_index) const -> bool
    {
      return scene_->FindComponent<world::SceneInstanceRecord>(node_index)
        != nullptr;
    }

    //! Checks a node value: an index of the scene, and with a path, an
    //! instance root.
    auto CheckNodeValue(const SidecarParam& param, const std::string& key,
      const JsonPointer& value_location) -> bool
    {
      const auto node_index = param.record.value.as_node.node_index;
      if (node_index >= node_count_) {
        AddDiagnosticAtPath(*session_, *request_, ImportSeverity::kError,
          std::string(import_codes::kScriptSidecarParamNodeOutOfRange),
          "Node index " + std::to_string(node_index) + " of parameter '" + key
            + "' is out of bounds for target scene",
          value_location);
        return false;
      }
      if (!param.node_path.empty() && !IsInstanceRoot(node_index)) {
        AddDiagnosticAtPath(*session_, *request_, ImportSeverity::kError,
          std::string(import_codes::kScriptSidecarInstanceRootInvalid),
          "Parameter '" + key
            + "' names a node path below a node that instances no scene",
          value_location);
        return false;
      }
      return true;
    }

    //! The scene's changes of instanced nodes' script parameters: those of
    //! the instance roots the sidecar names are replaced by its rows. A
    //! change that does not resolve is left out with a warning; values are
    //! checked against the slot's script when the scene is instantiated.
    auto BuildInstanceChanges()
      -> std::optional<std::vector<InstanceParamChange>>
    {
      auto changes = std::vector<InstanceParamChange> {};
      auto roots = std::set<uint32_t> {};
      for (const auto& row : parsed_->instance_rows) {
        roots.insert(row.node_index);
      }
      for (auto& change : internal::ReadSceneInstanceChanges(*scene_)) {
        if (!roots.contains(change.node_index)) {
          changes.push_back(std::move(change));
        }
      }
      auto valid = true;
      for (const auto& row : parsed_->instance_rows) {
        const auto location
          = JsonPointer {} / "instance_bindings" / row.source_index;
        if (row.node_index >= node_count_ || !IsInstanceRoot(row.node_index)) {
          AddDiagnosticAtPath(*session_, *request_, ImportSeverity::kError,
            std::string(import_codes::kScriptSidecarInstanceRootInvalid),
            "The row's node is not an instance root of the target scene",
            location / "node_index");
          valid = false;
          continue;
        }
        for (size_t j = 0; j < row.params.size(); ++j) {
          auto param = row.params.at(j);
          const auto value_location = location / "params" / j / "value";
          if (param.record.type == script::ScriptParamType::kAsset) {
            const auto asset = ResolveAssetParam(
              param, param.key, data::AssetType::kUnknown, value_location);
            if (!asset) {
              valid = false;
              continue;
            }
            param.record.value.as_asset = *asset;
          } else if (param.record.type == script::ScriptParamType::kNode
            && !CheckNodeValue(param, param.key, value_location)) {
            valid = false;
            continue;
          }
          changes.push_back({
            .node_index = row.node_index,
            .node_path = row.node_path,
            .slot_id = row.slot_id,
            .param = std::move(param),
            .json_pointer = (location / "params" / j).to_string(),
          });
        }
      }
      if (!valid) {
        return std::nullopt;
      }
      if (!CheckInstanceChanges(changes)) {
        return std::nullopt;
      }
      std::ranges::sort(changes, {}, [](const InstanceParamChange& change) {
        return std::tie(change.node_index, change.node_path, change.slot_id,
          change.param.key);
      });
      return changes;
    }

    //! Composes each change with the cooked instanced scenes: a change naming
    //! no node, or a slot the node does not have, is a warning and left out;
    //! one that changes the kind of the slot's value, or that the slot's
    //! script does not declare as it sets it, is an error. A change whose
    //! slot's script is not mounted is a warning and kept.
    /*!
     @return Whether no change is an error.
    */
    auto CheckInstanceChanges(std::vector<InstanceParamChange>& changes) -> bool
    {
      const auto resolve = [this](const data::AssetKey& key)
        -> std::shared_ptr<const data::SceneAsset> {
        const auto found = instanced_->scenes.find(key);
        return found != instanced_->scenes.end() ? found->second : nullptr;
      };
      const auto ancestors = std::array { scene_->GetAssetKey() };
      auto valid = true;
      auto unresolved = std::vector<const InstanceParamChange*> {};
      for (const auto& change : changes) {
        const auto location = change.json_pointer.empty()
          ? JsonPointer {} / "instance_bindings"
          : JsonPointer { change.json_pointer };
        // Each change is composed on its own, so that what composition finds
        // is this change's, and the slot it applies to is known.
        auto value = ParamValue(change.param);
        // Parsed and cooked parameters both carry a value type.
        DCHECK_F(value.has_value());
        const auto* instance
          = scene_->FindComponent<world::SceneInstanceRecord>(
            change.node_index);
        const auto scene_change = data::SceneChange {
          .path = change.node_path,
          .change = data::ParameterChange {
            .slot_id = change.slot_id,
            .key = change.param.key,
            .value = std::move(value).value_or(data::ScriptParam {}),
          },
        };
        const auto composed = data::ComposeInstance(
          {
            .source = instance->scene_key,
            .instance_root = change.node_index,
            .changes = std::span(&scene_change, 1U),
            .ancestors = ancestors,
          },
          resolve);
        const auto changes_kind = std::ranges::contains(composed.issues,
          data::CompositionIssueCode::kChangeInvalid,
          &data::CompositionIssue::code);
        if (changes_kind) {
          AddDiagnosticAtPath(*session_, *request_, ImportSeverity::kError,
            std::string(import_codes::kScriptSidecarInstanceOverrideInvalid),
            "The value has another kind than the slot's value of the "
            "parameter",
            location);
          valid = false;
          continue;
        }
        if (!composed.unresolved.empty()) {
          AddDiagnosticAtPath(*session_, *request_, ImportSeverity::kWarning,
            std::string(import_codes::kScriptSidecarInstanceOverrideUnresolved),
            "The change names no node of the instanced scene, or a slot that "
            "node does not have; it has no effect until it resolves",
            location);
          unresolved.push_back(&change);
          continue;
        }
        const auto* slot = AppliedSlot(composed, change);
        if (slot == nullptr) {
          // Composition stopped at an instanced scene before the change's
          // slot.
          if (!ReportUncomposedChange(composed, location)) {
            valid = false;
          }
          continue;
        }
        const auto script_name = data::to_string(slot->script);
        if (!declarations_->contains(slot->script)) {
          AddDiagnosticAtPath(*session_, *request_, ImportSeverity::kWarning,
            std::string(import_codes::kScriptSidecarInstanceScriptUnavailable),
            "The script " + script_name
              + " of the slot the change reaches is not in the mounted cooked "
                "content; the change is checked when the scene is "
                "instantiated",
            location);
          continue;
        }
        const auto* declared
          = ReadableDeclarations(slot->script, script_name, location);
        if (declared == nullptr
          || !CheckInstanceDeclaration(
            change.param, declared->params, script_name, location)) {
          valid = false;
        }
      }
      std::erase_if(changes, [&](const InstanceParamChange& change) -> bool {
        return std::ranges::contains(unresolved, &change);
      });
      return valid;
    }

    //! The value of a parsed parameter, as composition reads it: a string
    //! value's text is kept in a table of its own, and a node value's path
    //! does not take part.
    static auto ParamValue(const SidecarParam& param)
      -> std::optional<data::ScriptParam>
    {
      auto strings = data::DescriptorStringsBuilder {};
      auto record = param.record;
      if (record.type == script::ScriptParamType::kString) {
        record.value.as_string_offset = strings.Add(param.string_value);
      }
      return data::ToScriptParam(record, strings.Build());
    }

    //! The declaration of `param` among the declarations of `script_name`, or
    //! null after reporting an undeclared key or a value of another type at
    //! `param_location`.
    auto FindDeclaration(const SidecarParam& param,
      std::span<const ScriptDeclaration> declared,
      const std::string& script_name, const JsonPointer& param_location)
      -> const ScriptDeclaration*
    {
      const auto& key = param.key;
      const auto declaration
        = std::ranges::find(declared, key, &ScriptDeclaration::key);
      if (declaration == declared.end()) {
        AddDiagnosticAtPath(*session_, *request_, ImportSeverity::kError,
          std::string(import_codes::kScriptSidecarParamUndeclared),
          "Script '" + script_name + "' declares no parameter '" + key + "'",
          param_location / "key");
        return nullptr;
      }
      if (declaration->type != param.record.type) {
        AddDiagnosticAtPath(*session_, *request_, ImportSeverity::kError,
          std::string(import_codes::kScriptSidecarParamTypeMismatch),
          "Parameter '" + key + "' is declared "
            + std::string(script::to_string(declaration->type))
            + " but the override is "
            + std::string(script::to_string(param.record.type)),
          param_location / "type");
        return nullptr;
      }
      return &*declaration;
    }

    //! Checks a change of an instanced slot's parameter against the
    //! declarations of the slot's script, as an override of the slot itself
    //! is checked; reports every violation at `param_location`.
    auto CheckInstanceDeclaration(const SidecarParam& param,
      std::span<const ScriptDeclaration> declared,
      const std::string& script_name, const JsonPointer& param_location) -> bool
    {
      const auto* declaration
        = FindDeclaration(param, declared, script_name, param_location);
      if (declaration == nullptr) {
        return false;
      }
      // Only an asset value holds an asset kind; the declaration's type
      // matches the change's.
      if (param.record.type != script::ScriptParamType::kAsset) {
        return true;
      }
      const auto declared_type = declaration->asset_type;
      const auto changed_type = param.record.value.as_asset.asset_type;
      const auto other_asset_type = declared_type != data::AssetType::kUnknown
        && changed_type != declared_type;
      if (other_asset_type) {
        AddDiagnosticAtPath(*session_, *request_, ImportSeverity::kError,
          std::string(import_codes::kScriptSidecarParamAssetKindMismatch),
          "Parameter '" + param.key + "' expects a "
            + std::string(data::to_string(declared_type))
            + " asset but the change's asset is a "
            + std::string(data::to_string(changed_type)),
          param_location / "value");
        return false;
      }
      return true;
    }

    //! The declarations of the mounted script `script`, or null after
    //! reporting at `location` why they cannot be read.
    auto ReadableDeclarations(const data::AssetKey& script,
      const std::string& script_name, const JsonPointer& location)
      -> const DeclaredScript*
    {
      const auto declared = declarations_->find(script);
      CHECK_F(declared != declarations_->end(),
        "the builder checks only against mounted scripts, whose declarations "
        "are collected");
      if (declared->second.has_value()) {
        return &*declared->second;
      }
      AddDiagnosticAtPath(*session_, *request_, ImportSeverity::kError,
        std::string(import_codes::kScriptSidecarScriptDeclarationsUnreadable),
        "The declarations of script '" + script_name + "' cannot be read: "
          + declared->second.error() + "; recook the script",
        location);
      return nullptr;
    }

    //! Reports a change composition stopped short of, at an instanced scene
    //! that is not mounted, cannot be read, or instances its own ancestors.
    //! Returns false for the last two, which no instantiation can compose.
    auto ReportUncomposedChange(
      const data::ComposedScene& composed, const JsonPointer& location) -> bool
    {
      const auto issue_of = [&composed](const data::CompositionIssueCode code)
        -> const data::CompositionIssue* {
        const auto found = std::ranges::find(
          composed.issues, code, &data::CompositionIssue::code);
        return found != composed.issues.end() ? &*found : nullptr;
      };
      if (const auto* cycle = issue_of(data::CompositionIssueCode::kCycle)) {
        AddDiagnosticAtPath(*session_, *request_, ImportSeverity::kError,
          std::string(import_codes::kSceneDescriptorInstanceCycle),
          "The change goes through scene " + data::to_string(cycle->scene)
            + ", which instances a scene that instances it",
          location);
        return false;
      }
      auto unmounted = std::string {};
      for (const auto& issue : composed.issues) {
        if (issue.code != data::CompositionIssueCode::kSceneMissing) {
          continue;
        }
        const auto unreadable = instanced_->unreadable.find(issue.scene);
        if (unreadable != instanced_->unreadable.end()) {
          AddDiagnosticAtPath(*session_, *request_, ImportSeverity::kError,
            std::string(import_codes::kSceneDescriptorInstanceUnreadable),
            "The instanced scene " + data::to_string(issue.scene)
              + " cannot be read: " + unreadable->second,
            location);
          return false;
        }
        unmounted
          += (unmounted.empty() ? "" : ", ") + data::to_string(issue.scene);
      }
      CHECK_F(!unmounted.empty(),
        "composition stops before a change's slot only at a missing scene or "
        "a cycle");
      AddDiagnosticAtPath(*session_, *request_, ImportSeverity::kWarning,
        std::string(import_codes::kScriptSidecarInstanceSceneUnavailable),
        "The change goes through an instanced scene that is not in the mounted "
        "cooked content ("
          + unmounted
          + "); the change is checked when the scene is instantiated",
        location);
      return true;
    }

    //! The slot a change composed on its own applied to, or null when it did
    //! not apply.
    static auto AppliedSlot(const data::ComposedScene& composed,
      const InstanceParamChange& change) -> const data::ComposedSlot*
    {
      for (const auto& occurrence : composed.occurrences) {
        for (const auto& slot : occurrence.slots) {
          const auto applied = slot.slot_id == change.slot_id
            && std::ranges::any_of(slot.parameters,
              [&change](const data::ComposedParameter& parameter) -> bool {
                return parameter.key == change.param.key
                  && parameter.supplier == data::kRequester;
              });
          if (applied) {
            return &slot;
          }
        }
      }
      return nullptr;
    }

    //! Checks each override of `row` against the script's declarations and
    //! resolves asset values; reports every violation at its JSON path.
    auto ValidateOverrides(const SidecarBindingRow& row,
      const JsonPointer& location, std::span<const ScriptDeclaration> declared)
      -> std::optional<std::vector<SidecarParam>>
    {
      auto records = std::vector<SidecarParam> {};
      auto valid = true;
      for (size_t j = 0; j < row.params.size(); ++j) {
        const auto& param = row.params.at(j);
        const auto param_location = location / "params" / j;
        const auto& key = param.key;
        const auto* declaration = FindDeclaration(
          param, declared, row.script_virtual_path, param_location);
        if (declaration == nullptr) {
          valid = false;
          continue;
        }

        auto resolved = param;
        auto& record = resolved.record;
        if (record.type == script::ScriptParamType::kAsset) {
          const auto asset = ResolveAssetParam(
            param, key, declaration->asset_type, param_location / "value");
          if (!asset) {
            valid = false;
            continue;
          }
          record.value.as_asset = *asset;
        } else if (record.type == script::ScriptParamType::kNode
          && !CheckNodeValue(resolved, key, param_location / "value")) {
          valid = false;
          continue;
        }
        records.push_back(std::move(resolved));
      }
      if (!valid) {
        return std::nullopt;
      }
      return records;
    }

    auto ResolveAssetParam(const SidecarParam& param, const std::string& key,
      const data::AssetType declared_type, const JsonPointer& value_location)
      -> std::optional<script::ScriptAssetParamValue>
    {
      const auto reference
        = internal::ResolveJobReference(*request_, param.asset_virtual_path);
      if (!reference.has_value()) {
        session_->AddDiagnostic(
          internal::RefuseReference(*request_, param.asset_virtual_path,
            reference.error(), value_location.to_string()));
        return std::nullopt;
      }
      const auto expected = declared_type == data::AssetType::kUnknown
        ? std::nullopt
        : std::optional { declared_type };
      const auto found = internal::LookupReference(
        cooked_contexts_, *request_, *reference, expected);
      if (!found.has_value()) {
        ReportRefusedReference(*reference, found.error(),
          {
            .subject = "The asset of parameter '" + key + "'",
            .missing = import_codes::kScriptSidecarParamAssetUnresolved,
            .type_mismatch = import_codes::kScriptSidecarParamAssetKindMismatch,
          },
          value_location);
        return std::nullopt;
      }
      return script::ScriptAssetParamValue {
        .key = found->key,
        .asset_type = found->type,
      };
    }

    //! What a refused reference names, and the codes its refusals take
    //! besides `import.reference_unmounted`.
    struct RefusedReference final {
      //! How the message names the reference, such as `The script`.
      std::string subject;
      std::string_view missing;
      std::string_view type_mismatch;
    };

    //! Reports a reference `LookupReference` refused, with what it looked
    //! for.
    auto ReportRefusedReference(const internal::ResolvedReference& reference,
      const internal::AssetReferenceRefused& refused,
      const RefusedReference& report, const JsonPointer& location) const -> void
    {
      switch (refused.reason) {
      case internal::AssetReferenceRefusal::kUnmounted:
        session_->AddDiagnostic(internal::RefuseUnmountedReference(
          *request_, reference, location.to_string()));
        return;
      case internal::AssetReferenceRefusal::kMissing:
        AddDiagnosticAtPath(*session_, *request_, ImportSeverity::kError,
          std::string(report.missing),
          report.subject
            + " was not found: " + internal::DescribeLookup(reference, refused),
          location);
        return;
      case internal::AssetReferenceRefusal::kTypeMismatch:
        AddDiagnosticAtPath(*session_, *request_, ImportSeverity::kError,
          std::string(report.type_mismatch),
          report.subject + " is a "
            + std::string(data::to_string(
              refused.found_type.value_or(data::AssetType::kUnknown)))
            + " asset of the wrong type: "
            + internal::DescribeLookup(reference, refused),
          location);
        return;
      }
    }

    observer_ptr<ImportSession> session_;
    observer_ptr<const ImportRequest> request_;
    observer_ptr<const SidecarDocument> parsed_;
    uint32_t node_count_ = 0;
    std::span<const internal::MountedCookedSource> cooked_contexts_;
    observer_ptr<const data::SceneAsset> scene_;
    observer_ptr<const ScriptDeclarationMap> declarations_;
    observer_ptr<const InstancedScenes> instanced_;
  };

  auto BuildPatchedSceneDescriptor(ImportSession& session,
    const ImportRequest& request, const data::SceneAsset& scene,
    const SceneScriptData& scripts) -> std::optional<std::vector<std::byte>>
  {
    auto patched = internal::PatchSceneScripts(scene, scripts);
    if (!patched.has_value()) {
      AddDiagnostic(session, request, ImportSeverity::kError,
        std::string(import_codes::kScriptSidecarScenePatchFailed),
        std::move(patched.error()));
      return std::nullopt;
    }
    return std::move(*patched);
  }

  //! Asset keys the scene's previous script slots contributed, other than
  //! keys its own components also use.
  auto CollectScriptOnlyParamKeys(const data::SceneAsset& scene)
    -> std::set<data::AssetKey>
  {
    auto component_keys = std::set<data::AssetKey> {};
    for (const auto& renderable :
      scene.GetComponents<world::RenderableRecord>()) {
      component_keys.insert(renderable.geometry_key);
    }
    for (const auto& record : scene.GetComponents<world::OverrideRecord>()) {
      const auto* property
        = data::schema::FindOverrideProperty(record.override_id);
      // The scene validated every override against the schema when it loaded.
      DCHECK_NOTNULL_F(property);
      if (property->type == data::schema::ValueType::kAsset) {
        component_keys.insert(record.value.as_asset);
      }
    }
    for (const auto& instance :
      scene.GetComponents<world::SceneInstanceRecord>()) {
      component_keys.insert(instance.scene_key);
    }
    for (const auto& context :
      scene.GetComponents<world::StartingInputContextRecord>()) {
      component_keys.insert(context.context_key);
    }

    auto keys = std::set<data::AssetKey> {};
    for (const auto& change : internal::ReadSceneInstanceChanges(scene)) {
      if (change.param.record.type == script::ScriptParamType::kAsset
        && !component_keys.contains(change.param.record.value.as_asset.key)) {
        keys.insert(change.param.record.value.as_asset.key);
      }
    }
    for (const auto& slots :
      internal::ReadSceneScriptBindings(scene) | std::views::values) {
      for (const auto& slot : slots) {
        for (const auto& param : slot.params) {
          if (param.record.type == script::ScriptParamType::kAsset
            && !component_keys.contains(param.record.value.as_asset.key)) {
            keys.insert(param.record.value.as_asset.key);
          }
        }
      }
    }
    return keys;
  }

  auto EmitPatchedScene(ImportSession& session, const ImportRequest& request,
    const SidecarResolvedSceneState& scene_state, const data::SceneAsset& scene,
    std::span<const std::byte> patched_scene_bytes,
    const SceneScriptData& scripts) -> co::Co<bool>
  {
    using data::AssetType;

    try {
      const auto previous_param_keys = CollectScriptOnlyParamKeys(scene);
      // Script keys are derived again from the slots below.
      AssetReferenceBuilder references(scene_state.references,
        [&previous_param_keys](const data::KeyReference& reference) -> bool {
          return reference.kind != data::KeyReferenceKind::kAsset
            || (reference.expected_type != data::AssetType::kScript
              && !previous_param_keys.contains(reference.key));
        });
      internal::AddSceneScriptReferences(references, scripts);
      co_await session.AssetEmitter().EmitSync(scene_state.scene_key,
        AssetType::kScene, scene_state.scene_virtual_path,
        scene_state.scene_descriptor_relpath, patched_scene_bytes,
        std::move(references).Build());
    } catch (const std::exception& ex) {
      AddDiagnostic(session, request, ImportSeverity::kError,
        std::string(import_codes::kScriptSidecarSceneEmitFailed), ex.what());
      co_return false;
    }

    co_return true;
  }

  struct ScriptingSidecarIoHandles final {
    cooked::CookerStorage* storage = nullptr;
    LooseCookedIndexRegistry* index_registry = nullptr;
  };

  auto ValidateScriptingSidecarRequest(
    ImportSession& session, const ImportRequest& request) -> bool
  {
    const auto& scripting = request.options.scripting;
    if (scripting.import_kind != ScriptingImportKind::kScriptingSidecar) {
      AddDiagnostic(session, request, ImportSeverity::kError,
        std::string(import_codes::kScriptRequestInvalidImportKind),
        "Scripting sidecar import requires "
        "options.scripting.import_kind=kScriptingSidecar");
      return false;
    }

    if (scripting.target_scene_virtual_path.empty()) {
      AddDiagnostic(session, request, ImportSeverity::kError,
        std::string(import_codes::kScriptRequestTargetSceneVirtualPathMissing),
        "Scripting sidecar import requires target_scene_virtual_path");
      return false;
    }

    return true;
  }

  auto ResolveScriptingSidecarIoHandles(ImportSession& session,
    const ImportRequest& request,
    observer_ptr<LooseCookedIndexRegistry> index_registry)
    -> std::optional<ScriptingSidecarIoHandles>
  {
    auto handles = ScriptingSidecarIoHandles {
      .storage = session.Storage().get(),
      .index_registry = index_registry.get(),
    };
    if (handles.storage == nullptr || handles.index_registry == nullptr) {
      AddDiagnostic(session, request, ImportSeverity::kError,
        std::string(import_codes::kScriptSidecarIoUnavailable),
        "Scripting sidecar emission requires a storage and an index "
        "registry");
      return std::nullopt;
    }
    return handles;
  }

  //! Patches the target scene with the sidecar's scripts and emits it. The
  //! mounted cooked roots are released before the emission: they keep files
  //! of the cooked root open, the target scene's descriptor among them.
  auto ApplyScriptingSidecar(ImportSession& session,
    const ImportRequest& request,
    std::vector<internal::MountedCookedSource>& cooked_contexts,
    const SidecarDocument& parsed,
    const SidecarResolvedSceneState& resolved_scene_state) -> co::Co<bool>
  {
    auto declarations
      = CollectScriptDeclarations(request, cooked_contexts, parsed);

    const data::SceneAsset scene(resolved_scene_state.scene_key,
      std::span<const std::byte>(resolved_scene_state.source_scene_descriptor));
    const auto instanced = ReadInstancedScenes(cooked_contexts, scene);
    AddInstancedScriptDeclarations(
      cooked_contexts, instanced.scenes, declarations);
    const auto scripts = SceneScriptBuilder(session, request, parsed,
      resolved_scene_state.node_count, cooked_contexts, scene, declarations,
      instanced)
                           .Build();
    if (!scripts) {
      co_return false;
    }
    const auto patched
      = BuildPatchedSceneDescriptor(session, request, scene, *scripts);
    if (!patched) {
      co_return false;
    }
    cooked_contexts.clear();
    if (!co_await EmitPatchedScene(
          session, request, resolved_scene_state, scene, *patched, *scripts)) {
      co_return false;
    }

    co_return true;
  }

} // namespace
ScriptingSidecarImportPipeline::ScriptingSidecarImportPipeline()
  : ScriptingSidecarImportPipeline(Config {})
{
}

ScriptingSidecarImportPipeline::ScriptingSidecarImportPipeline(Config config)
  : config_(config)
  , input_channel_(config.queue_capacity)
  , output_channel_(config.queue_capacity)
{
}

ScriptingSidecarImportPipeline::~ScriptingSidecarImportPipeline()
{
  if (started_) {
    DLOG_IF_F(WARNING, HasPending(),
      "ScriptingSidecarImportPipeline destroyed with {} pending items",
      PendingCount());
  }
  input_channel_.Close();
  output_channel_.Close();
}

auto ScriptingSidecarImportPipeline::Start(co::Nursery& nursery) -> void
{
  DCHECK_F(
    !started_, "ScriptingSidecarImportPipeline::Start() called more than once");
  started_ = true;

  const auto worker_count = std::max(1U, config_.worker_count);
  for (uint32_t i = 0; i < worker_count; ++i) {
    nursery.Start(&ScriptingSidecarImportPipeline::Worker, this);
  }
}

auto ScriptingSidecarImportPipeline::Submit(WorkItem item) -> co::Co<>
{
  const auto source_id = item.source_id;
  if (!co_await counters_.Send(input_channel_, std::move(item))) {
    LOG_F(WARNING,
      "ScriptingSidecarImportPipeline::Submit after close dropped '{}'",
      source_id);
  }
}

auto ScriptingSidecarImportPipeline::TrySubmit(WorkItem item) -> bool
{
  return counters_.TrySend(input_channel_, std::move(item));
}

auto ScriptingSidecarImportPipeline::Collect() -> co::Co<WorkResult>
{
  auto maybe_result = co_await output_channel_.Receive();
  if (!maybe_result.has_value()) {
    co_return WorkResult {
      .source_id = {},
      .diagnostics = {},
      .telemetry = {},
      .success = false,
    };
  }

  counters_.OnCollected(maybe_result->success);
  co_return std::move(*maybe_result);
}

auto ScriptingSidecarImportPipeline::Close() -> void { input_channel_.Close(); }

auto ScriptingSidecarImportPipeline::HasPending() const noexcept -> bool
{
  return counters_.HasPending();
}

auto ScriptingSidecarImportPipeline::PendingCount() const noexcept -> size_t
{
  return counters_.PendingCount();
}

auto ScriptingSidecarImportPipeline::GetProgress() const noexcept
  -> PipelineProgress
{
  return counters_.Progress();
}

auto ScriptingSidecarImportPipeline::Worker() -> co::Co<>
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
    if (item.stop_token.stop_possible() && item.stop_token.stop_requested()) {
      co_await ReportCancelled(std::move(item));
      continue;
    }

    if (item.on_started) {
      item.on_started();
    }

    const auto process_start = std::chrono::steady_clock::now();
    auto result = WorkResult {
      .source_id = item.source_id,
      .diagnostics = {},
      .telemetry = {},
      .success = false,
    };

    try {
      result.success = co_await Process(item);
    } catch (const std::exception& ex) {
      if (item.session != nullptr) {
        const auto& request = item.session->Request();
        AddDiagnostic(*item.session, request, ImportSeverity::kError,
          std::string(import_codes::kScriptSidecarPipelineException),
          std::string { "Unhandled scripting sidecar pipeline exception: " }
            + ex.what());
      }
      result.success = false;
    }

    result.telemetry.cook_duration
      = MakeDuration(process_start, std::chrono::steady_clock::now());

    if (item.on_finished) {
      item.on_finished();
    }

    co_await output_channel_.Send(std::move(result));
  }

  co_return;
}

auto ScriptingSidecarImportPipeline::Process(WorkItem& item) -> co::Co<bool>
{
  auto* const session = item.session.get();
  if (session == nullptr) {
    co_return false;
  }

  const auto& req = session->Request();
  if (!ValidateScriptingSidecarRequest(*session, req)) {
    co_return false;
  }

  const auto source_bytes = item.source_bytes.Bytes();
  auto source_text = std::string(source_bytes.size(), '\0');
  if (!source_bytes.empty()) {
    std::memcpy(source_text.data(), source_bytes.data(), source_bytes.size());
  }
  auto diagnostics = std::vector<ImportDiagnostic> {};
  const auto parsed = PrepareScriptingSidecarDocument(
    source_text, req.source_path, diagnostics);
  for (auto& diagnostic : diagnostics) {
    session->AddDiagnostic(std::move(diagnostic));
  }
  if (!parsed.has_value()) {
    co_return false;
  }

  const auto io_handles
    = ResolveScriptingSidecarIoHandles(*session, req, item.index_registry);
  if (!io_handles.has_value()) {
    co_return false;
  }

  auto cooked_contexts = internal::LoadMountedCookedSources(
    *session, req, import_codes::kScriptSidecarIndexLoadFailed);
  if (session->HasErrors()) {
    co_return false;
  }

  // The scene is read to be written again: the session holds its lock until
  // the patched scene is in the cohort's writer, and reads the cohort's
  // scene, so no edit of the cohort is lost. A path that is not one is
  // reported by the resolution.
  const auto& target = req.options.scripting.target_scene_virtual_path;
  if (content::IsCanonicalVirtualPath(target)) {
    co_await session->LockDescriptor(data::AssetKey::FromVirtualPath(target));
  }

  const auto resolved_scene_state = detail::ResolveTargetSceneState(*session,
    req, cooked_contexts, req.options.scripting.target_scene_virtual_path,
    kScriptSidecarResolverDiagnostics);
  if (!resolved_scene_state.has_value()) {
    co_return false;
  }

  co_return co_await ApplyScriptingSidecar(
    *session, req, cooked_contexts, *parsed, *resolved_scene_state);
}

auto ScriptingSidecarImportPipeline::ReportCancelled(WorkItem item) -> co::Co<>
{
  if (item.on_finished) {
    item.on_finished();
  }
  co_await output_channel_.Send(WorkResult {
    .source_id = std::move(item.source_id),
    .diagnostics = {},
    .telemetry = {},
    .success = false,
  });
}

} // namespace oxygen::content::import
