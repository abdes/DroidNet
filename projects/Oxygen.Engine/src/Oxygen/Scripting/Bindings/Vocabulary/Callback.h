//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

namespace oxygen::scripting::api {

//! A function that a script gives, which is called later with a `Value`.
/*!
 It is only there during the call. Who wants to keep it gives its place on the
 stack of Luau to something that holds functions, such as
 `EngineAccess::Listeners`.
*/
template <typename Value> class Callback {
public:
  Callback() = default;
  explicit Callback(const int index)
    : index_(index)
  {
  }

  //! Where it is on the stack of Luau.
  [[nodiscard]] auto Index() const -> int { return index_; }

private:
  int index_ { 0 };
};

//! A function that hears what a thing says. It gets the values of the message,
//! and the node that has said it.
class MessageCallback : public Callback<void> {
public:
  using Callback::Callback;
};

//! A function that hears of the changes of a state. It gets the new value, and
//! the node.
class ChangeCallback : public Callback<void> {
public:
  using Callback::Callback;
};

} // namespace oxygen::scripting::api
