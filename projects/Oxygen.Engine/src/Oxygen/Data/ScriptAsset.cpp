//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/Asset.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/PakFormat.h>
#include <Oxygen/Data/PakFormatSerioLoaders.h> // IWYU pragma: keep
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Data/SourceOrigin.h>
#include <Oxygen/Serio/MemoryStream.h>
#include <Oxygen/Serio/Reader.h>

namespace oxygen::data {

auto TryGetScriptParamKey(const pak::scripting::ScriptParamRecord& record,
  const DescriptorStrings& strings) noexcept -> std::optional<std::string_view>
{
  const auto key = strings.TryGet(record.key_offset);
  if (!key || key->empty()) {
    return std::nullopt;
  }
  return key;
}

auto ToScriptParam(const pak::scripting::ScriptParamRecord& record,
  const DescriptorStrings& strings) -> std::optional<ScriptParam>
{
  using pak::scripting::ScriptParamType;

  const auto& value = record.value;
  switch (record.type) {
  case ScriptParamType::kBool:
    return value.as_bool != 0U;
  case ScriptParamType::kInt32:
    return value.as_int32;
  case ScriptParamType::kFloat:
    return value.as_float;
  case ScriptParamType::kString: {
    const auto text = strings.TryGet(value.as_string_offset);
    if (!text) {
      return std::nullopt;
    }
    return std::string { *text };
  }
  case ScriptParamType::kVec2:
    return Vec2(value.as_vec[0], value.as_vec[1]);
  case ScriptParamType::kVec3:
    return Vec3(value.as_vec[0], value.as_vec[1], value.as_vec[2]);
  case ScriptParamType::kVec4:
    return Vec4(
      value.as_vec[0], value.as_vec[1], value.as_vec[2], value.as_vec[3]);
  case ScriptParamType::kAsset:
    return ScriptAssetParam {
      .key = value.as_asset.key,
      .asset_type = value.as_asset.asset_type,
    };
  case ScriptParamType::kNode:
    return ScriptNodeParam {
      .node_index = value.as_node.node_index,
      .node_path = value.as_node.node_path,
    };
  case ScriptParamType::kNone:
    break;
  }
  return std::nullopt;
}

auto ReadScriptDeclarations(const std::span<const std::byte> records,
  const pak::scripting::ScriptDataTable& table)
  -> std::vector<pak::scripting::ScriptDeclarationRecord>
{
  using pak::scripting::ScriptAssetDesc;
  using pak::scripting::ScriptDeclarationRecord;

  auto declarations = std::vector<ScriptDeclarationRecord> {};
  if (table.count == 0U) {
    if (table.offset != 0U) {
      throw CookedFormatError(CookedDefect::kInconsistent,
        "Empty script declarations have nonzero offset");
    }
    if (records.size() != sizeof(ScriptAssetDesc)) {
      throw CookedFormatError(CookedDefect::kSizeMismatch,
        "Script descriptor does not end where its string table starts");
    }
    return declarations;
  }
  if (table.entry_size != sizeof(ScriptDeclarationRecord)) {
    throw CookedFormatError(CookedDefect::kWrongRowSize,
      "Script declarations have the wrong entry size");
  }
  if (table.offset < sizeof(ScriptAssetDesc)) {
    throw CookedFormatError(CookedDefect::kOutOfBounds,
      "Script declarations start inside the descriptor");
  }
  const auto size = uint64_t { table.count } * sizeof(ScriptDeclarationRecord);
  const auto fits
    = table.offset <= records.size() && size <= records.size() - table.offset;
  if (!fits) {
    throw CookedFormatError(CookedDefect::kTruncated,
      "Script declarations run into the string table");
  }
  const auto ends_at_strings = table.offset + size == records.size();
  if (!ends_at_strings) {
    throw CookedFormatError(CookedDefect::kSizeMismatch,
      "Script declarations do not end where the string table starts");
  }

  serio::ReadOnlyMemoryStream stream(
    records.subspan(table.offset, static_cast<size_t>(size)));
  serio::Reader reader(stream);
  auto packed = reader.ScopedAlignment(1);
  declarations.resize(table.count);
  for (auto& declaration : declarations) {
    if (!reader.ReadInto(declaration)) {
      throw CookedFormatError(CookedDefect::kInvalidValue,
        "Script declaration holds values its format does not "
        "define");
    }
  }
  return declarations;
}

auto DecodeScriptDeclarations(
  const std::span<const pak::scripting::ScriptDeclarationRecord> records,
  const DescriptorStrings& strings) -> ScriptDeclarations
{
  using pak::scripting::ScriptDeclarationRole;

  const auto name_of
    = [&strings](const pak::scripting::ScriptParamRecord& record) -> auto {
    const auto name = TryGetScriptParamKey(record, strings);
    if (!name) {
      throw std::invalid_argument(
        "script declaration has an empty or invalid name");
    }
    return std::string(*name);
  };
  const auto value_of
    = [&strings](const std::string& name,
        const pak::scripting::ScriptParamRecord& record) -> ScriptParam {
    auto value = ToScriptParam(record, strings);
    if (!value) {
      throw std::invalid_argument(
        "script declaration '" + name + "' has an invalid value");
    }
    return std::move(*value);
  };

  auto declarations = ScriptDeclarations {};
  // The list that the last message is in. Its values follow it.
  std::vector<ScriptMessage>* messages = nullptr;
  for (const auto& record : records) {
    auto name = name_of(record.value);
    switch (record.role) {
    case ScriptDeclarationRole::kParameter:
    case ScriptDeclarationRole::kState: {
      auto& values = record.role == ScriptDeclarationRole::kState
        ? declarations.state
        : declarations.params;
      auto value = value_of(name, record.value);
      values.emplace_back(std::move(name), std::move(value));
      messages = nullptr;
      break;
    }
    case ScriptDeclarationRole::kHears:
    case ScriptDeclarationRole::kSays:
      messages = record.role == ScriptDeclarationRole::kHears
        ? &declarations.hears
        : &declarations.says;
      messages->push_back({ .name = std::move(name), .values = {} });
      break;
    case ScriptDeclarationRole::kMessageValue: {
      if (messages == nullptr) {
        throw std::invalid_argument(
          "script declaration '" + name + "' belongs to no message");
      }
      auto value = value_of(name, record.value);
      messages->back().values.push_back({
        .name = std::move(name),
        .usual = std::move(value),
        .has_default = record.has_default != 0U,
      });
      break;
    }
    }
  }
  return declarations;
}

auto DecodeScriptParameters(
  const std::span<const pak::scripting::ScriptParamRecord> records,
  const DescriptorStrings& strings) -> ScriptParameters
{
  auto params = ScriptParameters {};
  params.reserve(records.size());
  for (const auto& record : records) {
    const auto key = TryGetScriptParamKey(record, strings);
    if (!key) {
      throw std::invalid_argument(
        "script parameter declaration has an empty or invalid key");
    }
    auto value = ToScriptParam(record, strings);
    if (!value) {
      throw std::invalid_argument(
        "script parameter '" + std::string(*key) + "' has an invalid value");
    }
    params.emplace_back(std::string(*key), std::move(*value));
  }
  return params;
}

auto MakeScriptParamRecord(const std::string_view key, const ScriptParam& value,
  DescriptorStringsBuilder& strings)
  -> std::optional<pak::scripting::ScriptParamRecord>
{
  using pak::scripting::ScriptParamType;

  const auto holds_nul
    = [](const std::string_view text) -> bool { return text.contains('\0'); };
  if (key.empty() || holds_nul(key)) {
    return std::nullopt;
  }
  if (const auto* text = std::get_if<std::string>(&value);
    text != nullptr && holds_nul(*text)) {
    return std::nullopt;
  }

  auto record = pak::scripting::ScriptParamRecord {};
  record.key_offset = strings.Add(key);

  auto& out = record.value;
  std::visit(
    [&record, &out, &strings](const auto& v) -> void {
      using T = std::decay_t<decltype(v)>;
      if constexpr (std::is_same_v<T, bool>) {
        record.type = ScriptParamType::kBool;
        out.as_bool = v ? uint8_t { 1U } : uint8_t { 0U };
      } else if constexpr (std::is_same_v<T, int32_t>) {
        record.type = ScriptParamType::kInt32;
        out.as_int32 = v;
      } else if constexpr (std::is_same_v<T, float>) {
        record.type = ScriptParamType::kFloat;
        out.as_float = v;
      } else if constexpr (std::is_same_v<T, std::string>) {
        record.type = ScriptParamType::kString;
        out.as_string_offset = strings.Add(v);
      } else if constexpr (std::is_same_v<T, Vec2>) {
        record.type = ScriptParamType::kVec2;
        out.as_vec[0] = v.x;
        out.as_vec[1] = v.y;
      } else if constexpr (std::is_same_v<T, Vec3>) {
        record.type = ScriptParamType::kVec3;
        out.as_vec[0] = v.x;
        out.as_vec[1] = v.y;
        out.as_vec[2] = v.z;
      } else if constexpr (std::is_same_v<T, Vec4>) {
        record.type = ScriptParamType::kVec4;
        out.as_vec[0] = v.x;
        out.as_vec[1] = v.y;
        out.as_vec[2] = v.z;
        out.as_vec[3] = v.w;
      } else if constexpr (std::is_same_v<T, ScriptAssetParam>) {
        record.type = ScriptParamType::kAsset;
        out.as_asset = { .key = v.key, .asset_type = v.asset_type };
      } else if constexpr (std::is_same_v<T, ScriptNodeParam>) {
        record.type = ScriptParamType::kNode;
        out.as_node = { .node_index = v.node_index, .node_path = v.node_path };
      }
    },
    value);
  return record;
}

static_assert(std::is_trivially_copyable_v<pak::scripting::ScriptAssetDesc>,
  "ScriptAssetDesc must be trivially copyable");

namespace {

  //! Refuses a name that is empty or stands in `items` twice.
  auto CheckNames(const std::ranges::forward_range auto& items,
    const std::string_view noun, const auto& name_of) -> void
  {
    auto names = std::set<std::string_view> {};
    for (const auto& item : items) {
      const std::string_view name = std::invoke(name_of, item);
      if (name.empty()) {
        throw std::invalid_argument(
          "script " + std::string(noun) + " declaration has an empty name");
      }
      if (!names.insert(name).second) {
        throw std::invalid_argument("script " + std::string(noun) + " '"
          + std::string(name) + "' is declared twice");
      }
    }
  }

} // namespace

ScriptAsset::ScriptAsset(AssetKey asset_key,
  pak::scripting::ScriptAssetDesc desc, ScriptDeclarations declarations,
  std::string external_source_path, SourceOrigin source_origin)
  : Asset(asset_key, source_origin)
  , desc_(desc)
  , declarations_(std::move(declarations))
  , external_source_path_(std::move(external_source_path))
{
  const auto first
    = [](const auto& entry) -> const std::string& { return entry.first; };
  CheckNames(declarations_.params, "parameter", first);
  CheckNames(declarations_.state, "state", first);
  for (const auto* const messages :
    { &declarations_.hears, &declarations_.says }) {
    CheckNames(*messages, "message", &ScriptMessage::name);
    for (const auto& message : *messages) {
      CheckNames(message.values, "message value", &ScriptMessageValue::name);
    }
  }
}

auto ScriptAsset::WithDeclarations(ScriptDeclarations declarations) const
  -> std::shared_ptr<ScriptAsset>
{
  auto asset = std::make_shared<ScriptAsset>(GetAssetKey(), desc_,
    std::move(declarations), external_source_path_, GetSourceOrigin());
  asset->SetAssetName(std::string { GetAssetName() });
  return asset;
}

auto ScriptAsset::GetExternalSourcePath() const -> std::string_view
{
  if (const auto path = TryGetExternalSourcePath()) {
    return *path;
  }
  throw std::out_of_range("ScriptAsset external source path is not set");
}

auto ScriptAsset::HasParameter(std::string_view key) const noexcept -> bool
{
  return TryGetParameter(key).has_value();
}

auto ScriptAsset::TryGetParameter(std::string_view key) const noexcept
  -> std::optional<std::reference_wrapper<const ScriptParam>>
{
  const auto& params = declarations_.params;
  const auto it = std::ranges::find(params, key,
    [](const auto& entry) -> std::string_view { return entry.first; });
  if (it != params.end()) {
    return std::cref(it->second);
  }
  return std::nullopt;
}

auto ScriptAsset::GetParameter(std::string_view key) const -> const ScriptParam&
{
  if (const auto value = TryGetParameter(key)) {
    return value->get();
  }
  throw std::out_of_range(
    "ScriptAsset parameter '" + std::string(key) + "' was not found");
}

} // namespace oxygen::data
