//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <span>
#include <stdexcept>
#include <vector>

#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/Internal/DescriptorBytes.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/PakFormat_world.h>
#include <Oxygen/Data/SceneEncoder.h>
#include <Oxygen/Serio/ByteReader.h>

namespace oxygen::data {

namespace {

  namespace script = pak::scripting;
  namespace world = pak::world;
  using internal::AppendBytes;
  using internal::AppendRecord;
  using internal::AppendRecords;
  using internal::ToField32;

  //! The tables of `content` that hold records, each type once.
  auto FilledTables(const SceneContent& content) -> std::vector<SceneTable>
  {
    auto tables = std::vector<SceneTable> {};
    std::ranges::copy_if(content.tables, std::back_inserter(tables),
      [](const SceneTable& table) -> bool { return table.count != 0U; });
    for (auto table = tables.begin(); table != tables.end(); ++table) {
      const auto listed_before = std::ranges::contains(
        tables.begin(), table, table->type, &SceneTable::type);
      if (listed_before) {
        throw std::invalid_argument("a scene lists a component table twice");
      }
    }
    return tables;
  }

  //! Appends the directory of `tables`, then the tables, and records the
  //! directory in `desc`.
  auto AppendTables(std::vector<std::byte>& bytes,
    const std::span<const SceneTable> tables, world::SceneAssetDesc& desc)
    -> void
  {
    if (tables.empty()) {
      return;
    }
    desc.component_table_directory_offset = bytes.size();
    desc.component_table_count
      = ToField32(tables.size(), "the scene's component table count");
    auto offset = uint64_t { bytes.size() }
      + (tables.size() * sizeof(world::SceneComponentTableDesc));
    for (const auto& table : tables) {
      AppendRecord(bytes,
        world::SceneComponentTableDesc {
          .component_type = static_cast<uint32_t>(table.type),
          .table = {
            .offset = offset,
            .count = ToField32(table.count, "a component table's row count"),
            .entry_size = table.row_size,
          },
        });
      offset += table.bytes.size();
    }
    for (const auto& table : tables) {
      AppendBytes(bytes, table.bytes);
    }
  }

  //! Appends the script slots of `content`, then their parameters in slot
  //! order, and records the slots in `desc`.
  auto AppendScripts(std::vector<std::byte>& bytes, const SceneContent& content,
    world::SceneAssetDesc& desc) -> void
  {
    const auto slots = content.script_slots;
    auto offset = uint64_t { bytes.size() }
      + (slots.size() * sizeof(script::ScriptSlotRecord));
    auto taken = uint64_t { 0U };
    if (!slots.empty()) {
      desc.script_slots = {
        .offset = bytes.size(),
        .count = ToField32(slots.size(), "the scene's script slot count"),
        .entry_size = sizeof(script::ScriptSlotRecord),
      };
    }
    for (auto slot : slots) {
      slot.params_array_offset = slot.params_count == 0U ? 0U : offset;
      offset
        += uint64_t { slot.params_count } * sizeof(script::ScriptParamRecord);
      taken += slot.params_count;
      AppendRecord(bytes, slot);
    }
    if (taken != content.script_params.size()) {
      throw std::invalid_argument(
        "a scene's script slots do not take its script parameters");
    }
    AppendRecords(bytes, content.script_params);
  }

  //! Appends the environment block, which ends every scene.
  auto AppendEnvironment(std::vector<std::byte>& bytes,
    const std::span<const std::span<const std::byte>> records) -> void
  {
    auto size = uint64_t { sizeof(world::SceneEnvironmentBlockHeader) };
    for (const auto& record : records) {
      const auto header
        = serio::CopyAt<world::SceneEnvironmentSystemRecordHeader>(record);
      const auto is_whole = header.has_value()
        && header->record_size == record.size()
        && world::IsValidEnvironmentRecordSize(*header);
      if (!is_whole) {
        throw std::invalid_argument(
          "an environment record is not of its type's size");
      }
      size += record.size();
    }
    AppendRecord(bytes,
      world::SceneEnvironmentBlockHeader {
        .byte_size = ToField32(size, "the scene's environment block"),
        .systems_count
        = ToField32(records.size(), "the scene's environment record count"),
      });
    for (const auto& record : records) {
      AppendBytes(bytes, record);
    }
  }

} // namespace

auto EncodeScene(const SceneContent& content) -> std::vector<std::byte>
{
  const auto tables = FilledTables(content);
  auto strings = content.strings;

  auto desc = world::SceneAssetDesc {};
  desc.header.asset_type = static_cast<uint8_t>(AssetType::kScene);
  desc.header.version = world::kSceneAssetVersion;
  desc.header.name_offset = strings.Add(content.name);
  desc.flags = content.flags;
  desc.starting_camera = content.starting_camera;
  desc.nodes = {
    .offset = sizeof(desc),
    .count = ToField32(content.nodes.size(), "the scene's node count"),
    .entry_size = sizeof(world::NodeRecord),
  };

  // The header goes in last, once everything it locates has its place.
  auto bytes = std::vector<std::byte>(sizeof(desc));
  AppendRecords(bytes, content.nodes);
  desc.header.strings = {
    .offset = ToField32(bytes.size(), "the scene's string table offset"),
    .size = strings.Size(),
  };
  AppendBytes(bytes, strings.Bytes());
  AppendTables(bytes, tables, desc);
  AppendScripts(bytes, content, desc);
  AppendEnvironment(bytes, content.environment);
  std::ranges::copy(std::as_bytes(std::span { &desc, 1U }), bytes.begin());
  return bytes;
}

} // namespace oxygen::data
