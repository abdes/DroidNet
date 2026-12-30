//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/Analysis/api_export.h>

namespace oxygen::scripting {

//! How deep a script analysis goes; each level includes the ones before it.
enum class AnalysisLevel : uint8_t {
  //! Parse, extract what `oxygen.script` declares, and check that the script
  //! uses it as it declares it.
  kDeclarations = 0,
  //! Also run the Luau linter (S04xx).
  kLint = 1,
  //! Also type-check against the Oxygen API definitions (S05xx).
  kTypes = 2,
};

//! One value a script declares, with its authoring hints: a parameter, a
//! state, or a value of a message.
/*!
 `default_value` holds the alternative of the declared type. It is the
 authored default, or the type's zero value when none is authored. Asset and
 node parameters have no default: an asset value carries only its declared
 kind (`ScriptAssetParam::asset_type`) with a nil key, and a node value is
 unset.

 Hints are tools data: they shape editor fields and are not cooked.
*/
struct ScriptParamDeclaration {
  std::string name;
  data::pak::scripting::ScriptParamType type
    = data::pak::scripting::ScriptParamType::kNone;
  data::ScriptParam default_value;
  //! Whether the script gives the default itself.
  bool has_default = false;

  std::optional<double> min;
  std::optional<double> max;
  std::optional<double> step;
  std::string unit;
  std::string description;
  std::vector<std::string> options;
  bool color = false;

  //! Span of the parameter name in its declaration.
  SourceSpan span;
};

//! A message that a script hears or says, with the values that belong to it.
struct ScriptMessageDeclaration {
  std::string name;
  std::vector<ScriptParamDeclaration> values;

  //! Span of the message name in its declaration.
  SourceSpan span;
};

//! What the scripts of a project declare. A tool that has all of them can have
//! a script checked against it.
struct DeclaredNames {
  std::vector<std::string> hears;
  std::vector<std::string> says;
  std::vector<std::string> state;
};

//! Input of one script analysis.
struct ScriptAnalysisRequest {
  //! Virtual or project-relative path used in diagnostic spans.
  std::string_view source_name;
  std::span<const std::byte> source;
  AnalysisLevel level = AnalysisLevel::kDeclarations;
  //! Luau definitions of the `oxygen` API (the generated `oxygen.d.luau`).
  //! Required by `kTypes`; without them type checking runs as `kLint`, where
  //! `oxygen` is untyped.
  std::string_view type_definitions;
  //! Without them, what a script says to others is not checked: another script
  //! can declare it.
  observer_ptr<const DeclaredNames> known_names;
};

//! Result of one script analysis.
struct ScriptAnalysis {
  //! True when the script contains an `oxygen.script` declaration. A script
  //! without one (a module other scripts load) declares no parameters.
  bool has_declaration = false;
  //! Declared parameters, in declaration order. This and the next three are
  //! empty when the declaration has errors.
  std::vector<ScriptParamDeclaration> declarations;
  //! What others can see of the script, and only it can change.
  std::vector<ScriptParamDeclaration> state;
  //! What others can tell the script. It has a function `on_<name>` for each.
  std::vector<ScriptMessageDeclaration> hears;
  //! What the script tells about itself.
  std::vector<ScriptMessageDeclaration> says;
  std::vector<ScriptDiagnostic> diagnostics;

  //! True when any diagnostic is an error.
  OXGN_SCAN_NDAPI auto HasErrors() const noexcept -> bool;

  //! What a cooked script holds of it: all but the hints.
  OXGN_SCAN_NDAPI auto Declared() const -> data::ScriptDeclarations;
};

//! One of the scripts of a node.
struct ScriptOfNode {
  //! How a person knows the script, for messages.
  std::string_view name;
  //! The names of the state that it declares.
  std::vector<std::string_view> state;
};

//! Reads a script's declarations and problems without running it.
/*!
 Parses Luau source with the Luau AST and validates the script's
 `oxygen.script { ... }` declaration against the declaration rules: one
 top-level declaration assigned to a local the chunk returns, literal field
 values only, and types, defaults and hints that agree. Every violation is a
 diagnostic with a source span.

 `kLint` adds the Luau linter's warnings and `kTypes` the Luau type checker's
 errors, in non-strict mode unless the script opts in with `--!strict`. Both
 run only when the script parses. The cooker, the compile
 service and the editor use this one analyzer, so all of them report the
 same declarations and diagnostics.

 The analyzer is stateless and safe to use from several threads.
*/
class ScriptAnalyzer final {
public:
  //! Analyzes one script.
  OXGN_SCAN_NDAPI auto Analyze(const ScriptAnalysisRequest& request) const
    -> ScriptAnalysis;

  //! Whether these scripts can be on one node: one `kStateDeclaredTwice` for
  //! each script that declares a state of a script before it.
  OXGN_SCAN_NDAPI auto AnalyzeNode(std::span<const ScriptOfNode> scripts) const
    -> std::vector<ScriptDiagnostic>;
};

} // namespace oxygen::scripting
