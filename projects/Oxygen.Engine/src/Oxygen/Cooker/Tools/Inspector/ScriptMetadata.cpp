//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <exception>
#include <expected>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "ScriptMetadata.h"
#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Base/NoStd.h>
#include <Oxygen/Clap/Fluent/CommandBuilder.h>
#include <Oxygen/Clap/Fluent/DSL.h>
#include <Oxygen/Clap/Option.h>
#include <Oxygen/Content/LoaderContext.h>
#include <Oxygen/Content/Loaders/ScriptLoader.h>
#include <Oxygen/Cooker/Cooked/CookedContent.h>
#include <Oxygen/Cooker/Cooked/CookerStorage.h>
#include <Oxygen/Cooker/Tools/Common/ToolCommand.h>
#include <Oxygen/Cooker/Tools/Inspector/InspectorReport.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Serio/MemoryStream.h>
#include <Oxygen/Serio/Reader.h>

namespace oxygen::content::inspection {

namespace {

  //! One declared value: its name, type, and the default or asset kind the
  //! cooked declaration carries. Nodes have neither.
  auto ToJson(const std::string& name, const data::ScriptParam& declared)
    -> nlohmann::json
  {
    using nlohmann::json;
    auto row = json {
      { "name", name },
    };
    std::visit(
      [&row]<typename T>(const T& value) -> void {
        if constexpr (std::is_same_v<T, bool>) {
          row["type"] = "bool";
          row["default"] = value;
        } else if constexpr (std::is_same_v<T, int32_t>) {
          row["type"] = "int32";
          row["default"] = value;
        } else if constexpr (std::is_same_v<T, float>) {
          row["type"] = "float";
          row["default"] = value;
        } else if constexpr (std::is_same_v<T, std::string>) {
          row["type"] = "string";
          row["default"] = value;
        } else if constexpr (std::is_same_v<T, Vec2>) {
          row["type"] = "vec2";
          row["default"] = json::array({ value.x, value.y });
        } else if constexpr (std::is_same_v<T, Vec3>) {
          row["type"] = "vec3";
          row["default"] = json::array({ value.x, value.y, value.z });
        } else if constexpr (std::is_same_v<T, Vec4>) {
          row["type"] = "vec4";
          row["default"] = json::array({ value.x, value.y, value.z, value.w });
        } else if constexpr (std::is_same_v<T, data::ScriptAssetParam>) {
          row["type"] = "asset";
          row["asset_type"] = static_cast<uint8_t>(value.asset_type);
        } else {
          static_assert(std::is_same_v<T, data::ScriptNodeParam>);
          row["type"] = "node";
        }
      },
      declared);
    return row;
  }

  auto ToJson(const data::ScriptParameters& values) -> nlohmann::json
  {
    auto rows = nlohmann::json::array();
    for (const auto& [name, value] : values) {
      rows.push_back(ToJson(name, value));
    }
    return rows;
  }

  //! Messages, each with its values. A value that must be given says so, and
  //! has no default.
  auto ToJson(const std::vector<data::ScriptMessage>& messages)
    -> nlohmann::json
  {
    using nlohmann::json;
    auto rows = json::array();
    for (const auto& message : messages) {
      auto values = json::array();
      for (const auto& value : message.values) {
        auto row = ToJson(value.name, value.usual);
        row["required"] = !value.has_default;
        if (!value.has_default) {
          row.erase("default");
        }
        values.push_back(std::move(row));
      }
      rows.push_back({
        { "name", message.name },
        { "values", std::move(values) },
      });
    }
    return rows;
  }

} // namespace

auto BuildScriptMetadataCommand(ScriptMetadataOptions& options)
  -> std::shared_ptr<clap::Command>
{
  auto root = clap::Option::Positional("cooked_root")
                .About("Loose cooked root directory")
                .Required()
                .WithValue<std::string>()
                .StoreTo(&options.cooked_root)
                .Build();
  auto output = clap::Option::WithKey("output")
                  .Long("output")
                  .About("Destination JSON script declarations")
                  .Required()
                  .WithValue<std::string>()
                  .StoreTo(&options.output)
                  .Build();
  auto virtual_path = clap::Option::WithKey("virtual-path")
                        .Long("virtual-path")
                        .About("Inspect only this native script virtual path")
                        .WithValue<std::string>()
                        .StoreTo(&options.virtual_path)
                        .Build();
  return clap::CommandBuilder("scripts")
    .About("Inspect what cooked scripts declare.")
    .WithPositionalArguments(root)
    .WithOption(std::move(output))
    .WithOption(std::move(virtual_path));
}

auto RunScriptMetadataReport(const ScriptMetadataOptions& options)
  -> toolkit::ToolResult
{
  using nlohmann::json;
  const auto target = PrepareReport({
    .cooked_root = options.cooked_root,
    .output = options.output,
  });
  if (!target) {
    return std::unexpected(target.error());
  }
  const auto content
    = cooked::CookedContent::Open(cooked::RealCookerStorage(), target->root);
  auto scripts = json::array();
  auto failures = std::vector<std::string> {};
  for (const auto& entry : content.Assets()) {
    if (entry.type != data::AssetType::kScript) {
      continue;
    }
    if (!options.virtual_path.empty()
      && entry.virtual_path != options.virtual_path) {
      continue;
    }
    auto row = json {
      { "virtual_path", entry.virtual_path },
      { "asset_key", nostd::to_string(entry.key) },
      { "complete", false },
      { "parameters", json::array() },
      { "state", json::array() },
      { "hears", json::array() },
      { "says", json::array() },
    };
    try {
      const auto bytes = content.Descriptor(entry.key);
      if (bytes.size() != entry.descriptor_size.get()) {
        throw std::runtime_error(
          "Script descriptor size does not match its index entry.");
      }
      serio::ReadOnlyMemoryStream stream(bytes);
      serio::Reader reader(stream);
      const LoaderContext context {
        .current_asset_key = entry.key,
        .desc_reader = &reader,
        .work_offline = true,
        .parse_only = true,
      };
      const auto script = loaders::LoadScriptAsset(context);
      const auto& declarations = script->Declarations();
      row.at("parameters") = ToJson(declarations.params);
      row.at("state") = ToJson(declarations.state);
      row.at("hears") = ToJson(declarations.hears);
      row.at("says") = ToJson(declarations.says);
      row.at("complete") = true;
    } catch (const std::exception& error) {
      row["diagnostic"] = error.what();
      failures.push_back(RowFailure("script", entry, error));
    }
    scripts.push_back(std::move(row));
  }
  const auto report = json {
    { "schema_version", kScriptMetadataSchemaVersion },
    { "complete", failures.empty() },
    { "scripts", std::move(scripts) },
  };
  return PublishRowReport(target->output, report, failures);
}

} // namespace oxygen::content::inspection
