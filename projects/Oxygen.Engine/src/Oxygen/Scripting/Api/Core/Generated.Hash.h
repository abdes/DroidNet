//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Hash.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Core/Hash.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kHashHash64
  = FunctionNames<&oxygen::scripting::api::hash::Hash64> {
      .name = "hash64",
      .full_name = "oxygen.hash.hash64",
      .parameters = { "text" },
      .comment = "The hash of a text. It is the same in each run, and on each machine.",
    };

inline constexpr auto kHashCombine64
  = FunctionNames<&oxygen::scripting::api::hash::Combine64> {
      .name = "combine64",
      .full_name = "oxygen.hash.combine64",
      .parameters = { "seed", "value" },
      .comment = "One hash of two parts. Their order matters. A number has to be whole.",
    };

//! What `Hash.h` declares.
struct CoreHash {
  static constexpr const char* kPath = "hash";
  static constexpr auto kMembers = std::tuple {
    Function<kHashHash64> {},
    Function<kHashCombine64> {},
  };
};

} // namespace oxygen::scripting::api
