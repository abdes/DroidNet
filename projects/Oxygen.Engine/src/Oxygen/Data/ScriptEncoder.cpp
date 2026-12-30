//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/Internal/DescriptorBytes.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Data/ScriptEncoder.h>

namespace oxygen::data {

auto EncodeScriptDeclarations(
  const ScriptDeclarations& declarations, DescriptorStringsBuilder& strings)
  -> Result<std::vector<pak::scripting::ScriptDeclarationRecord>, std::string>
{
  using pak::scripting::ScriptDeclarationRecord;
  using pak::scripting::ScriptDeclarationRole;

  auto records = std::vector<ScriptDeclarationRecord> {};
  const auto add
    = [&records, &strings](const std::string& name, const ScriptParam& value,
        const ScriptDeclarationRole role, const bool has_default) -> bool {
    const auto record = MakeScriptParamRecord(name, value, strings);
    if (record) {
      records.push_back({
        .value = *record,
        .role = role,
        .has_default = has_default ? uint8_t { 1U } : uint8_t { 0U },
      });
    }
    return record.has_value();
  };
  for (const auto& [name, value] : declarations.params) {
    if (!add(name, value, ScriptDeclarationRole::kParameter, true)) {
      return Err(name);
    }
  }
  for (const auto& [name, value] : declarations.state) {
    if (!add(name, value, ScriptDeclarationRole::kState, true)) {
      return Err(name);
    }
  }
  const auto add_messages
    = [&](const std::vector<ScriptMessage>& messages,
        const ScriptDeclarationRole role) -> std::optional<std::string> {
    for (const auto& message : messages) {
      if (message.name.empty() || message.name.contains('\0')) {
        return message.name;
      }
      auto record = ScriptDeclarationRecord {};
      record.value.key_offset = strings.Add(message.name);
      record.role = role;
      records.push_back(record);
      for (const auto& value : message.values) {
        if (!add(value.name, value.usual, ScriptDeclarationRole::kMessageValue,
              value.has_default)) {
          return value.name;
        }
      }
    }
    return std::nullopt;
  };
  if (auto refused
    = add_messages(declarations.hears, ScriptDeclarationRole::kHears)) {
    return Err(std::move(*refused));
  }
  if (auto refused
    = add_messages(declarations.says, ScriptDeclarationRole::kSays)) {
    return Err(std::move(*refused));
  }
  return Ok(std::move(records));
}

auto EncodeScript(const ScriptContent& content) -> std::vector<std::byte>
{
  namespace scripting = pak::scripting;

  auto desc = content.record;
  desc.header.asset_type = static_cast<uint8_t>(AssetType::kScript);
  desc.header.version = scripting::kScriptAssetVersion;
  // A script without declarations locates no table.
  desc.declarations = {};
  if (!content.declarations.empty()) {
    desc.declarations = {
      .offset = sizeof(scripting::ScriptAssetDesc),
      .count = internal::ToField32(
        content.declarations.size(), "a script's declarations"),
      .entry_size = sizeof(scripting::ScriptDeclarationRecord),
    };
  }

  auto bytes = std::vector<std::byte> {};
  internal::AppendRecord(bytes, desc);
  internal::AppendRecords(bytes, std::span { content.declarations });
  AppendDescriptorStrings(bytes, content.strings);
  return bytes;
}

} // namespace oxygen::data
