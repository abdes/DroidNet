//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/Ray.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::scene {

//! A line in the world that begins at a point, and goes on without an end.
class Ray {
public:
  explicit Ray(const oxygen::Ray& line)
    : line_(line)
  {
  }

  [[nodiscard]] auto Line() const -> const oxygen::Ray& { return line_; }

  auto operator==(const Ray&) const -> bool = default;

private:
  oxygen::Ray line_;
};

//! Where the ray begins.
auto GetOrigin(const Asking& now, const Ray& self) -> Vec3;

//! Where the ray goes. Its length is 1.
auto GetDirection(const Asking& now, const Ray& self) -> Vec3;

//! Where the ray meets the plane through `point` that faces along `normal`,
//! from either side. Nil when it runs beside the plane, or away from it. The
//! ground is `ray:hit_plane(vector.zero, vector.create(0, 0, 1))`.
auto HitPlane(const Asking& now, const Ray& self, const Vec3& point,
  const Vec3& normal) -> std::optional<Vec3>;

} // namespace oxygen::scripting::api::scene
