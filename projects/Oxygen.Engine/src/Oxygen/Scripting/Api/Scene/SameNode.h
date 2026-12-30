//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::scripting::api::scene {

//! Whether two handles mean the same node. One that is gone is no node any
//! more, and a new scene can give its number to another one.
inline auto AreSameNode(const oxygen::scene::SceneNode& left,
  const oxygen::scene::SceneNode& right) -> bool
{
  // A script has one handle for each node, so mostly both are the same.
  return left.GetHandle() == right.GetHandle() && left.IsAlive()
    && (&left == &right || right.IsAlive());
}

} // namespace oxygen::scripting::api::scene
