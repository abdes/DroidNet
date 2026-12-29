//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Uuid.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Core/Uuid.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kUuidNew
  = FunctionNames<&oxygen::scripting::api::uuid::New> {
      .name = "new",
      .full_name = "oxygen.uuid.new",
      .parameters = {  },
      .comment = "An identity that nothing else has. Later ones are larger. `tostring` gives its text.",
    };

inline constexpr auto kUuidFromString
  = FunctionNames<&oxygen::scripting::api::uuid::FromString> {
      .name = "from_string",
      .full_name = "oxygen.uuid.from_string",
      .parameters = { "text" },
      .comment = "The identity that a text such as `018f4a7c-7b2d-7a3c-8f01-3b7e2f9c4d10` names, or nil when it names none.",
    };

//! What `Uuid.h` declares.
struct CoreUuid {
  static constexpr const char* kPath = "uuid";
  static constexpr auto kMembers = std::tuple {
    Function<kUuidNew> {},
    Function<kUuidFromString> {},
  };
};

} // namespace oxygen::scripting::api
