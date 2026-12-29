//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <Luau/Ast.h>
#include <Luau/Error.h>
#include <Luau/Location.h>
#include <Luau/Module.h>
#include <Luau/Type.h>
#include <Luau/TypeFwd.h>
#include <fmt/format.h>

#include <Oxygen/Scripting/Analysis/ApiUse.h>
#include <Oxygen/Scripting/Analysis/SimilarName.h>

namespace oxygen::scripting::detail {

namespace {

  //! The types of a union, without `nil`, or the type itself.
  auto PartsOf(const Luau::TypeId type) -> std::vector<Luau::TypeId>
  {
    const auto* const followed = Luau::follow(type);
    auto parts = std::vector<Luau::TypeId> {};
    if (const auto* const either = Luau::get<Luau::UnionType>(followed)) {
      for (const auto* const option : either) {
        if (!Luau::isNil(option)) {
          parts.push_back(Luau::follow(option));
        }
      }
    } else {
      parts.push_back(followed);
    }
    return parts;
  }

  auto IsApiType(const Luau::TypeId type) -> bool
  {
    if (const auto* const handle = Luau::get<Luau::ExternType>(type)) {
      return handle->definitionModuleName == kApiDefinitions;
    }
    const auto* const table = Luau::get<Luau::TableType>(type);
    return table != nullptr && table->definitionModuleName == kApiDefinitions;
  }

  //! Whether a value can never be what is wanted. A union, or a type that Luau
  //! has made up, can still be right when the script runs. Tables are compared
  //! setting by setting, and each wrong one is an error of its own.
  auto CanNeverBe(const Luau::TypeMismatch& mismatch) -> bool
  {
    const auto* const type = Luau::follow(mismatch.givenType);
    if (Luau::get<Luau::TableType>(type) != nullptr) {
      return std::ranges::none_of(
        PartsOf(mismatch.wantedType), [](const auto part) {
          return Luau::get<Luau::TableType>(part) != nullptr;
        });
    }
    return Luau::get<Luau::PrimitiveType>(type) != nullptr
      || Luau::get<Luau::SingletonType>(type) != nullptr
      || Luau::get<Luau::ExternType>(type) != nullptr
      || Luau::get<Luau::FunctionType>(type) != nullptr;
  }

  template <typename Node>
  auto SpanOf(const Luau::AstArray<Node>& nodes) -> std::span<Node>
  {
    return { nodes.data, nodes.size };
  }

  auto WithoutGroup(Luau::AstExpr* expression) -> Luau::AstExpr*
  {
    while (const auto* const group = expression->as<Luau::AstExprGroup>()) {
      expression = group->expr;
    }
    return expression;
  }

  //! What a script can set a property to.
  auto WrittenType(const Luau::Property& property)
    -> std::optional<Luau::TypeId>
  {
    return property.writeTy ? property.writeTy : property.readTy;
  }

} // namespace

auto MembersOf(const Luau::TypeId type) -> std::vector<std::string_view>
{
  auto names = std::vector<std::string_view> {};
  const auto add = [&names](const auto* const owner) -> void {
    if (owner != nullptr) {
      for (const auto& [name, member] : owner->props) {
        names.emplace_back(name);
      }
    }
  };
  for (const auto* const part : PartsOf(type)) {
    add(Luau::get<Luau::ExternType>(part));
    add(Luau::get<Luau::TableType>(part));
  }
  return names;
}

ApiUse::ApiUse(const Luau::Module& module, Luau::AstStatBlock& script)
  : module_(&module)
{
  script.visit(this);
}

auto ApiUse::IsCertain(const Luau::TypeError& error) const -> bool
{
  using Luau::get;
  // A member of the API, or of something that the API has given: the parameters
  // of a script are `self.params`.
  const auto is_of_api = [this, &error](const Luau::TypeId owner,
                           const std::string_view name) -> bool {
    const auto* const member = FindMember(error.location, name);
    return std::ranges::any_of(PartsOf(owner), IsApiType)
      || (member != nullptr && IsOfApi(member->expr));
  };
  if (const auto* const unknown = get<Luau::UnknownProperty>(error)) {
    return is_of_api(unknown->table, unknown->key);
  }
  if (const auto* const unknown
    = get<Luau::UnknownPropButFoundLikeProp>(error)) {
    return is_of_api(unknown->table, unknown->key);
  }
  if (const auto* const access = get<Luau::PropertyAccessViolation>(error)) {
    return is_of_api(access->table, access->key);
  }
  if (const auto* const mismatch = get<Luau::TypeMismatch>(error)) {
    return CanNeverBe(*mismatch) && UsesApiAt(error.location);
  }
  if (get<Luau::CountMismatch>(error) != nullptr
    || get<Luau::CannotCallNonFunction>(error) != nullptr) {
    return UsesApiAt(error.location);
  }
  if (const auto* const unknown = get<Luau::UnknownSymbol>(error)) {
    return !own_globals_.contains(unknown->name);
  }
  // What says that the check is not complete.
  return get<Luau::DeprecatedApiUsed>(error) != nullptr
    || get<Luau::UnknownRequire>(error) != nullptr
    || get<Luau::IllegalRequire>(error) != nullptr
    || get<Luau::CodeTooComplex>(error) != nullptr
    || get<Luau::UnificationTooComplex>(error) != nullptr
    || get<Luau::NormalizationTooComplex>(error) != nullptr;
}

auto ApiUse::visit(Luau::AstExprCall* call) -> bool
{
  places_.push_back(
    { .location = call->location, .uses_api = IsOfApi(call->func) });
  return true;
}

auto ApiUse::visit(Luau::AstExprFunction* function) -> bool
{
  places_.push_back({ .location = function->location });
  return true;
}

auto ApiUse::visit(Luau::AstExprIndexName* member) -> bool
{
  members_.push_back(member);
  return true;
}

auto ApiUse::visit(Luau::AstExprTable* table) -> bool
{
  if (const auto* const expected = module_->astExpectedTypes.find(table)) {
    CheckSettings(*table, *expected);
  }
  return true;
}

auto ApiUse::visit(Luau::AstStatAssign* assignment) -> bool
{
  for (auto* const variable : SpanOf(assignment->vars)) {
    if (const auto* const global = variable->as<Luau::AstExprGlobal>()) {
      own_globals_.emplace(global->name.value);
    } else if (IsOfApi(variable)) {
      places_.push_back({ .location = assignment->location, .uses_api = true });
    }
  }
  // Luau does not say what a table has to be that is assigned.
  for (const auto& [variable, value] :
    std::views::zip(SpanOf(assignment->vars), SpanOf(assignment->values))) {
    const auto* const member = variable->as<Luau::AstExprIndexName>();
    auto* const table = WithoutGroup(value)->as<Luau::AstExprTable>();
    if (member != nullptr && table != nullptr) {
      CheckAssigned(*table, *member);
    }
  }
  return true;
}

auto ApiUse::visit(Luau::AstStatFunction* function) -> bool
{
  if (const auto* const global = function->name->as<Luau::AstExprGlobal>()) {
    own_globals_.emplace(global->name.value);
  }
  return true;
}

auto ApiUse::visit(Luau::AstStatLocal* declaration) -> bool
{
  for (const auto& [variable, value] :
    std::views::zip(SpanOf(declaration->vars), SpanOf(declaration->values))) {
    if (IsOfApi(value)) {
      api_functions_.insert(variable);
    }
  }
  return true;
}

auto ApiUse::FindMemberName(const Luau::Location& error,
  const std::string_view name) const -> std::optional<Luau::Location>
{
  const auto* const member = FindMember(error, name);
  return member != nullptr ? std::optional { member->indexLocation }
                           : std::nullopt;
}

auto ApiUse::FindMember(const Luau::Location& error,
  const std::string_view name) const -> const Luau::AstExprIndexName*
{
  const Luau::AstExprIndexName* nearest = nullptr;
  for (const auto* const member : members_) {
    // The error can be that of the call, or of the name alone.
    const bool is_there = std::string_view(member->index.value) == name
      && (member->location.encloses(error) || error.encloses(member->location));
    const bool is_nearer = is_there
      && (nearest == nullptr || nearest->location.encloses(member->location));
    if (is_nearer) {
      nearest = member;
    }
  }
  return nearest;
}

//! Whether an expression names a member of the API, or a local variable that
//! holds one.
auto ApiUse::IsOfApi(Luau::AstExpr* expression) const -> bool
{
  auto* const named = WithoutGroup(expression);
  if (const auto* const local = named->as<Luau::AstExprLocal>()) {
    return api_functions_.contains(local->local);
  }
  const auto* const member = named->as<Luau::AstExprIndexName>();
  const auto* const owner
    = member != nullptr ? module_->astTypes.find(member->expr) : nullptr;
  return owner != nullptr && std::ranges::any_of(PartsOf(*owner), IsApiType);
}

auto ApiUse::UsesApiAt(const Luau::Location& location) const -> bool
{
  const Place* smallest = nullptr;
  for (const auto& place : places_) {
    const bool is_smaller = place.location.encloses(location)
      && (smallest == nullptr || smallest->location.encloses(place.location));
    if (is_smaller) {
      smallest = &place;
    }
  }
  return smallest != nullptr && smallest->uses_api;
}

auto ApiUse::CheckAssigned(
  Luau::AstExprTable& table, const Luau::AstExprIndexName& member) -> void
{
  const auto* const owner = module_->astTypes.find(member.expr);
  if (owner == nullptr) {
    return;
  }
  for (const auto* const part : PartsOf(*owner)) {
    const auto* const handle = Luau::get<Luau::ExternType>(part);
    const auto* const property = handle != nullptr
      ? Luau::lookupExternTypeProp(handle, member.index.value)
      : nullptr;
    if (property == nullptr) {
      continue;
    }
    if (const auto written = WrittenType(*property)) {
      CheckSettings(table, *written);
    }
  }
}

//! Looks for settings that none of the expected types has, in this table and in
//! those inside it.
// NOLINTNEXTLINE(misc-no-recursion): as deep as the script has written it.
auto ApiUse::CheckSettings(
  Luau::AstExprTable& table, const Luau::TypeId expected) -> void
{
  auto kinds = std::vector<const Luau::TableType*> {};
  for (const auto* const part : PartsOf(expected)) {
    if (const auto* const kind = Luau::get<Luau::TableType>(part);
      kind != nullptr && IsApiType(part)) {
      kinds.push_back(kind);
    }
  }
  const bool takes_any_name = std::ranges::any_of(
    kinds, [](const auto* kind) { return kind->indexer.has_value(); });
  if (kinds.empty() || takes_any_name
    || !checked_tables_.insert(&table).second) {
    return;
  }
  auto known = std::vector<std::string_view> {};
  for (const auto* const kind : kinds) {
    for (const auto& [name, property] : kind->props) {
      known.emplace_back(name);
    }
  }
  for (const auto& item : table.items) {
    const auto* const key = item.key != nullptr
      ? item.key->as<Luau::AstExprConstantString>()
      : nullptr;
    if (key == nullptr) {
      continue;
    }
    const auto name = std::string(key->value.data, key->value.size);
    if (!std::ranges::contains(known, name)) {
      const auto similar = std::string(FindSimilarName(name, known));
      const bool is_quoted
        = item.kind == Luau::AstExprTable::Item::Kind::General;
      unknown_settings_.push_back({
        .location = key->location,
        .name = name,
        .similar = similar,
        .replacement = is_quoted ? fmt::format("\"{}\"", similar) : similar,
      });
      continue;
    }
    auto* const inner = WithoutGroup(item.value)->as<Luau::AstExprTable>();
    if (inner == nullptr) {
      continue;
    }
    for (const auto* const kind : kinds) {
      const auto property = kind->props.find(name);
      if (property == kind->props.end()) {
        continue;
      }
      if (const auto written = WrittenType(property->second)) {
        CheckSettings(*inner, *written);
      }
    }
  }
}

} // namespace oxygen::scripting::detail
