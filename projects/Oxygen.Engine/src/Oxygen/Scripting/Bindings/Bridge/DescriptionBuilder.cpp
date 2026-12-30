//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Scripting/Bindings/Bridge/DescriptionBuilder.h>
#include <Oxygen/Scripting/Bindings/Bridge/TypeDefinitions.h>
#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>

namespace oxygen::scripting::bindings::bridge {

namespace {

  //! A setting can have the name of a method or of a property. The generator
  //! does not see this, since C++ decides which settings stand beside others.
  auto CheckIsNew(
    const detail::ClassMembers& members, const std::string_view name) -> void
  {
    const auto name_of
      = [](const auto& member) -> std::string_view { return member.name; };
    CHECK_F(!std::ranges::contains(members.methods, name, name_of)
        && !std::ranges::contains(members.properties, name, name_of),
      "{} has two members that are called '{}'", members.type.name, name);
  }

} // namespace

auto TypeDefinitions::Has(const std::string_view name) const -> bool
{
  return std::ranges::contains(types_, name, &Type::name);
}

Description::Description(
  const std::string_view path, detail::DescribedMembers members)
  : members_(std::move(members))
{
  for (const auto& [type, methods, properties, operators] : members_.classes) {
    auto& row = classes_.emplace_back(type);
    row.methods = methods;
    row.properties = properties;
    row.metamethods = operators;
  }
  for (const auto& [name, text] : members_.types.All()) {
    types_.push_back({ .name = name, .definition = text });
  }
  rows_.push_back({
    .path = path,
    .functions = members_.functions,
    .fields = members_.fields,
    .classes = classes_,
    .types = types_,
  });
}

auto DescriptionBuilder::Keep(std::string text) -> std::string_view
{
  return members_.texts.emplace_back(std::move(text));
}

auto DescriptionBuilder::AddFunction(const BindingFunction& function) -> void
{
  members_.functions.push_back(function);
}

auto DescriptionBuilder::AddField(const BindingField& field) -> void
{
  members_.fields.push_back(field);
}

auto DescriptionBuilder::AddOperator(
  const BindingClass& type, const BindingFunction& operation) -> void
{
  MembersOf(type).operators.push_back(operation);
}

auto DescriptionBuilder::AddMethod(
  const BindingClass& type, const BindingFunction& method) -> void
{
  auto& members = MembersOf(type);
  CheckIsNew(members, method.name);
  members.methods.push_back(method);
}

auto DescriptionBuilder::AddProperty(
  const BindingClass& type, const BindingField& property) -> void
{
  auto& members = MembersOf(type);
  CheckIsNew(members, property.name);
  members.properties.push_back(property);
}

auto DescriptionBuilder::Build(const std::string_view path) && -> Description
{
  for (const auto& type : members_.types.Classes()) {
    static_cast<void>(MembersOf(type));
  }
  return Description { path, std::move(members_) };
}

auto DescriptionBuilder::MembersOf(const BindingClass& type)
  -> detail::ClassMembers&
{
  const auto name_of
    = [](const detail::ClassMembers& members) -> std::string_view {
    return members.type.name;
  };
  const auto found = std::ranges::find(members_.classes, type.name, name_of);
  if (found != members_.classes.end()) {
    return *found;
  }
  auto& members = members_.classes.emplace_back();
  members.type = type;
  return members;
}

} // namespace oxygen::scripting::bindings::bridge
