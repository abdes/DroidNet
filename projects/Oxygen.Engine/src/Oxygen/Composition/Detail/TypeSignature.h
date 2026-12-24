//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string_view>

namespace oxygen::detail {

//! What the compiler writes for a function that is made for `T`.
/*!
 The full name of `T` is somewhere in it. Each compiler writes something else
 around the name, and `TypeRegistry::ExtractQualifiedClassName` knows what. It
 finds the name of this function in the text: rename both together.
*/
template <typename T>
[[nodiscard]] constexpr auto TypeSignature() noexcept -> const char*
{
#if defined(__clang__) || defined(__GNUC__)
  return __PRETTY_FUNCTION__;
#elif defined(_MSC_VER)
  return __FUNCSIG__;
#else
#  error "teach TypeSignature how this compiler writes a function"
#endif
}

//! Whether only one source file can name the class with this name.
/*!
 True for a class in an unnamed namespace, and for a class template that is used
 with one.
*/
[[nodiscard]] constexpr auto NamesPrivateClass(
  const std::string_view name) noexcept -> bool
{
  constexpr auto kNotFound = std::string_view::npos;
  return name.find("anonymous-namespace") != kNotFound // MSVC
    || name.find("anonymous namespace") != kNotFound // Clang
    || name.find("{anonymous}") != kNotFound; // GCC
}

struct PublicProbe { };
// NOLINTNEXTLINE(*-build-namespaces): it is there to see how it is written.
namespace {
  struct PrivateProbe { };
} // namespace
static_assert(NamesPrivateClass(TypeSignature<PrivateProbe>())
    && !NamesPrivateClass(TypeSignature<PublicProbe>()),
  "teach NamesPrivateClass how this compiler writes an unnamed namespace");

} // namespace oxygen::detail
