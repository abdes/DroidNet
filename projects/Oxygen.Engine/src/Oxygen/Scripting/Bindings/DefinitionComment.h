//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string>
#include <string_view>

namespace oxygen::scripting::bindings {

//! The lines of a comment in the Luau definitions, each with a line break. An
//! empty comment has none.
[[nodiscard]] auto DefinitionComment(
  std::string_view comment, std::string_view indent) -> std::string;

} // namespace oxygen::scripting::bindings
