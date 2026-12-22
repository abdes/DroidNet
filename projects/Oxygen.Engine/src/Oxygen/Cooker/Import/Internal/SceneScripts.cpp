//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <expected>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Cooker/Import/ImportCodes.h>
#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/Import/Internal/AssetReferenceBuilder.h>
#include <Oxygen/Cooker/Import/Internal/ImportSession.h>
#include <Oxygen/Cooker/Import/Internal/NodePathTable.h>
#include <Oxygen/Cooker/Import/Internal/SceneScripts.h>
#include <Oxygen/Cooker/Import/Internal/ScriptingSidecarSource.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/PakFormat.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/Data/SceneEncoder.h>
#include <Oxygen/Data/SceneIds.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Data/StableId.h>

namespace oxygen::content::import::internal {
namespace {

  namespace script = data::pak::scripting;
  namespace world = data::pak::world;
  using SidecarParam = ScriptingSidecarParam;

  //! Whether a patch keeps the table of `Record` as the scene holds it; it
  //! writes the others again, with the node paths something still names.
  template <typename Record>
  inline constexpr bool kKeepsTable
    = !std::is_same_v<Record, script::ScriptingComponentRecord>
    && !std::is_same_v<Record, script::ScriptParamOverrideRecord>
    && !std::is_same_v<Record, world::OverrideRecord>
    && !std::is_same_v<Record, world::NodePathRecord>
    && !std::is_same_v<Record, world::NodePathElement>;

  //! Encodes a scene again with other scripts.
  class ScenePatch final {
  public:
    ScenePatch(const data::SceneAsset& scene, const SceneScriptData& scripts)
      : scene_(&scene)
      , scripts_(&scripts)
      , strings_(scene.GetStrings())
    {
    }

    //! The patched descriptor.
    /*!
     @throw std::length_error When the scene outgrows its format.
    */
    auto Encode() -> std::vector<std::byte>
    {
      // Paths are interned in this order: overrides, slot parameters,
      // changes, starting camera.
      const auto overrides = Overrides();
      auto params = std::vector<script::ScriptParamRecord> {};
      params.reserve(scripts_->params.size());
      for (const auto& param : scripts_->params) {
        params.push_back(WriteParam(param));
      }
      const auto changes = Changes();
      auto starting_camera = world::NodeRef {
        .node_index = world::kNoStartingCamera,
      };
      if (const auto camera = scene_->GetStartingCamera()) {
        starting_camera = Rebase(*camera);
      }

      using data::SceneTable;
      auto tables = std::vector<SceneTable> {
        SceneTable::Of<world::OverrideRecord>(overrides),
        SceneTable::Of<script::ScriptingComponentRecord>(scripts_->components),
        SceneTable::Of<script::ScriptParamOverrideRecord>(changes),
        SceneTable::Of<world::NodePathRecord>(node_paths_.Records()),
        SceneTable::Of<world::NodePathElement>(node_paths_.Elements()),
      };
      AddKeptTables(tables, std::type_identity<data::SceneComponentRecords> {});
      std::ranges::sort(tables, {}, &SceneTable::type);

      auto environment = std::vector<std::span<const std::byte>> {};
      for (const auto& record : scene_->GetEnvironmentSystemRecords()) {
        environment.push_back(record.bytes);
      }
      return data::EncodeScene({
        .name = scene_->GetAssetName(),
        .flags = scene_->IsModelScene() ? world::SceneAssetFlags::kModelScene
                                        : world::SceneAssetFlags::kNone,
        .starting_camera = starting_camera,
        .nodes = scene_->GetNodes(),
        .strings = strings_,
        .tables = std::move(tables),
        .script_slots = scripts_->slots,
        .script_params = params,
        .environment = std::move(environment),
      });
    }

  private:
    template <typename... Records>
    auto AddKeptTables(std::vector<data::SceneTable>& tables,
      std::type_identity<std::tuple<Records...>> /*types*/) const -> void
    {
      const auto add = [this, &tables]<typename Record> -> void {
        if constexpr (kKeepsTable<Record>) {
          tables.push_back(
            data::SceneTable::Of<Record>(scene_->GetComponents<Record>()));
        }
      };
      (add.template operator()<Records>(), ...);
    }

    //! `ref` of the scene, naming its path in the patch's tables.
    auto Rebase(world::NodeRef ref) -> world::NodeRef
    {
      if (ref.node_path != world::kNoNodePath) {
        ref.node_path = node_paths_.Intern(scene_->GetNodePath(ref));
      }
      return ref;
    }

    //! The scene's overrides, naming their node paths in the patch's tables
    //! and ordered as the scene requires.
    auto Overrides() -> std::vector<world::OverrideRecord>
    {
      const auto source = scene_->GetComponents<world::OverrideRecord>();
      auto overrides
        = std::vector<world::OverrideRecord>(source.begin(), source.end());
      for (auto& record : overrides) {
        record.target = Rebase(record.target);
      }
      std::ranges::sort(
        overrides, {}, [](const world::OverrideRecord& record) -> auto {
          return std::tie(record.target, record.override_id, record.part_id);
        });
      return overrides;
    }

    //! The changes of instanced nodes' parameters, ordered by node reference,
    //! slot and key as the scene requires; a path's index is known only once
    //! it is interned.
    auto Changes() -> std::vector<script::ScriptParamOverrideRecord>
    {
      //! A written change, with its key text for ordering.
      struct KeyedChange final {
        script::ScriptParamOverrideRecord record;
        std::string_view key;
      };
      auto keyed = std::vector<KeyedChange> {};
      keyed.reserve(scripts_->instance_changes.size());
      for (const auto& change : scripts_->instance_changes) {
        keyed.push_back({
          .record = {
            .target = {
              .node_index = change.node_index,
              .node_path = node_paths_.Intern(change.node_path),
            },
            .slot_id = change.slot_id,
            .param = WriteParam(change.param),
          },
          .key = change.param.key,
        });
      }
      std::ranges::sort(keyed, {}, [](const KeyedChange& change) -> auto {
        return std::tie(
          change.record.target, change.record.slot_id, change.key);
      });
      auto changes = std::vector<script::ScriptParamOverrideRecord> {};
      changes.reserve(keyed.size());
      for (const auto& change : keyed) {
        changes.push_back(change.record);
      }
      return changes;
    }

    //! The record of `param`, with its strings and its node path in the
    //! patch's.
    auto WriteParam(const SidecarParam& param) -> script::ScriptParamRecord
    {
      auto record = param.record;
      record.key_offset = strings_.Add(param.key);
      if (record.type == script::ScriptParamType::kString) {
        record.value.as_string_offset = strings_.Add(param.string_value);
      }
      if (record.type == script::ScriptParamType::kNode
        && !param.node_path.empty()) {
        record.value.as_node.node_path = node_paths_.Intern(param.node_path);
      }
      return record;
    }

    observer_ptr<const data::SceneAsset> scene_;
    observer_ptr<const SceneScriptData> scripts_;
    //! The scene's strings, which keep their offsets, and the parameters'.
    data::DescriptorStringsBuilder strings_;
    NodePathTable node_paths_;
  };

  //! The descriptor of the scene `key` the session's cooked root lists, as
  //! its cohort would commit it, if it lists one.
  /*!
   @throw data::CookedFormatError When the listed descriptor cannot be read.
  */
  auto ListedSceneDescriptor(const ImportSession& session,
    const data::AssetKey& key) -> std::optional<std::vector<std::byte>>
  {
    const auto asset = session.FindCohortAsset(key);
    if (!asset.has_value() || asset->asset_type != data::AssetType::kScene) {
      return std::nullopt;
    }
    return session.ReadCohortDescriptor(*asset);
  }

  //! The index of each node of `scene`, by ID.
  using NodeIndices = std::unordered_map<data::NodeId, uint32_t>;

  auto IndexNodes(const data::SceneAsset& scene) -> NodeIndices
  {
    const auto nodes = scene.GetNodes();
    auto indices = NodeIndices {};
    indices.reserve(nodes.size());
    for (uint32_t index = 0; index < nodes.size(); ++index) {
      indices.emplace(nodes[index].node_id, index);
    }
    return indices;
  }

  //! The scene a re-cook replaces and the re-cooked scene.
  struct RecookedScenes final {
    observer_ptr<const data::SceneAsset> listed;
    observer_ptr<const data::SceneAsset> fresh;
  };

  //! Matches the nodes of the scene a re-cook replaces with the nodes of the
  //! re-cooked scene, by ID.
  class NodeRebinding final {
  public:
    //! Rebinds the nodes of `scenes.listed` to the nodes of `scenes.fresh`.
    NodeRebinding(const RecookedScenes& scenes,
      const std::string_view source_id,
      std::vector<ImportDiagnostic>& diagnostics)
      : listed_(scenes.listed)
      , fresh_(scenes.fresh)
      , source_id_(source_id)
      , diagnostics_(&diagnostics)
      , fresh_indices_(IndexNodes(*scenes.fresh))
    {
    }

    //! Whether the node `fresh_index` of the re-cooked scene roots an
    //! instance, the only node an instanced node's path can start at.
    [[nodiscard]] auto IsInstanceRoot(const uint32_t fresh_index) const -> bool
    {
      return fresh_->FindComponent<world::SceneInstanceRecord>(fresh_index)
        != nullptr;
    }

    //! The index in the re-cooked scene of the listed node `listed_index`,
    //! if it still holds that node.
    [[nodiscard]] auto Rebind(const uint32_t listed_index) const
      -> std::optional<uint32_t>
    {
      const auto nodes = listed_->GetNodes();
      if (listed_index >= nodes.size()) {
        return std::nullopt;
      }
      const auto found = fresh_indices_.find(nodes[listed_index].node_id);
      if (found == fresh_indices_.end()) {
        return std::nullopt;
      }
      return found->second;
    }

    //! Rebinds the node value of `param`, a parameter on the listed node
    //! `owner`; a value naming a node the scene no longer holds, or a node
    //! of an instance its root no longer brings in, is unset.
    auto RebindValue(SidecarParam& param, const uint32_t owner) const -> void
    {
      auto& value = param.record.value.as_node;
      if (param.record.type != script::ScriptParamType::kNode
        || value.node_index == script::kUnsetNodeParam) {
        return;
      }
      const auto rebound = Rebind(value.node_index);
      const auto names_instanced_node = !param.node_path.empty();
      if (rebound.has_value()
        && (!names_instanced_node || IsInstanceRoot(*rebound))) {
        value.node_index = *rebound;
        return;
      }
      const auto subject = "The script parameter '" + param.key + "' of node '"
        + NodeName(owner) + "' named ";
      Warn(import_codes::kSceneScriptsNodeValueMissing,
        rebound.has_value() ? subject + "a node of the instance at node '"
            + NodeName(value.node_index)
            + "', which no longer roots an instance; it is unset"
                            : subject + "node '" + NodeName(value.node_index)
            + "', which the scene no longer holds; it is unset");
      value.node_index = script::kUnsetNodeParam;
      value.node_path = world::kNoNodePath;
      param.node_path.clear();
    }

    //! The name of the listed node `listed_index`, its ID when it has none.
    [[nodiscard]] auto NodeName(const uint32_t listed_index) const
      -> std::string
    {
      const auto nodes = listed_->GetNodes();
      if (listed_index >= nodes.size()) {
        return std::to_string(listed_index);
      }
      const auto& node = nodes[listed_index];
      const auto name = listed_->GetNodeName(node);
      return name.empty() ? data::to_string(node.node_id) : std::string(name);
    }

    auto Warn(const std::string_view code, std::string message) const -> void
    {
      diagnostics_->push_back({
        .severity = ImportSeverity::kWarning,
        .code = std::string(code),
        .message = std::move(message),
        .source_path = std::string(source_id_),
      });
    }

  private:
    observer_ptr<const data::SceneAsset> listed_;
    observer_ptr<const data::SceneAsset> fresh_;
    std::string_view source_id_;
    observer_ptr<std::vector<ImportDiagnostic>> diagnostics_;
    NodeIndices fresh_indices_;
  };

  //! Orders changes by node, path, slot and key, as `SceneScriptData` holds
  //! them.
  auto ChangeOrder(const InstanceParamChange& change) -> auto
  {
    return std::tie(
      change.node_index, change.node_path, change.slot_id, change.param.key);
  }

} // namespace

auto DecodeScriptParam(const data::pak::scripting::ScriptParamRecord& record,
  const data::DescriptorStrings& strings, const data::SceneAsset* scene)
  -> std::optional<ScriptingSidecarParam>
{
  const auto key = data::TryGetScriptParamKey(record, strings);
  if (!key) {
    return std::nullopt;
  }
  auto param
    = ScriptingSidecarParam { .record = record, .key = std::string { *key } };
  if (scene != nullptr
    && record.type == data::pak::scripting::ScriptParamType::kNode
    && record.value.as_node.node_index
      != data::pak::scripting::kUnsetNodeParam) {
    param.node_path = scene->GetNodePath(record.value.as_node);
  }
  if (record.type == data::pak::scripting::ScriptParamType::kString) {
    const auto value = strings.TryGet(record.value.as_string_offset);
    if (!value) {
      return std::nullopt;
    }
    param.string_value = std::string { *value };
  }
  return param;
}

auto ReadSceneScriptBindings(const data::SceneAsset& scene)
  -> SceneScriptBindings
{
  auto bindings = SceneScriptBindings {};
  for (const auto& component :
    scene.GetComponents<data::pak::scripting::ScriptingComponentRecord>()) {
    auto& slots = bindings[component.node_index];
    for (const auto& slot :
      scene.ReadScriptSlots(component.slot_start_index, component.slot_count)) {
      auto params = std::vector<SidecarParam> {};
      for (const auto& record : scene.ReadScriptParameters(slot)) {
        auto param = DecodeScriptParam(record, scene.GetStrings(), &scene);
        if (!param) {
          throw std::runtime_error(
            "scene script parameter has an invalid key or value");
        }
        params.push_back(std::move(*param));
      }
      slots.push_back({
        .slot = slot,
        .params = std::move(params),
      });
    }
  }
  return bindings;
}

auto ReadSceneInstanceChanges(const data::SceneAsset& scene)
  -> std::vector<InstanceParamChange>
{
  auto changes = std::vector<InstanceParamChange> {};
  for (const auto& record :
    scene.GetComponents<data::pak::scripting::ScriptParamOverrideRecord>()) {
    auto param = DecodeScriptParam(record.param, scene.GetStrings(), &scene);
    if (!param) {
      throw std::runtime_error(
        "scene script parameter change has an invalid key or value");
    }
    changes.push_back({
      .node_index = record.target.node_index,
      .node_path = scene.GetNodePath(record.target),
      .slot_id = record.slot_id,
      .param = std::move(*param),
    });
  }
  return changes;
}

auto SerializeSceneScriptBindings(const SceneScriptBindings& bindings)
  -> std::expected<SceneScriptData, SceneScriptsOverflow>
{
  auto serialized = SceneScriptData {};
  for (const auto& [node_index, slots] : bindings) {
    if (slots.empty()) {
      continue;
    }
    if (serialized.slots.size() > std::numeric_limits<uint32_t>::max()) {
      return std::unexpected(SceneScriptsOverflow {
        .code = import_codes::kScriptSidecarSlotCountOverflow,
        .message = "Scripting slot count exceeded uint32 limits",
      });
    }
    if (slots.size() > std::numeric_limits<uint32_t>::max()) {
      return std::unexpected(SceneScriptsOverflow {
        .code = import_codes::kScriptSidecarSlotCountOverflow,
        .message = "One scene node has too many script slots",
      });
    }

    if (slots.size()
      > std::numeric_limits<uint32_t>::max() - serialized.slots.size()) {
      return std::unexpected(SceneScriptsOverflow {
        .code = import_codes::kScriptSidecarSlotCountOverflow,
        .message = "Scene has too many script slots",
      });
    }
    serialized.components.push_back({
      .node_index = node_index,
      .flags = data::pak::scripting::ScriptingComponentFlags::kNone,
      .slot_start_index = static_cast<uint32_t>(serialized.slots.size()),
      .slot_count = static_cast<uint32_t>(slots.size()),
    });

    for (const auto& slot_payload : slots) {
      auto slot = slot_payload.slot;
      if (slot_payload.params.size() > std::numeric_limits<uint32_t>::max()) {
        return std::unexpected(SceneScriptsOverflow {
          .code = import_codes::kScriptSidecarParamCountOverflow,
          .message = "Script param count exceeded uint32 limits",
        });
      }
      slot.params_array_offset = 0U;
      slot.params_count = static_cast<uint32_t>(slot_payload.params.size());
      serialized.slots.push_back(slot);
      serialized.params.insert(serialized.params.end(),
        slot_payload.params.begin(), slot_payload.params.end());
    }
  }

  return serialized;
}

auto PatchSceneScripts(
  const data::SceneAsset& scene, const SceneScriptData& scripts)
  -> std::expected<std::vector<std::byte>, std::string>
{
  try {
    return ScenePatch(scene, scripts).Encode();
  } catch (const std::exception& error) {
    return std::unexpected(std::string(error.what()));
  }
}

auto AddSceneScriptReferences(
  AssetReferenceBuilder& references, const SceneScriptData& scripts) -> void
{
  for (const auto& slot : scripts.slots) {
    references.AddAsset(slot.script_asset_key, data::AssetType::kScript);
  }
  const auto add_asset = [&references](const SidecarParam& param) -> void {
    const auto& value = param.record.value;
    if (param.record.type == script::ScriptParamType::kAsset
      && !value.as_asset.key.IsNil()) {
      references.AddAsset(value.as_asset.key, value.as_asset.asset_type);
    }
  };
  std::ranges::for_each(scripts.params, add_asset);
  for (const auto& change : scripts.instance_changes) {
    add_asset(change.param);
  }
}

auto CarrySceneScripts(const data::SceneAsset& listed,
  const data::SceneAsset& fresh, const data::AssetReferences& fresh_references,
  const std::string_view source_id, std::vector<ImportDiagnostic>& diagnostics)
  -> std::expected<std::optional<CarriedSceneScripts>, std::string>
{
  auto listed_bindings = ReadSceneScriptBindings(listed);
  auto listed_changes = ReadSceneInstanceChanges(listed);
  if (listed_bindings.empty() && listed_changes.empty()) {
    return std::nullopt;
  }

  const auto nodes = NodeRebinding(
    { .listed = make_observer(&listed), .fresh = make_observer(&fresh) },
    source_id, diagnostics);
  // A node the re-cooked scene scripts itself keeps its own scripts.
  auto bindings = ReadSceneScriptBindings(fresh);
  for (auto& [listed_index, slots] : listed_bindings) {
    const auto node = nodes.Rebind(listed_index);
    if (!node.has_value()) {
      nodes.Warn(import_codes::kSceneScriptsNodeMissing,
        "The scripts of node '" + nodes.NodeName(listed_index)
          + "' are dropped: the scene no longer holds the node");
      continue;
    }
    for (auto& slot : slots) {
      for (auto& param : slot.params) {
        nodes.RebindValue(param, listed_index);
      }
    }
    bindings.try_emplace(*node, std::move(slots));
  }

  auto scripts = SerializeSceneScriptBindings(bindings);
  if (!scripts.has_value()) {
    return std::unexpected(std::move(scripts.error().message));
  }
  scripts->instance_changes = ReadSceneInstanceChanges(fresh);
  const auto own_change_count = scripts->instance_changes.size();
  for (auto& change : listed_changes) {
    const auto listed_index = change.node_index;
    const auto node = nodes.Rebind(listed_index);
    if (!node.has_value()) {
      nodes.Warn(import_codes::kSceneScriptsChangeNodeMissing,
        "The change of script parameter '" + change.param.key + "' of node '"
          + nodes.NodeName(listed_index)
          + "' is dropped: the scene no longer holds the node");
      continue;
    }
    if (!nodes.IsInstanceRoot(*node)) {
      nodes.Warn(import_codes::kSceneScriptsChangeNodeMissing,
        "The change of script parameter '" + change.param.key + "' of node '"
          + nodes.NodeName(listed_index)
          + "' is dropped: the node no longer roots an instance");
      continue;
    }
    change.node_index = *node;
    nodes.RebindValue(change.param, listed_index);
    const auto own
      = std::span(scripts->instance_changes).first(own_change_count);
    const auto changed_here = std::ranges::any_of(
      own, [&change](const InstanceParamChange& held) -> bool {
        return ChangeOrder(held) == ChangeOrder(change);
      });
    if (!changed_here) {
      scripts->instance_changes.push_back(std::move(change));
    }
  }
  std::ranges::sort(scripts->instance_changes,
    [](const InstanceParamChange& lhs, const InstanceParamChange& rhs) -> bool {
      return ChangeOrder(lhs) < ChangeOrder(rhs);
    });

  auto patched = PatchSceneScripts(fresh, *scripts);
  if (!patched.has_value()) {
    return std::unexpected(std::move(patched.error()));
  }
  auto references = AssetReferenceBuilder(fresh_references);
  AddSceneScriptReferences(references, *scripts);
  return CarriedSceneScripts {
    .descriptor = std::move(*patched),
    .references = std::move(references).Build(),
  };
}

auto KeepListedSceneScripts(ImportSession& session,
  const data::AssetKey& scene_key, const std::string_view source_id,
  std::vector<std::byte>& descriptor, data::AssetReferences& references) -> bool
{
  CHECK_F(session.HoldsDescriptorLock(scene_key),
    "the scene's descriptor lock is held before its listed scripts are read");
  const auto fail = [&session, source_id](const std::string_view why) -> bool {
    session.AddDiagnostic({
      .severity = ImportSeverity::kError,
      .code = std::string(import_codes::kSceneScriptsCarryFailed),
      .message
      = "The scripts of the scene this import replaces cannot be kept: "
        + std::string(why),
      .source_path = std::string(source_id),
    });
    return false;
  };
  try {
    const auto listed_descriptor = ListedSceneDescriptor(session, scene_key);
    if (!listed_descriptor.has_value()) {
      return true;
    }
    auto diagnostics = std::vector<ImportDiagnostic> {};
    auto carried
      = CarrySceneScripts(data::SceneAsset(scene_key,
                            std::span<const std::byte>(*listed_descriptor)),
        data::SceneAsset(scene_key, std::span<const std::byte>(descriptor)),
        references, source_id, diagnostics);
    for (auto& diagnostic : diagnostics) {
      session.AddDiagnostic(std::move(diagnostic));
    }
    if (!carried.has_value()) {
      return fail(carried.error());
    }
    if (carried->has_value()) {
      descriptor = std::move((*carried)->descriptor);
      references = std::move((*carried)->references);
    }
    return true;
  } catch (const std::exception& error) {
    return fail(error.what());
  }
}

} // namespace oxygen::content::import::internal
