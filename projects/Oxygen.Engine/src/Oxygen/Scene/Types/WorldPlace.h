//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Core/Constants.h>

namespace oxygen::scene {

//! Where a node is, as seen from its parent.
struct LocalPlace {
  Vec3 position { 0.0F, 0.0F, 0.0F };
  Quat rotation { 1.0F, 0.0F, 0.0F, 0.0F };
  Vec3 scale { 1.0F, 1.0F, 1.0F };
};

//! Where a node is in the world.
/*!
 The matrix is always exact. Rotation and scale are what all nodes above and the
 node itself were given, put together. They say the same as the matrix, unless
 the node is askew: turned, below a parent with different scales along its axes.
 No rotation and scale can say that. An exact direction then comes from the
 matrix.
*/
struct WorldPlace {
  Mat4 matrix { 1.0F };
  Quat rotation { 1.0F, 0.0F, 0.0F, 0.0F };
  Vec3 scale { 1.0F, 1.0F, 1.0F };

  [[nodiscard]] auto Position() const -> Vec3 { return Vec3 { matrix[3] }; }
};

} // namespace oxygen::scene
