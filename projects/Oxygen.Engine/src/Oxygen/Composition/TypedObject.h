//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string_view>
#include <type_traits>

#include <Oxygen/Composition/Detail/TypeSignature.h>
#include <Oxygen/Composition/Object.h>
#include <Oxygen/Composition/TypeSystem.h>

/*!
 @def OXYGEN_TYPED(arg_type)
 Gives the objects of a class a type, so that others can recognize them. It
 stands first in a class derived from `oxygen::Object`.

 @param arg_type The name of the class in which it stands. In a class template,
 the name without the template arguments.

 ### Example Usage
 ```cpp
 class Winch : public oxygen::Object {
   OXYGEN_TYPED(Winch)
   // ...
 };
 ```

 ### Generated Code
 - `TypedClass`: the class in which the macro stands. In a class below that is
   not `OXYGEN_TYPED`, it still names the class above. `IsTyped` goes by it.
 - `ClassTypeId`, `ClassTypeName`, `ClassTypeNamePretty`: the number and the
   names of the class.
 - `GetTypeId`, `GetTypeName`, `GetTypeNamePretty`: the same for an object.

 The class registers with the `TypeRegistry` the first time that its number is
 needed. After the macro, the class is `private`.

 @note It does not compile when `arg_type` is another class than the one in
 which it stands.

 @see Object, IsTyped, Is, As, TypeErased
*/
// NOLINTNEXTLINE(cppcoreguidelines-macro-usage): it adds members to a class.
#define OXYGEN_TYPED(arg_type)                                                 \
public:                                                                        \
  using TypedClass = arg_type;                                                 \
  inline static constexpr auto ClassTypeName() noexcept                        \
  {                                                                            \
    return ::oxygen::detail::TypeSignature<arg_type>();                        \
  }                                                                            \
  inline static auto ClassTypeNamePretty() noexcept -> std::string_view        \
  {                                                                            \
    return ::oxygen::TypeRegistry::Get().GetTypeNamePretty(ClassTypeId());     \
  }                                                                            \
  inline static auto ClassTypeId() noexcept -> ::oxygen::TypeId                \
  {                                                                            \
    static ::oxygen::TypeId typeId                                             \
      = ::oxygen::TypeRegistry::Get().RegisterType(                            \
        arg_type::ClassTypeName(), &typeId);                                   \
    return typeId;                                                             \
  }                                                                            \
  auto GetTypeName() const noexcept -> std::string_view override               \
  {                                                                            \
    return ClassTypeName();                                                    \
  }                                                                            \
  auto GetTypeNamePretty() const noexcept -> std::string_view override         \
  {                                                                            \
    return ClassTypeNamePretty();                                              \
  }                                                                            \
  inline auto GetTypeId() const noexcept -> ::oxygen::TypeId override          \
  {                                                                            \
    static_assert(                                                             \
      std::is_same_v<std::remove_cvref_t<decltype(*this)>, arg_type>,          \
      "OXYGEN_TYPED names another class than the one it is in");               \
    return ClassTypeId();                                                      \
  }                                                                            \
                                                                               \
private:
