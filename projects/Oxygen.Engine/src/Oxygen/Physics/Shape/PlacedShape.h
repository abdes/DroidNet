//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Physics/Shape.h>

namespace oxygen::physics {

//! A shape and where it is, relative to the node that has it.
struct PlacedShape final {
  CollisionShape geometry { SphereShape {} };
  Vec3 position { 0.0F, 0.0F, 0.0F };
  Quat rotation { 1.0F, 0.0F, 0.0F, 0.0F };
  Vec3 scale { 1.0F, 1.0F, 1.0F };
};

} // namespace oxygen::physics
