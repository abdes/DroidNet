//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <string_view>

namespace oxygen::scripting {

//! What a script has of Luau itself, besides `oxygen`.
/*!
 The sandbox offers these and nothing else, and the type checker knows no
 others. None of them reaches files, other programs, or the code of another
 script.
*/
inline constexpr auto kScriptGlobals = std::to_array<std::string_view>({
  "_G",
  "_VERSION",
  "assert",
  "bit32",
  "buffer",
  "coroutine",
  "error",
  "getmetatable",
  "ipairs",
  "math",
  "next",
  "os",
  "pairs",
  "pcall",
  "print",
  "rawequal",
  "rawget",
  "rawlen",
  "rawset",
  "select",
  "setmetatable",
  "string",
  "table",
  "tonumber",
  "tostring",
  "type",
  "typeof",
  "utf8",
  "vector",
  "xpcall",
});

} // namespace oxygen::scripting
