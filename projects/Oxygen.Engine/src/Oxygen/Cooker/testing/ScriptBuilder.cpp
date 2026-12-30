//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Content/Loaders/ScriptLoader.h>
#include <Oxygen/Cooker/Import/Internal/AssetReferenceBuilder.h>
#include <Oxygen/Cooker/testing/ProductLoad.h>
#include <Oxygen/Cooker/testing/ScriptBuilder.h>
#include <Oxygen/Core/Meta/Data/ResourceIndex.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/DescriptorHash.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Data/ScriptEncoder.h>

namespace oxygen::cooker::testing {

namespace {

  namespace scripting = data::pak::scripting;

  //! The descriptor and its references, encoded together: the payload
  //! fields name the references' rows.
  struct Encoded final {
    std::vector<std::byte> bytes;
    data::AssetReferences references;
  };

  auto Encode(const std::string& name,
    const std::optional<ResourceIndexT> bytecode,
    const std::optional<ResourceIndexT> source,
    const std::string& external_source, const scripting::ScriptAssetFlags flags,
    const data::ScriptDeclarations& declarations) -> Encoded
  {
    auto content = data::ScriptContent {};
    content.record.flags = flags;
    content.record.header.name_offset = content.strings.Add(name);
    // The cook binds the bytecode first, then the source.
    auto references = content::import::AssetReferenceBuilder {};
    if (bytecode.has_value()) {
      content.record.bytecode_resource_index
        = references.AddResource(data::ResourceKind::kScript, *bytecode);
    }
    if (source.has_value()) {
      content.record.source_resource_index
        = references.AddResource(data::ResourceKind::kScript, *source);
    }
    auto rows = data::EncodeScriptDeclarations(declarations, content.strings);
    if (!rows.has_value()) {
      auto message = std::string { "the script '" };
      message.append(name).append("' has an invalid declaration '");
      message.append(rows.error()).append("'");
      throw std::invalid_argument(message);
    }
    content.declarations = std::move(*rows);
    if (!external_source.empty()) {
      content.record.external_source_path_offset
        = content.strings.Add(external_source);
    }
    auto encoded = Encoded {
      .bytes = data::EncodeScript(content),
      .references = std::move(references).Build(),
    };
    data::StampDescriptorHash(encoded.bytes);
    return encoded;
  }

} // namespace

ScriptBuilder::ScriptBuilder(const std::string_view name)
  : name_(name)
{
}

auto ScriptBuilder::Bytecode(const ResourceIndexT row) -> ScriptBuilder&
{
  bytecode_ = row;
  return *this;
}

auto ScriptBuilder::Source(const ResourceIndexT row) -> ScriptBuilder&
{
  source_ = row;
  return *this;
}

auto ScriptBuilder::ExternalSource(std::string mount_path) -> ScriptBuilder&
{
  external_source_ = std::move(mount_path);
  return *this;
}

auto ScriptBuilder::Flags(const scripting::ScriptAssetFlags flags)
  -> ScriptBuilder&
{
  flags_ = flags;
  return *this;
}

auto ScriptBuilder::Parameters(data::ScriptParameters parameters)
  -> ScriptBuilder&
{
  declarations_.params = std::move(parameters);
  return *this;
}

auto ScriptBuilder::Declarations(data::ScriptDeclarations declarations)
  -> ScriptBuilder&
{
  declarations_ = std::move(declarations);
  return *this;
}

auto ScriptBuilder::Bytes() const -> std::vector<std::byte>
{
  auto encoded = Encode(
    name_, bytecode_, source_, external_source_, flags_, declarations_);
  detail::CheckWithLoader("script '" + name_ + "'", encoded.bytes,
    encoded.references, content::loaders::LoadScriptAsset);
  return std::move(encoded.bytes);
}

auto ScriptBuilder::References() const -> data::AssetReferences
{
  return Encode(
    name_, bytecode_, source_, external_source_, flags_, declarations_)
    .references;
}

} // namespace oxygen::cooker::testing
