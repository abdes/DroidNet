//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string_view>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Scripting/Analysis/DeclarationExtractor.h>
#include <Oxygen/Scripting/Analysis/ScriptAnalyzer.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>

namespace Luau {
// NOLINTNEXTLINE(cppcoreguidelines-virtual-class-destructor): of Luau.
class AstStatBlock;
} // namespace Luau

namespace oxygen::scripting::detail {

//! Checks that a script uses what it declares: its state, the messages that it
//! says, and the values of those that it hears.
/*!
 Luau does not know them. It takes a message for any text, and lets a script
 set a state that it has not declared.

 With `known`, the names that the scripts of a project declare, it also checks
 what the script tells others, listens to and reads of them. Appends one
 diagnostic for each mistake.
*/
auto CheckDeclarationUse(Luau::AstStatBlock& root, std::string_view source_name,
  const ExtractedDeclarations& declared,
  observer_ptr<const DeclaredNames> known,
  std::vector<ScriptDiagnostic>& diagnostics) -> void;

} // namespace oxygen::scripting::detail
