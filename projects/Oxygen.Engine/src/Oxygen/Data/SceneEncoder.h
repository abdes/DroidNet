//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include <Oxygen/Data/ComponentType.h>
#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/PakFormat_world.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/Data/api_export.h>

namespace oxygen::data {

//! A component table of a scene to encode: a view of its records, which
//! outlive the encoding.
struct SceneTable final {
  ComponentType type = ComponentType::kUnknown;
  uint32_t row_size = 0U;
  std::size_t count = 0U;
  std::span<const std::byte> bytes;

  //! The table of `records`, of the type `ComponentTraits` gives `Record`.
  template <typename Record>
  [[nodiscard]] static auto Of(const std::span<const Record> records) noexcept
    -> SceneTable
  {
    return {
      .type = ComponentTraits<Record>::kType,
      .row_size = sizeof(Record),
      .count = records.size(),
      .bytes = std::as_bytes(records),
    };
  }
};

//! What a scene descriptor holds: views of records, which outlive the
//! encoding.
struct SceneContent final {
  //! The scene's name, added to `strings`.
  std::string_view name;
  pak::world::SceneAssetFlags flags = pak::world::SceneAssetFlags::kNone;
  pak::world::NodeRef starting_camera {
    .node_index = pak::world::kNoStartingCamera,
  };
  std::span<const pak::world::NodeRecord> nodes;
  //! The strings the nodes and the script parameters name by offset.
  DescriptorStringsBuilder strings;
  //! The component tables, in the order the scene's directory lists them,
  //! each sorted as its type requires. A table without records is left out.
  std::vector<SceneTable> tables;
  //! The script slots the scripting components own. Each takes the next
  //! `params_count` records of `script_params`; the encoder places them, so
  //! `params_array_offset` is not read.
  std::span<const pak::scripting::ScriptSlotRecord> script_slots;
  std::span<const pak::scripting::ScriptParamRecord> script_params;
  //! The environment records, each exactly as long as its header says.
  std::vector<std::span<const std::byte>> environment;
};

//! Encodes `content` as the scene descriptor `SceneAsset` reads.
/*!
 The one place that lays out a scene: its header, nodes, strings, component
 directory and tables, script slots and parameters, and the environment block
 that ends it, empty or not. Equal content encodes to equal bytes. The header
 records no content hash; whoever stores the descriptor stamps it
 (`StampDescriptorHash`).

 ```cpp
 const auto bytes = EncodeScene({
   .name = "Main",
   .nodes = nodes,
   .strings = strings,
   .tables = { SceneTable::Of<RenderableRecord>(renderables) },
 });
 ```

 The values of the records are the producer's; the reader refuses a scene
 that breaks a rule of its format.

 @throw std::invalid_argument For content that cannot be laid out: a table
   type listed twice, slots that do not take every script parameter, an
   environment record of another size than its header's, or a name that is no
   descriptor string.
 @throw std::length_error When a count or the string table exceeds the 32
   bits the format records it in.
*/
OXGN_DATA_NDAPI auto EncodeScene(const SceneContent& content)
  -> std::vector<std::byte>;

} // namespace oxygen::data
