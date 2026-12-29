//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string_view>

#include <Oxygen/Core/Constants.h>

namespace oxygen::scripting::api::conventions {

//! Three directions of a frame of reference.
struct Axes {
  Vec3 up;
  Vec3 forward;
  Vec3 right;
};

struct ClipConventions {
  //! The depth of what is nearest to the camera.
  float z_near;
  //! The depth of what is farthest from the camera.
  float z_far;
  //! Whether the corners of a triangle go counterclockwise on its front.
  bool front_face_ccw;
};

//! Which way the axes of all frames turn.
inline constexpr std::string_view kHandedness { "right_handed" };

//! The world. Its right is that of somebody who looks along +Y, at the front of
//! a node that is not turned.
inline constexpr Axes kWorld {
  .up = space::move::Up,
  .forward = space::move::Forward,
  .right = space::move::Right,
};

//! The local frame of every node, cameras included.
inline constexpr Axes kNode {
  .up = space::node::Up,
  .forward = space::node::Forward,
  .right = space::node::Right,
};

//! The space of a view, which is the frame of no node.
inline constexpr Axes kView {
  .up = space::look::Up,
  .forward = space::look::Forward,
  .right = space::look::Right,
};

//! The space in which the renderer clips.
inline constexpr ClipConventions kClip {
  .z_near = space::clip::ZNear,
  .z_far = space::clip::ZFar,
  .front_face_ccw = space::clip::FrontFaceCCW,
};

} // namespace oxygen::scripting::api::conventions
