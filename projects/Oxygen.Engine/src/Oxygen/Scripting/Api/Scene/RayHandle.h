//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string>

#include <fmt/format.h>

#include <Oxygen/Scripting/Api/Scene/Rays.h>
#include <Oxygen/Scripting/Bindings/Bridge/Handle.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>

namespace oxygen::scripting::bindings::bridge {

template <>
struct Handle<api::scene::Ray> : OwnedHandle<api::scene::Ray, kTagRay> {
  static constexpr const char* kName = "Ray";
  static constexpr const char* kMetatable = "oxygen.ray";

  static auto ToText(const api::scene::Ray& ray) -> std::string
  {
    return fmt::format("Ray(from {:f}, {:f}, {:f} to {:f}, {:f}, {:f})",
      ray.Line().origin.x, ray.Line().origin.y, ray.Line().origin.z,
      ray.Line().direction.x, ray.Line().direction.y, ray.Line().direction.z);
  }
};

} // namespace oxygen::scripting::bindings::bridge
