//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/OrNil.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/WhileThere.h>

namespace oxygen::scripting::api::scene {

using oxygen::scene::SceneNode;

//! Two numbers for a log. Another scene, or another run, can use them for
//! another node.
struct SceneNodeRuntimeId {
  //! The scene that the node belongs to.
  std::uint32_t scene_id { 0 };
  //! Its place in the scene.
  std::uint32_t node_index { 0 };
};

//=== What it is ===--------------------------------------------------------//

//! Whether the node is still in its scene.
auto IsAlive(const Asking& now, const SceneNode& self) -> bool;

//! Two numbers that tell nodes apart in a log.
auto GetRuntimeId(const Asking& now, const SceneNode& self)
  -> WhileThere<SceneNodeRuntimeId>;

//! The name of the node. Several nodes can have the same.
auto GetName(const Asking& now, const SceneNode& self)
  -> WhileThere<std::string>;
//! Gives the node another name.
auto SetName(const Changing& now, SceneNode& self, const std::string& name)
  -> bool;

//=== Where it hangs ===----------------------------------------------------//

//! The node that it hangs on, or nil for a root of the scene. `set_parent`
//! changes it. To find what hangs on a node, use a query with a scope.
auto GetParent(const Asking& now, SceneNode& self) -> std::optional<SceneNode>;

//! Hangs the node, with all below it, on `parent`, or makes it a root of the
//! scene when `parent` is nil. It stays where it is in the world, unless
//! `keep_place` is false: then it keeps its local place. Refused when `parent`
//! hangs below the node.
auto SetParent(const ChangingTree& now, SceneNode& self,
  const OrNil<SceneNode>& parent, std::optional<bool> keep_place)
  -> Result<void, Refusal>;

//=== Where it is, seen from its parent ===---------------------------------//

//! The position, seen from the parent.
auto GetLocalPosition(const Asking& now, const SceneNode& self)
  -> WhileThere<Vec3>;
//! Moves the node to a position, seen from the parent.
auto SetLocalPosition(
  const Changing& now, SceneNode& self, const Vec3& position) -> bool;

//! The rotation, seen from the parent.
auto GetLocalRotation(const Asking& now, const SceneNode& self)
  -> WhileThere<Quat>;
//! Turns the node to a rotation, seen from the parent.
auto SetLocalRotation(
  const Changing& now, SceneNode& self, const Quat& rotation) -> bool;

//! The scale, seen from the parent.
auto GetLocalScale(const Asking& now, const SceneNode& self)
  -> WhileThere<Vec3>;
//! Gives the node a scale, seen from the parent.
auto SetLocalScale(const Changing& now, SceneNode& self, const Vec3& scale)
  -> bool;

//! Sets position, rotation and scale together.
auto SetLocalTransform(const Changing& now, SceneNode& self,
  const Vec3& position, const Quat& rotation, const Vec3& scale) -> bool;

//! Puts the node somewhere without a way there: it pushes nothing in between,
//! and is at rest. Without `rotation` it keeps its own.
auto Teleport(const Changing& now, SceneNode& self, const Vec3& position,
  const std::optional<Quat>& rotation) -> bool;

//! Moves the node along its own axes, or along those of its parent when
//! `local_space` is false.
auto Translate(const Changing& now, SceneNode& self, const Vec3& offset,
  std::optional<bool> local_space) -> bool;

//! Turns the node around its own axes, or around those of its parent when
//! `local_space` is false.
auto Rotate(const Changing& now, SceneNode& self, const Quat& delta,
  std::optional<bool> local_space) -> bool;

//! Multiplies the scale of the node.
auto ScaleBy(const Changing& now, SceneNode& self, const Vec3& factor) -> bool;

//! Turns the node to a point in the world, as seen from its place in the last
//! update. False when it has none yet.
auto LookAt(const Changing& now, SceneNode& self, const Vec3& target,
  const std::optional<Vec3>& up) -> bool;

//=== Where it is in the world ===------------------------------------------//

//! The position in the world, as of the last update. Nil for a node that no
//! update has seen yet.
auto GetWorldPosition(const Asking& now, const SceneNode& self)
  -> WhileThere<Vec3>;

//! The rotation in the world, as of the last update. Nil for a node that no
//! update has seen yet.
auto GetWorldRotation(const Asking& now, const SceneNode& self)
  -> WhileThere<Quat>;

//! The scale in the world, as of the last update. Nil for a node that no update
//! has seen yet.
auto GetWorldScale(const Asking& now, const SceneNode& self)
  -> WhileThere<Vec3>;

} // namespace oxygen::scripting::api::scene
