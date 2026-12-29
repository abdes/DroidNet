//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/Ray.h>
#include <Oxygen/Scripting/Api/Scene/Rays.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::scene {

auto GetOrigin(const Asking& /*now*/, const Ray& self) -> Vec3
{
  return self.Line().origin;
}

auto GetDirection(const Asking& /*now*/, const Ray& self) -> Vec3
{
  return self.Line().direction;
}

auto HitPlane(const Asking& /*now*/, const Ray& self, const Vec3& point,
  const Vec3& normal) -> std::optional<Vec3>
{
  return self.Line().HitPlane(point, normal);
}

} // namespace oxygen::scripting::api::scene
