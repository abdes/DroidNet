//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Luau/BuiltinDefinitions.h>
#include <Luau/ConfigResolver.h>
#include <Luau/Error.h>
#include <Luau/FileResolver.h>
#include <Luau/Frontend.h>
#include <Luau/LinterConfig.h>
#include <Luau/Module.h>
#include <Luau/ParseOptions.h>
#include <Luau/Scope.h>
#include <Luau/ToString.h>
#include <Luau/Type.h>
#include <Luau/TypeArena.h>
#include <Luau/TypeFwd.h>
#include <fmt/format.h>

#include <Oxygen/Scripting/Analysis/ApiUse.h>
#include <Oxygen/Scripting/Analysis/DeclarationExtractor.h>
#include <Oxygen/Scripting/Analysis/LuauChecks.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/Analysis/ScriptGlobals.h>
#include <Oxygen/Scripting/Analysis/SimilarName.h>

namespace oxygen::scripting::detail {

namespace {

  //! Declares the API untyped, so linting alone does not report `oxygen` as
  //! an unknown global.
  constexpr std::string_view kUntypedDefinitions = "declare oxygen: any\n";

  constexpr uint16_t kLintCodeBase = 400;

  // A Luau upgrade that adds lint codes must catalog them (S04xx).
  static_assert(Luau::LintWarning::Code__Count == 30);

  //! Serves the one script being checked; `require` is not followed.
  class SingleSourceResolver final : public Luau::FileResolver {
  public:
    SingleSourceResolver(std::string name, std::string source)
      : name_(std::move(name))
      , source_(std::move(source))
    {
    }

    auto readSource(const Luau::ModuleName& name)
      -> std::optional<Luau::SourceCode> override
    {
      if (name != name_) {
        return std::nullopt;
      }
      return Luau::SourceCode {
        .source = source_,
        .type = Luau::SourceCode::Module,
      };
    }

  private:
    std::string name_;
    std::string source_;
  };

  //! One line, lower case first letter, no trailing period; further lines of
  //! a Luau message become notes.
  auto SplitMessage(const std::string& text)
    -> std::pair<std::string, std::vector<std::string>>
  {
    auto lines = std::vector<std::string> {};
    auto start = std::size_t { 0 };
    while (start <= text.size()) {
      const auto end = text.find('\n', start);
      auto line = text.substr(
        start, end == std::string::npos ? std::string::npos : end - start);
      while (!line.empty()
        && std::isspace(static_cast<unsigned char>(line.back())) != 0) {
        line.pop_back();
      }
      if (!line.empty()) {
        lines.push_back(std::move(line));
      }
      if (end == std::string::npos) {
        break;
      }
      start = end + 1;
    }
    if (lines.empty()) {
      return { "type error", {} };
    }
    auto message = std::move(lines.front());
    if (message.size() > 1
      && std::isupper(static_cast<unsigned char>(message[0])) != 0
      && std::islower(static_cast<unsigned char>(message[1])) != 0) {
      message[0] = static_cast<char>(
        std::tolower(static_cast<unsigned char>(message[0])));
    }
    if (!message.empty() && message.back() == '.') {
      message.pop_back();
    }
    lines.erase(lines.begin());
    return { std::move(message), std::move(lines) };
  }

  auto MakeDiagnostic(const std::string_view source_name,
    const DiagnosticSeverity severity, const DiagnosticCode code,
    const std::string& text, const Luau::Location& location) -> ScriptDiagnostic
  {
    auto [message, notes] = SplitMessage(text);
    return ScriptDiagnostic {
      .severity = severity,
      .code = code,
      .message = std::move(message),
      .labels = {
        DiagnosticLabel {
          .span = ToSpan(source_name, location),
          .message = {},
          .primary = true,
        },
      },
      .notes = std::move(notes),
      .help = std::nullopt,
      .slot = std::nullopt,
    };
  }

  struct TypeErrorKind {
    DiagnosticCode code = DiagnosticCode::kTypeError;
    DiagnosticSeverity severity = DiagnosticSeverity::kError;
  };

  auto Classify(const Luau::TypeError& error) -> TypeErrorKind
  {
    using Luau::get;
    if (get<Luau::TypeMismatch>(error) != nullptr
      || get<Luau::TypePackMismatch>(error) != nullptr) {
      return { .code = DiagnosticCode::kTypeMismatch };
    }
    if (get<Luau::UnknownSymbol>(error) != nullptr) {
      return { .code = DiagnosticCode::kUnknownGlobal };
    }
    if (get<Luau::UnknownProperty>(error) != nullptr
      || get<Luau::UnknownPropButFoundLikeProp>(error) != nullptr
      || get<Luau::MissingUnionProperty>(error) != nullptr) {
      return { .code = DiagnosticCode::kUnknownMember };
    }
    if (get<Luau::CountMismatch>(error) != nullptr) {
      return { .code = DiagnosticCode::kArgumentCountMismatch };
    }
    if (get<Luau::CannotCallNonFunction>(error) != nullptr) {
      return { .code = DiagnosticCode::kNotCallable };
    }
    if (get<Luau::OptionalValueAccess>(error) != nullptr) {
      return { .code = DiagnosticCode::kOptionalValueAccess };
    }
    if (get<Luau::DeprecatedApiUsed>(error) != nullptr) {
      return {
        .code = DiagnosticCode::kDeprecatedApi,
        .severity = DiagnosticSeverity::kWarning,
      };
    }
    if (get<Luau::UnknownRequire>(error) != nullptr
      || get<Luau::IllegalRequire>(error) != nullptr) {
      return {
        .code = DiagnosticCode::kUnsupportedRequire,
        .severity = DiagnosticSeverity::kWarning,
      };
    }
    if (get<Luau::CodeTooComplex>(error) != nullptr
      || get<Luau::UnificationTooComplex>(error) != nullptr
      || get<Luau::NormalizationTooComplex>(error) != nullptr) {
      return {
        .code = DiagnosticCode::kTypeCheckIncomplete,
        .severity = DiagnosticSeverity::kWarning,
      };
    }
    return {};
  }

  auto LintCode(const Luau::LintWarning::Code code) -> DiagnosticCode
  {
    if (code <= Luau::LintWarning::Code_Unknown
      || code >= Luau::LintWarning::Code__Count) {
      return DiagnosticCode::kLintUnknown;
    }
    return static_cast<DiagnosticCode>(
      kLintCodeBase + static_cast<uint16_t>(code));
  }

  //! Says how to correct a name that nobody knows. A tool can do it when there
  //! is something to put in its place.
  auto AddNameHelp(ScriptDiagnostic& diagnostic, const std::string_view similar,
    const std::string_view replacement) -> void
  {
    if (similar.empty()) {
      diagnostic.help = Suggestion {
        .message = "check the spelling against the Oxygen API in "
                   "`Types/oxygen.d.luau`",
        .span = std::nullopt,
        .replacement = std::nullopt,
      };
      return;
    }
    diagnostic.help = Suggestion {
      .message = fmt::format("did you mean `{}`?", similar),
      .span = diagnostic.labels.front().span,
      .replacement = std::string(replacement),
    };
  }

  //! Leaves only the globals that a script has when it runs.
  auto RemoveOtherGlobals(Luau::Scope& globals) -> void
  {
    std::erase_if(globals.bindings, [](const auto& binding) -> bool {
      const auto name = std::string_view(binding.first.c_str());
      // `require` has a diagnostic of its own.
      return name != "require" && !std::ranges::contains(kScriptGlobals, name);
    });
  }

  //! Checks each script strictly, and returns whether it asks for that itself.
  /*!
   In a script that is not strict, Luau does not look for members that do not
   exist. So all are checked in the same way, and it is decided afterwards what
   is said.
  */
  auto CheckStrictly(Luau::Frontend& frontend, const std::string& name) -> bool
  {
    frontend.parse(name);
    auto* const script = frontend.getSourceModule(name);
    if (script == nullptr || script->mode == Luau::Mode::NoCheck) {
      return false;
    }
    const bool is_strict = script->mode == Luau::Mode::Strict;
    script->mode = Luau::Mode::Strict;
    return is_strict;
  }

  //! A member that an error is about, or nothing.
  struct WrongMember {
    Luau::TypeId owner;
    std::string name;
  };
  auto MemberOf(const Luau::TypeError& error) -> std::optional<WrongMember>
  {
    if (const auto* const unknown = Luau::get<Luau::UnknownProperty>(error)) {
      return WrongMember { .owner = unknown->table, .name = unknown->key };
    }
    if (const auto* const access
      = Luau::get<Luau::PropertyAccessViolation>(error)) {
      return WrongMember { .owner = access->table, .name = access->key };
    }
    return std::nullopt;
  }

  //! The name that may be meant by a global that no script has.
  auto SimilarGlobal(const std::string_view name) -> std::string
  {
    auto known = std::vector<std::string_view> { "oxygen" };
    known.insert(known.end(), kScriptGlobals.begin(), kScriptGlobals.end());
    return std::string(FindSimilarName(name, known));
  }

  //! Points at the name of a member that does not exist, and says which one may
  //! be meant. False when it exists, or nobody knows the members.
  auto DescribeUnknownMember(ScriptDiagnostic& diagnostic,
    const std::string_view source_name, const ApiUse& api_use,
    const Luau::Location& error, const WrongMember& member) -> bool
  {
    const auto known = MembersOf(member.owner);
    if (known.empty() || std::ranges::contains(known, member.name)) {
      return false;
    }
    // Luau calls a member read-only that does not exist, when it is set.
    diagnostic.code = DiagnosticCode::kUnknownMember;
    diagnostic.message = fmt::format("'{}' is not a member of '{}'",
      member.name, Luau::toString(member.owner));
    auto similar = std::string {};
    // Without the place of the name, nothing can be put there.
    if (const auto written = api_use.FindMemberName(error, member.name)) {
      diagnostic.labels.front().span = ToSpan(source_name, *written);
      similar = FindSimilarName(member.name, known);
    }
    AddNameHelp(diagnostic, similar, similar);
    return true;
  }

  auto DescribeError(const std::string_view source_name, const ApiUse& api_use,
    const Luau::TypeError& error) -> ScriptDiagnostic
  {
    const auto kind = Classify(error);
    auto diagnostic = MakeDiagnostic(source_name, kind.severity, kind.code,
      Luau::toString(error), error.location);
    if (const auto* const global = Luau::get<Luau::UnknownSymbol>(error)) {
      // The names of types are others than those of values.
      const auto similar = global->context == Luau::UnknownSymbol::Binding
        ? SimilarGlobal(global->name)
        : std::string {};
      AddNameHelp(diagnostic, similar, similar);
      return diagnostic;
    }
    const auto member = MemberOf(error);
    const bool is_described = member
      && DescribeUnknownMember(
        diagnostic, source_name, api_use, error.location, *member);
    if (!is_described && diagnostic.code == DiagnosticCode::kUnknownMember) {
      AddNameHelp(diagnostic, {}, {});
    }
    return diagnostic;
  }

} // namespace

auto RunLuauChecks(const LuauCheckRequest& request,
  std::vector<ScriptDiagnostic>& diagnostics) -> void
{
  const auto check_types
    = request.check_types && !request.type_definitions.empty();
  auto module_name = std::string(request.source_name);
  auto resolver
    = SingleSourceResolver(module_name, std::string(request.source));

  auto config_resolver = Luau::NullConfigResolver {};
  config_resolver.defaultConfig.enabledLint.setDefaults();
  if (check_types) {
    // The type checker reports unknown globals with their types.
    config_resolver.defaultConfig.enabledLint.disableWarning(
      Luau::LintWarning::Code_UnknownGlobal);
  }

  auto options = Luau::FrontendOptions {};
  options.runLintChecks = true;
  options.retainFullTypeGraphs = check_types;
  auto frontend = Luau::Frontend(
    Luau::SolverMode::New, &resolver, &config_resolver, options);
  Luau::registerBuiltinGlobals(frontend, frontend.globals);
  RemoveOtherGlobals(*frontend.globals.globalScope);

  const auto definitions
    = check_types ? request.type_definitions : kUntypedDefinitions;
  const auto loaded = frontend.loadDefinitionFile(frontend.globals,
    frontend.globals.globalScope, definitions, kApiDefinitions, false, false);
  Luau::freeze(frontend.globals.globalTypes);
  if (!loaded.success) {
    auto diagnostic = ScriptDiagnostic {
      .severity = DiagnosticSeverity::kWarning,
      .code = DiagnosticCode::kTypeCheckIncomplete,
      .message = "the oxygen type definitions could not be loaded",
      .labels = {},
      .notes = {},
      .help = std::nullopt,
      .slot = std::nullopt,
    };
    for (const auto& error : loaded.parseResult.errors) {
      diagnostic.notes.push_back(error.getMessage());
    }
    if (loaded.module != nullptr) {
      for (const auto& error : loaded.module->errors) {
        diagnostic.notes.push_back(Luau::toString(error));
      }
    }
    diagnostics.push_back(std::move(diagnostic));
    return;
  }

  const bool is_strict = CheckStrictly(frontend, module_name);
  const auto result = frontend.check(module_name);

  for (const auto& warning : result.lintResult.errors) {
    diagnostics.push_back(
      MakeDiagnostic(request.source_name, DiagnosticSeverity::kError,
        LintCode(warning.code), warning.text, warning.location));
  }
  for (const auto& warning : result.lintResult.warnings) {
    diagnostics.push_back(
      MakeDiagnostic(request.source_name, DiagnosticSeverity::kWarning,
        LintCode(warning.code), warning.text, warning.location));
  }

  if (!check_types) {
    return;
  }
  const auto module = frontend.moduleResolver.getModule(module_name);
  const auto* const script = frontend.getSourceModule(module_name);
  if (module != nullptr && script != nullptr && script->root != nullptr) {
    const auto api_use = ApiUse(*module, *script->root);
    for (const auto& error : result.errors) {
      const bool is_said = error.moduleName == module_name
        && (is_strict || api_use.IsCertain(error));
      if (is_said) {
        diagnostics.push_back(
          DescribeError(request.source_name, api_use, error));
      }
    }
    for (const auto& setting : api_use.UnknownSettings()) {
      auto diagnostic = MakeDiagnostic(request.source_name,
        DiagnosticSeverity::kError, DiagnosticCode::kUnknownMember,
        fmt::format("'{}' is not a setting here", setting.name),
        setting.location);
      AddNameHelp(diagnostic, setting.similar, setting.replacement);
      diagnostics.push_back(std::move(diagnostic));
    }
  }
  if (!result.timeoutHits.empty()) {
    diagnostics.push_back(ScriptDiagnostic {
      .severity = DiagnosticSeverity::kWarning,
      .code = DiagnosticCode::kTypeCheckIncomplete,
      .message = "type checking timed out",
      .labels = {},
      .notes = {},
      .help = std::nullopt,
      .slot = std::nullopt,
    });
  }
}

} // namespace oxygen::scripting::detail
