//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string_view>
#include <variant>

#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>

namespace oxygen::scripting::api {

//! Why the scene does not do what a correct script asks for.
/*!
 It depends on the moment, so it is no mistake. A function that can be refused
 returns `Result<T, Refusal>`, or `Result<void, Refusal>` when it has nothing to
 give. The script gets `nil` or `false`, and `why` as a second value.
*/
struct Refusal {
  //! The scene does not say it yet, and nobody else can know.
  std::string_view why = "NOT IMPLEMENTED YET #282";
};

//! For a function that can be refused, and whose arguments can be wrong in a
//! way that only the engine knows.
using Failure = std::variant<Mistake, Refusal>;

} // namespace oxygen::scripting::api
