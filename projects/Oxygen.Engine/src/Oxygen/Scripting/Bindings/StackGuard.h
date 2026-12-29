//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <exception>
#include <string_view>

#include <lua.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>

namespace oxygen::scripting::bindings {

//! What runs in its scope leaves as many values on the Luau stack as it found.
/*!
 C++ that is not called by a script has to take off all that it pushes. Nobody
 else does, and the stack is full after 8,000 values. Then a push somewhere else
 fails, long after the mistake.

 It says nothing while an error leaves the scope: values are left then, and the
 error is what has to be seen.
*/
class StackGuard final {
public:
  //! \p scope is kept, and has to outlive this.
  StackGuard(lua_State* state, const std::string_view scope) noexcept
    : state_(state)
    , scope_(scope)
    , top_(state != nullptr ? lua_gettop(state) : 0)
    , errors_(std::uncaught_exceptions())
  {
  }

  ~StackGuard()
  {
    if (state_ != nullptr && std::uncaught_exceptions() == errors_) {
      CHECK_F(lua_gettop(state_) == top_,
        "{} found {} values on the Luau stack, and left {}", scope_, top_,
        lua_gettop(state_));
    }
  }

  OXYGEN_MAKE_NON_COPYABLE(StackGuard)
  OXYGEN_MAKE_NON_MOVABLE(StackGuard)

private:
  lua_State* state_;
  std::string_view scope_;
  int top_;
  int errors_;
};

} // namespace oxygen::scripting::bindings
