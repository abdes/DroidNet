//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/Internal/DescriptorBytes.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/ScriptEncoder.h>

namespace oxygen::data {

auto EncodeScript(const ScriptContent& content) -> std::vector<std::byte>
{
  namespace scripting = pak::scripting;

  auto desc = content.record;
  desc.header.asset_type = static_cast<uint8_t>(AssetType::kScript);
  desc.header.version = scripting::kScriptAssetVersion;
  // A script without parameters locates no table.
  desc.params = {};
  if (!content.parameters.empty()) {
    desc.params = {
      .offset = sizeof(scripting::ScriptAssetDesc),
      .count
      = internal::ToField32(content.parameters.size(), "a script's parameters"),
      .entry_size = sizeof(scripting::ScriptParamRecord),
    };
  }

  auto bytes = std::vector<std::byte> {};
  internal::AppendRecord(bytes, desc);
  internal::AppendRecords(bytes, std::span { content.parameters });
  AppendDescriptorStrings(bytes, content.strings);
  return bytes;
}

} // namespace oxygen::data
