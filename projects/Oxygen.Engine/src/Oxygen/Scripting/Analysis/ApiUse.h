//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include <Luau/Ast.h>
#include <Luau/Error.h>
#include <Luau/Module.h>
#include <Luau/Type.h>

#include <Oxygen/Base/ObserverPtr.h>

namespace oxygen::scripting::detail {

//! What Luau calls the definitions of the `oxygen` API.
inline constexpr const char* kApiDefinitions = "@oxygen";

//! A setting in a table for the API that the API does not have.
struct UnknownSetting {
  Luau::Location location;
  std::string name;
  //! The setting that may be meant, or empty.
  std::string similar;
  //! What to write at the location instead: `similar`, in quotes when the
  //! script has the name in quotes.
  std::string replacement;
};

//! Where a checked script uses the `oxygen` API, and how.
/*!
 Luau does not report a setting that a table has too much, since such a table
 can be right for a function of the script. For the API it is a mistake.
*/
class ApiUse final : public Luau::AstVisitor {
public:
  //! \p module is checked, and still has the types of its expressions.
  ApiUse(const Luau::Module& module, Luau::AstStatBlock& script);

  [[nodiscard]] auto UnknownSettings() const
    -> const std::vector<UnknownSetting>&
  {
    return unknown_settings_;
  }

  //! Whether an error is a wrong use of the API, and no matter of types that
  //! the script has not written.
  [[nodiscard]] auto IsCertain(const Luau::TypeError& error) const -> bool;

  //! Where the script has written the name of a member that an error is about.
  //! Luau gives the place of the whole expression.
  [[nodiscard]] auto FindMemberName(const Luau::Location& error,
    std::string_view name) const -> std::optional<Luau::Location>;

  auto visit(Luau::AstExprCall* call) -> bool override;
  auto visit(Luau::AstExprFunction* function) -> bool override;
  auto visit(Luau::AstExprIndexName* member) -> bool override;
  auto visit(Luau::AstExprTable* table) -> bool override;
  auto visit(Luau::AstStatAssign* assignment) -> bool override;
  auto visit(Luau::AstStatFunction* function) -> bool override;
  auto visit(Luau::AstStatLocal* declaration) -> bool override;

  using Luau::AstVisitor::visit;

private:
  //! A part of the script that uses the API, or one that does not. The smallest
  //! one around an error says what it is about.
  struct Place {
    Luau::Location location;
    bool uses_api = false;
  };

  [[nodiscard]] auto IsOfApi(Luau::AstExpr* expression) const -> bool;
  [[nodiscard]] auto FindMember(const Luau::Location& error,
    std::string_view name) const -> const Luau::AstExprIndexName*;
  [[nodiscard]] auto UsesApiAt(const Luau::Location& location) const -> bool;
  auto CheckSettings(Luau::AstExprTable& table, Luau::TypeId expected) -> void;
  //! The same for a table that the script assigns to a member.
  auto CheckAssigned(
    Luau::AstExprTable& table, const Luau::AstExprIndexName& member) -> void;

  observer_ptr<const Luau::Module> module_;
  std::vector<Place> places_;
  //! Every `thing.name` and `thing:name` of the script.
  std::vector<const Luau::AstExprIndexName*> members_;
  //! Local variables that hold a function of the API.
  std::unordered_set<const Luau::AstLocal*> api_functions_;
  //! Globals that the script makes itself.
  std::unordered_set<std::string_view> own_globals_;
  std::unordered_set<const Luau::AstExprTable*> checked_tables_;
  std::vector<UnknownSetting> unknown_settings_;
};

//! The members of a handle or a table. Empty for any other type.
auto MembersOf(Luau::TypeId type) -> std::vector<std::string_view>;

} // namespace oxygen::scripting::detail
