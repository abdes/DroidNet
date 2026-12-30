//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

struct lua_State;

namespace oxygen::scripting {

enum class ValueDetail : std::uint8_t {
  //! Calls nothing at all; an object of the engine shows only its type.
  kPlain,
  //! Also asks the objects of the engine for their text. Only for a protected
  //! call, since that can raise an error.
  kObjects,
};

//! A value as a person reads it, on one line. It is short whatever the value
//! is: long texts are cut, and tables show their first entries.
auto ValueText(lua_State* state, int index, ValueDetail detail) -> std::string;

//! For names, which have only ASCII letters.
auto InSmallLetters(std::string_view text) -> std::string;

} // namespace oxygen::scripting
