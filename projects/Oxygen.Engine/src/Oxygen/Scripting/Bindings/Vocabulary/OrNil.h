//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>

namespace oxygen::scripting::api {

//! A handle, or `nil` that the script has written.
/*!
 Both mean something, so leaving the argument out is a mistake. What may be left
 out is a `std::optional`.
*/
template <typename T> struct OrNil {
  std::optional<T> value;
};

} // namespace oxygen::scripting::api
