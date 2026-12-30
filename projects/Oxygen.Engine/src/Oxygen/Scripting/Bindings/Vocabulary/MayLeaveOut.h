//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>

namespace oxygen::scripting::api {

//! An argument that a script may leave out, but not give as `nil`.
/*!
 It is for a function that does more without the argument, such as one that then
 takes everything. A variable that is `nil` by accident would mean the same.
*/
template <typename T> struct MayLeaveOut {
  std::optional<T> value;
};

} // namespace oxygen::scripting::api
