//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <deque>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Scripting/Bindings/Bridge/TypeDefinitions.h>
#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>

namespace oxygen::scripting::bindings::bridge {

namespace detail {

  struct ClassMembers {
    BindingClass type;
    std::vector<BindingFunction> methods;
    std::vector<BindingField> properties;
    std::vector<BindingFunction> operators;
  };

  //! What the rows refer to. To move it leaves all of it where it is.
  struct DescribedMembers {
    std::deque<std::string> texts;
    TypeDefinitions types;
    std::vector<BindingFunction> functions;
    std::vector<BindingField> fields;
    std::deque<ClassMembers> classes;
  };

} // namespace detail

//! The rows of one header, with everything that they refer to.
class Description {
public:
  Description(std::string_view path, detail::DescribedMembers members);
  ~Description() = default;

  // The rows refer to the members.
  OXYGEN_MAKE_NON_COPYABLE(Description)
  OXYGEN_MAKE_NON_MOVABLE(Description)

  [[nodiscard]] auto Rows() const
    -> std::span<const BindingNamespaceDescription>
  {
    return rows_;
  }

private:
  detail::DescribedMembers members_;
  std::vector<BindingClass> classes_;
  std::vector<BindingTypeAlias> types_;
  std::vector<BindingNamespaceDescription> rows_;
};

//! Collects the members of one header.
class DescriptionBuilder {
public:
  //! Keeps a text as long as the rows.
  auto Keep(std::string text) -> std::string_view;

  //! The named types, to which each conversion adds its own.
  auto Types() -> TypeDefinitions& { return members_.types; }

  auto AddFunction(const BindingFunction& function) -> void;
  auto AddField(const BindingField& field) -> void;
  auto AddMethod(const BindingClass& type, const BindingFunction& method)
    -> void;
  auto AddProperty(const BindingClass& type, const BindingField& property)
    -> void;

  auto AddOperator(const BindingClass& type, const BindingFunction& operation)
    -> void;

  auto Build(std::string_view path) && -> Description;

private:
  auto MembersOf(const BindingClass& type) -> detail::ClassMembers&;

  detail::DescribedMembers members_;
};

} // namespace oxygen::scripting::bindings::bridge
