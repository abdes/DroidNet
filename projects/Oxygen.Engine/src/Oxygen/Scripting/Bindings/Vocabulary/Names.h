//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <cstddef>
#include <string_view>
#include <type_traits>

//! \file
//! What C++ cannot tell a program about its own declarations. ScriptApiCodeGen
//! fills it in, and once C++ has reflection, the compiler can.
//!
//! Names that Luau or its C API take are `const char*`. All are literals.

namespace oxygen::scripting::api {

namespace detail {

  template <typename MemberPointer> struct MemberOf;
  template <typename Class, typename Member> struct MemberOf<Member Class::*> {
    using Owner = Class;
    using Value = Member;
  };

  template <typename Function> inline constexpr std::size_t kArity = 0;
  template <typename Returned, typename... Parameters>
  inline constexpr std::size_t kArity<Returned (*)(Parameters...)>
    = sizeof...(Parameters);

} // namespace detail

//=== Types ===-------------------------------------------------------------//

//! A field of a struct of settings.
template <auto kMemberPointer> struct Field {
  static constexpr auto kMember = kMemberPointer;
  using Owner = detail::MemberOf<decltype(kMemberPointer)>::Owner;
  using Value = detail::MemberOf<decltype(kMemberPointer)>::Value;

  const char* name {};
  std::string_view comment;
};

//! An enumerator, and the text that a script writes for it.
template <typename Enumeration> struct Word {
  std::string_view text;
  Enumeration value;
};

//! The fields of a struct: `kName`, and `kAll` with a `Field` for each.
template <typename Settings> struct Fields;

//! The words of an enumeration: `kName`, and `kAll` with a `Word` for each.
template <typename Enumeration> struct Words;

//! An enumeration that a script writes as a text.
template <typename T>
concept ChoiceType = requires { Words<T>::kAll; };

//! How scripts see settings, where it is not as the engine has them.
/*!
 - For a struct, `kBeside` points to a member whose fields stand beside the
   others in a script, instead of in a table of their own.
 - `kRefusable` lists what the scene can refuse although the value makes sense:
 a `std::tuple` with pointers to members of a struct. A script reads such a
   setting as a property, and changes it only with `set`, which answers.
 - For a `std::variant` of structs, `kName` is what the definitions call it.
 - `kHidden` lists what scripts do not see: a `std::tuple` with pointers to
   members of a struct, or a `std::array` with values of an enumeration.
   ScriptApiCodeGen reads it, and leaves them out of the names.
*/
template <typename Settings> struct ScriptView { };

//=== Functions ===---------------------------------------------------------//

//! A function of the script API, with its names.
template <auto kFunctionPointer> struct FunctionNames {
  static constexpr auto kFunction = kFunctionPointer;

  const char* name {};
  //! As a script writes it, for messages: `oxygen.math.quat`, `Light:set`.
  const char* full_name {};
  //! Without the permit, which no script gives.
  std::array<std::string_view, detail::kArity<decltype(kFunctionPointer)> - 1>
    parameters;
  std::string_view comment;
};

//! A function that reads its arguments from Luau itself, with its names. Its
//! type is what its comment says, since C++ cannot express it.
template <auto kFunctionPointer> struct LuauFunctionNames {
  static constexpr auto kFunction = kFunctionPointer;

  const char* name {};
  //! As a script writes it, for messages: `oxygen.math.quat`, `Light:set`.
  const char* full_name {};
  std::string_view type;
  std::string_view comment;
};

//! A constant of the script API, with its name.
template <auto kConstantPointer> struct ConstantNames {
  static constexpr auto kConstant = kConstantPointer;

  const char* name {};
  std::string_view comment;
};

//! Chooses the function for one handle, when others have the same name.
template <typename Self, typename Returned, typename Permit,
  typename... Parameters>
consteval auto For(Returned (*function)(const Permit&, Self, Parameters...))
{
  return function;
}

//! What a header of the script API offers is a tuple of the following. Each
//! refers to the `FunctionNames` of the functions behind it.

//! A function of an area, or a method when it takes a handle as `self`.
template <const auto& kNames> struct Function { };

//! The same for a function that takes `lua_State*`.
template <const auto& kNames> struct LuauFunction { };

//! What Luau calls for an operator on `Operand`, such as `__mul`.
template <const auto& kNames, typename Operand> struct Operator {
  const char* name;
};

//! A value in the table of an area.
template <const auto& kNames> struct Constant { };

//! A `LuauType`.
template <const auto& kLuauType> struct TypeAlias { };

//! A property that `GetName` reads, and `SetName` sets when there is one.
template <const auto& kGetter, const auto&... kSetter> struct Property {
  static_assert(sizeof...(kSetter) <= 1);
};

//! A property that `SetName` sets, and that has nothing to read. Its comment
//! has
//! `\\write_only`.
template <const auto& kSetter> struct WriteOnlyProperty { };

//! A property for each setting that `GetSettings` returns, and the method `set`
//! for several at once, which is `SetSettings`.
template <const auto& kGetter, const auto& kSetter>
struct SettingProperties { };

} // namespace oxygen::scripting::api
