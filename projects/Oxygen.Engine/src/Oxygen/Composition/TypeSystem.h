//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Composition/api_export.h>

namespace oxygen {

//! Gives each type its number, the same one in every module of the program.
/*!
  Nobody uses it directly: `OXYGEN_TYPED` does. A class comes once for each
  module that uses it, and remembers its number.

  ### Key Features
  - **One name, one number**: whichever module, compiler and thread asks.
  - **Small numbers**: they begin with one and have no gaps.
  - **Permanent**: a number is good until the program ends, and never longer. Do
    not write it into a file.
  - **Thread-safe**: all functions can be called at any time.

  ### Architecture Notes
  A class that everybody can name is known by its name, which the registry takes
  out of what the compiler writes. A private class, one in an unnamed namespace,
  is known by its name and the address where its number is remembered. So two
  private classes with the same name are two types.

  @warning Do not use smart pointers for Impl; raw pointer is required for
           DLL boundary safety.

  @see OXYGEN_TYPED
*/
class TypeRegistry {
public:
  //! Makes the hash under which a name is found.
  using NameHash = auto (*)(std::string_view name) -> std::size_t;

  //! Get the one registry of the program.
  /*!
   The program stops when another module has a copy of the code of the registry.
   The message has both modules.
  */
  OXGN_COM_API static auto Get() -> TypeRegistry&;

  //! Construct a TypeRegistry (use Get() in practice).
  OXGN_COM_API TypeRegistry();

  //! Construct a TypeRegistry that finds names by a hash of your own.
  OXGN_COM_API explicit TypeRegistry(NameHash hash);

  //! Destroy the TypeRegistry.
  OXGN_COM_API ~TypeRegistry();

  OXYGEN_MAKE_NON_COPYABLE(TypeRegistry)
  OXYGEN_MAKE_NON_MOVABLE(TypeRegistry)

  //! Get the number of a type. A new type gets the next number.
  /*!
   @param name What `detail::TypeSignature` gives for the class, from any
   compiler. A plain name is taken as it is.
   @param place Where the class remembers its number. It tells private classes
   with the same name apart, and is never read. It is ignored for all others.
   @return The number of the type

   The program stops when the class cannot be found in a signature, and when two
   different names have the same hash. The message has the names.

   @throw std::invalid_argument when the name is null or empty
  */
  OXGN_COM_API auto RegisterType(
    const char* name, const void* place = nullptr) const -> TypeId;

  //! Look up the number of a registered type.
  /*!
   @param name A signature or a plain name, as for `RegisterType`
   @return The number of the type

   A private class is not found, since its name does not say which one it is.

   @throw std::invalid_argument when no such type is registered
  */
  OXGN_COM_NDAPI auto GetTypeId(const char* name) const -> TypeId;

  //! Look up the name with which a type was registered first.
  /*!
   @throw std::invalid_argument when no type has this number
  */
  OXGN_COM_NDAPI auto GetTypeName(TypeId id) const -> std::string_view;

  //! Look up the name of a class as one writes it, with its namespaces.
  /*!
   The text stays for as long as the registry.

   @throw std::invalid_argument when no type has this number
  */
  OXGN_COM_NDAPI auto GetTypeNamePretty(TypeId id) const -> std::string_view;

  //! Take the name of the class out of what MSVC, Clang or GCC writes.
  /*!
   @param signature What `detail::TypeSignature` gives for a class
   @return The same name for the same class, whichever compiler wrote it. Empty
   when the signature is written in no way that is known.
  */
  OXGN_COM_API static auto ExtractQualifiedClassName(std::string_view signature)
    -> std::string;

private:
  class Impl;
  // Raw pointer, because smart pointers do not work well across DLL boundaries.
  Impl* impl_;
};

} // namespace oxygen
