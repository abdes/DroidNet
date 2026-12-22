//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/InputMappingContextEncoder.h>
#include <Oxygen/Data/Internal/DescriptorBytes.h>
#include <Oxygen/Data/PakFormat_input.h>

namespace oxygen::data {

namespace {

  namespace input = pak::input;

  //! Appends `records` to `bytes`, and locates them.
  template <typename Record>
  auto AppendTable(std::vector<std::byte>& bytes,
    const std::vector<Record>& records, const std::string_view what)
    -> input::InputDataTable
  {
    const auto table = input::InputDataTable {
      .offset = bytes.size(),
      .count = internal::ToField32(records.size(), what),
      .entry_size = sizeof(Record),
    };
    internal::AppendRecords(bytes, std::span { records });
    return table;
  }

} // namespace

auto EncodeInputMappingContext(const InputMappingContextContent& content)
  -> std::vector<std::byte>
{
  auto desc = content.record;
  desc.header.asset_type
    = static_cast<uint8_t>(AssetType::kInputMappingContext);
  desc.header.version = input::kInputMappingContextAssetVersion;

  // The record goes in last: it locates the tables after it.
  auto bytes = std::vector<std::byte>(sizeof(desc));
  desc.mappings
    = AppendTable(bytes, content.mappings, "an input context's mappings");
  desc.triggers
    = AppendTable(bytes, content.triggers, "an input context's triggers");
  desc.trigger_aux = AppendTable(
    bytes, content.trigger_aux, "an input context's trigger steps");
  std::ranges::copy(
    std::as_bytes(std::span { &desc, 1U }), std::span { bytes }.begin());
  AppendDescriptorStrings(bytes, content.strings);
  return bytes;
}

} // namespace oxygen::data
