//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstring>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Luau/Allocator.h>
#include <Luau/Lexer.h>
#include <Luau/ParseResult.h>
#include <Luau/Parser.h>
#include <fmt/format.h>

#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scripting/Analysis/DeclarationExtractor.h>
#include <Oxygen/Scripting/Analysis/DeclarationUse.h>
#include <Oxygen/Scripting/Analysis/DiagnosticCatalog.h>
#include <Oxygen/Scripting/Analysis/LuauChecks.h>
#include <Oxygen/Scripting/Analysis/ScriptAnalyzer.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>

namespace oxygen::scripting {

auto ScriptAnalysis::HasErrors() const noexcept -> bool
{
  return std::ranges::any_of(
    diagnostics, [](const ScriptDiagnostic& diagnostic) -> bool {
      return diagnostic.severity == DiagnosticSeverity::kError;
    });
}

auto ScriptAnalysis::Declared() const -> data::ScriptDeclarations
{
  const auto values_of
    = [](const std::vector<ScriptParamDeclaration>& declared) -> auto {
    auto values = data::ScriptParameters {};
    values.reserve(declared.size());
    for (const auto& value : declared) {
      values.emplace_back(value.name, value.default_value);
    }
    return values;
  };
  const auto messages_of
    = [](const std::vector<ScriptMessageDeclaration>& declared) -> auto {
    auto messages = std::vector<data::ScriptMessage> {};
    messages.reserve(declared.size());
    for (const auto& message : declared) {
      auto& added = messages.emplace_back();
      added.name = message.name;
      for (const auto& value : message.values) {
        added.values.push_back({
          .name = value.name,
          .usual = value.default_value,
          .has_default = value.has_default,
        });
      }
    }
    return messages;
  };
  return {
    .params = values_of(declarations),
    .state = values_of(state),
    .hears = messages_of(hears),
    .says = messages_of(says),
  };
}

auto ScriptAnalyzer::Analyze(const ScriptAnalysisRequest& request) const
  -> ScriptAnalysis
{
  auto source = std::string(request.source.size(), '\0');
  if (!request.source.empty()) {
    std::memcpy(source.data(), request.source.data(), request.source.size());
  }

  auto allocator = Luau::Allocator {};
  auto names = Luau::AstNameTable(allocator);
  const auto parsed
    = Luau::Parser::parse(source.data(), source.size(), names, allocator);

  auto analysis = ScriptAnalysis {};
  if (!parsed.errors.empty()) {
    // A chunk with syntax errors has no reliable declaration.
    for (const auto& error : parsed.errors) {
      analysis.diagnostics.push_back(
        detail::ToSyntaxDiagnostic(request.source_name, error));
    }
    return analysis;
  }

  auto extracted = detail::ExtractDeclarations(
    *parsed.root, request.source_name, analysis.diagnostics);
  if (extracted.has_declaration
    && (extracted.script != nullptr || request.known_names != nullptr)) {
    detail::CheckDeclarationUse(*parsed.root, request.source_name, extracted,
      request.known_names, analysis.diagnostics);
  }
  const auto found_before = analysis.diagnostics;
  analysis.has_declaration = extracted.has_declaration;
  analysis.declarations = std::move(extracted.params);
  analysis.state = std::move(extracted.state);
  analysis.hears = std::move(extracted.hears);
  analysis.says = std::move(extracted.says);

  if (request.level >= AnalysisLevel::kLint) {
    detail::RunLuauChecks(
      detail::LuauCheckRequest {
        .source_name = request.source_name,
        .source = source,
        .type_definitions = request.type_definitions,
        .check_types = request.level >= AnalysisLevel::kTypes,
      },
      analysis.diagnostics);
    // Luau reports some of the same mistakes in its own words.
    std::erase_if(analysis.diagnostics,
      [&found_before](const ScriptDiagnostic& diagnostic) -> bool {
        const auto span = diagnostic.PrimarySpan();
        return FamilyOf(diagnostic.code) == DiagnosticFamily::kTypes && span
          && std::ranges::any_of(
            found_before, [&span](const ScriptDiagnostic& earlier) -> bool {
              return earlier.PrimarySpan() == span;
            });
      });
  }
  return analysis;
}

auto ScriptAnalyzer::AnalyzeNode(
  const std::span<const ScriptOfNode> scripts) const
  -> std::vector<ScriptDiagnostic>
{
  auto diagnostics = std::vector<ScriptDiagnostic> {};
  auto owners = std::map<std::string_view, std::string_view> {};
  for (const auto& script : scripts) {
    for (const auto name : script.state) {
      const auto [owner, is_new] = owners.try_emplace(name, script.name);
      if (is_new) {
        continue;
      }
      diagnostics.push_back(ScriptDiagnostic {
        .severity = DiagnosticSeverity::kError,
        .code = DiagnosticCode::kStateDeclaredTwice,
        .message
        = fmt::format("`{}` cannot be on this node: `{}` declares the state "
                      "`{}` already",
          script.name, owner->second, name),
        .labels = {},
        .notes = {},
        .help = Suggestion {
          .message = "rename one of them, or remove one of the scripts",
          .span = std::nullopt,
          .replacement = std::nullopt,
        },
        .slot = std::nullopt,
      });
    }
  }
  return diagnostics;
}

} // namespace oxygen::scripting
