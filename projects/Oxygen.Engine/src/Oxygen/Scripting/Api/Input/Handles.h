//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Scripting/Api/Input/Mouse.h>
#include <Oxygen/Scripting/Bindings/Bridge/Handle.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>

namespace oxygen::scripting::bindings::bridge {

template <>
struct Handle<api::input::Mouse> : OwnedHandle<api::input::Mouse, kTagMouse> {
  static constexpr const char* kName = "Mouse";
  static constexpr const char* kMetatable = "oxygen.input.mouse";
};

} // namespace oxygen::scripting::bindings::bridge
