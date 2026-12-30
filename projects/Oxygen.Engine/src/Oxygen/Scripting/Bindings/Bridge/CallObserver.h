//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <string>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>

struct lua_State;

namespace oxygen::scripting::bindings::bridge {

//! How a script writes what it calls.
enum class CallForm : std::uint8_t {
  kFunction, //!< `oxygen.math.quat_normalize(q)`
  kRead, //!< `light.range`
  kAssignment, //!< `light.range = 6`
};

//! Hears of each call that scripts make to the script API, before it runs.
/*!
 There is none, unless somebody measures or traces, and then a call only looks
 at one pointer. Scripts run on one thread, which is also the one that sets it.
*/
class CallObserver {
public:
  //! Makes the name of a function. Each function has its own, so it can also
  //! stand for the function.
  using NameOf = std::string (*)();

  virtual ~CallObserver() = default;

  OXYGEN_MAKE_NON_COPYABLE(CallObserver)
  OXYGEN_MAKE_NON_MOVABLE(CallObserver)

  static auto Report(lua_State* state, const NameOf name, const CallForm form)
    -> void
  {
    if (current_ != nullptr) [[unlikely]] {
      current_->OnCall(state, name, form);
    }
  }

protected:
  CallObserver() = default;

  //! The arguments are on the stack, which has to stay as it is.
  virtual auto OnCall(lua_State* state, NameOf name, CallForm form) -> void = 0;

  //! Null when nobody has to hear of the calls any more.
  static auto SetCurrent(const observer_ptr<CallObserver> observer) -> void
  {
    current_ = observer;
  }

private:
  static inline observer_ptr<CallObserver> current_;
};

} // namespace oxygen::scripting::bindings::bridge
