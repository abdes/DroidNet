//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <utility>

namespace oxygen::scripting::api {

//! What a thing always has, as long as it is there: a node has a name.
/*!
 It is empty when the thing is gone, and a script gets `nil`. The definitions
 name the type alone, since a script that has a thing need not ask each time. A
 `std::optional` is for what can be missing on a thing that is there, such as
 the light of a node.
*/
template <typename T> class WhileThere : public std::optional<T> {
public:
  using std::optional<T>::optional;

  // NOLINTNEXTLINE(*-explicit-*): it is the same, and says more.
  WhileThere(std::optional<T> value)
    : std::optional<T>(std::move(value))
  {
  }
};

} // namespace oxygen::scripting::api
