//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api {

//! Makes permits. Whoever uses it has checked the phase before.
class PermitIssuer {
public:
  template <typename P> static auto Issue(lua_State* state) -> P
  {
    return P { state };
  }
};

} // namespace oxygen::scripting::api
