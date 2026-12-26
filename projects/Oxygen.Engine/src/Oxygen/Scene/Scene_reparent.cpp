//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cmath>
#include <cstdint>
#include <span>
#include <tuple>
#include <vector>

#include "Scene.h"
#include <glm/ext/quaternion_common.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/matrix.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/Detail/Scene_safecall_impl.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>

using oxygen::scene::Scene;
using oxygen::scene::detail::TransformComponent;
using Vec3 = TransformComponent::Vec3;
using Quat = TransformComponent::Quat;

//------------------------------------------------------------------------------
// Scene Node Reparenting Implementation
//------------------------------------------------------------------------------

/*!
 Checks if reparenting a node would create a cycle in the hierarchy.

 This method traverses upward from the potential new parent to see if the node
 being reparented appears in the ancestor chain. If it does, then making the
 node a child of new_parent would create a cycle.

 For example, if we have: A -> B -> C and we try to reparent A under C,
 this would create a cycle: C -> A -> B -> C.

 @param node The node that would be reparented
 @param new_parent The potential new parent
 @return true if reparenting would create a cycle, false if safe
*/
auto Scene::WouldCreateCycle(
  const SceneNode& node, const SceneNode& new_parent) const noexcept -> bool
{
  DCHECK_F(node.GetHandle().GetSceneId() == new_parent.GetHandle().GetSceneId(),
    "don't call WouldCreateCycle if node and new parent are not in the same "
    "scene");

  // A node cannot be its own parent
  if (node.GetHandle() == new_parent.GetHandle()) {
    return true;
  }

  // Traverse up the ancestor chain from new_parent
  auto current_ancestor = new_parent;
  while (current_ancestor.HasParent()) {
    const auto parent_opt = current_ancestor.GetParent();
    if (!parent_opt.has_value()) {
      // Invalid parent found, break to avoid infinite loop
      break;
    }

    current_ancestor = *parent_opt;

    // If we find the node in the ancestor chain, it would create a cycle
    if (current_ancestor.GetHandle() == node.GetHandle()) {
      return true;
    }
  }

  return false;
}

//! Position, rotation and scale in the world. The matrix is exact. Rotation and
//! scale are exact as long as no node above is scaled unevenly and turned.
struct Scene::WorldPlace {
  TransformComponent::Mat4 matrix { 1.0F };
  Quat rotation { 1.0F, 0.0F, 0.0F, 0.0F };
  Vec3 scale { 1.0F };
};

namespace {

//! Whether a node ignores its parent once the pending edits have taken effect.
auto WillIgnoreParent(const oxygen::scene::SceneNodeImpl& node) -> bool
{
  constexpr auto kFlag = oxygen::scene::SceneNodeFlags::kIgnoreParentTransform;
  const auto& flags = node.GetFlags();
  return flags.IsDirty(kFlag) ? flags.GetPendingValue(kFlag)
                              : flags.GetEffectiveValue(kFlag);
}

//! A scale of zero cannot be undone, and is left out.
auto UndoScale(const Vec3& scale) -> Vec3
{
  const auto undo = [](const float value) -> float {
    return value != 0.0F ? 1.0F / value : 1.0F;
  };
  return { undo(scale.x), undo(scale.y), undo(scale.z) };
}

} // namespace

/*!
 Multiplies the local transforms of the node and of all above it. The cached
 world transforms cannot be used: they are those of the last `Update()`, and the
 node or one above it may have been moved since.
*/
auto Scene::ComputeWorldPlace(const SceneNodeImpl& node) const -> WorldPlace
{
  auto place = WorldPlace {};
  const auto* current = &node;
  while (current != nullptr) {
    const auto& transform = current->GetComponent<TransformComponent>();
    place.matrix = transform.GetLocalMatrix() * place.matrix;
    place.rotation = transform.GetLocalRotation() * place.rotation;
    place.scale = transform.GetLocalScale() * place.scale;

    const auto& parent = current->AsGraphNode().GetParent();
    const auto has_parent = parent.IsValid() && !WillIgnoreParent(*current);
    current = has_parent ? &GetNodeImplRef(parent) : nullptr;
  }
  return place;
}

/*!
 Works with the parent as it is edited now. Below a parent that is scaled
 unevenly and turned against the node, no local transform gives the same shape:
 the position is right, rotation and scale are close.
*/
auto Scene::StandAt(SceneNodeImpl& node, const WorldPlace& place) const -> void
{
  auto parent_place = WorldPlace {};
  if (const auto& parent = node.AsGraphNode().GetParent();
    parent.IsValid() && !WillIgnoreParent(node)) {
    parent_place = ComputeWorldPlace(GetNodeImplRef(parent));
  }

  const auto undo_rotation = glm::inverse(parent_place.rotation);
  const auto undo_scale = UndoScale(parent_place.scale);
  const auto world_position = Vec3 { place.matrix[3] };

  const auto can_be_inverted
    = std::isnormal(glm::determinant(parent_place.matrix));
  const auto local_position = can_be_inverted
    ? Vec3 { glm::inverse(parent_place.matrix)
        * glm::vec4 { world_position, 1.0F } }
    : undo_scale
      * (undo_rotation * (world_position - Vec3 { parent_place.matrix[3] }));

  // Whoever calls this notes the new parent.
  std::ignore = node.GetComponent<TransformComponent>().SetLocalTransform(
    detail::WriteKey {}, local_position,
    glm::normalize(undo_rotation * place.rotation), undo_scale * place.scale);
}

/*!
 This operation unlinks the specified node from its current parent (if any) and
 adds it to the scene's root nodes collection. The entire subtree rooted at the
 node is moved as a unit, preserving all internal parent-child relationships
 within the hierarchy.

 ### Failure Scenarios

 - If the \p node handle is not valid (expired or invalidated)
 - If the \p node is valid but its corresponding node was removed from the scene
   (triggers lazy invalidation of the node handle)
 - If the \p node does not belong to this scene

 ### Post-Conditions

 - On success: Node becomes a root node with no parent, entire hierarchy moves
   to top level
 - On failure: Scene hierarchy remains unchanged, no nodes are modified
 - Transform dirty flags are updated for affected nodes when \p
   preserve_world_transform is true

 @note This method will terminate the program if the \p node does not belong to
 this scene.

 @note **Atomicity:** Only hierarchy pointers are modified without
 destroying/recreating node data. Either fully succeeds or leaves scene
 unchanged.

 @note **Transform Preservation:** When \p preserve_world_transform is true, the
 node stands where all edits so far have put it, also those made since the last
 Update().

 @param node Root of hierarchy to make root (must be in this scene)
 @param preserve_world_transform If true, adjusts the local transform so that
 the node stands where it stood in the world
 @return true if operation succeeded, false if invalid node

 @see ReparentNode() for moving nodes to specific parents
 @see UnlinkNode() for the underlying hierarchy unlinking operation
 @see StandAt() for the transform preservation implementation
*/
auto Scene::MakeNodeRoot(
  SceneNode& node, bool preserve_world_transform) noexcept -> bool
{
  return SafeCall(
    NodeIsValidAndMine(node), [&](const SafeCallState& state) -> bool {
      DCHECK_EQ_F(state.node, &node);

      if (node.IsRoot()) {
        return true;
      }

      const auto place = preserve_world_transform
        ? ComputeWorldPlace(*state.node_impl)
        : WorldPlace {};

      // Mark the current parent's transform dirty since it's losing a child
      auto parent_opt = node.GetParent();
      if (parent_opt.has_value()) {
        auto parent_impl_opt = GetNodeImpl(*parent_opt);
        if (parent_impl_opt.has_value()) {
          NoteMoved(parent_opt->GetHandle(), parent_impl_opt->get());
        }
      }

      // Unlink the node from its current parent to make it an orphan
      UnlinkNode(node.GetHandle(), state.node_impl);

      // Add the node to the root nodes collection
      AddRootNode(node.GetHandle());

      if (preserve_world_transform) {
        StandAt(*state.node_impl, place);
      }
      MarkSubtreeTransformDirty(node.GetHandle());
      NotifyParentChanged(node.GetHandle());

      return true;
    });
}

/*!
 Batch operation that makes multiple nodes root nodes by calling `MakeNodeRoot`
 for each one. Each node's entire subtree is moved as a unit to the top level.

 ### Failure Scenarios

 Individual operations may fail based on `MakeNodeRoot` criteria.

 @note **Atomicity:** Each `MakeNodeRoot` call is atomic, but the batch
 processes sequentially. Partial failures result in partial scene updates.

 @param nodes Span of nodes to make root (each must be valid and belong to this
 scene)
 @param preserve_world_transform If true, maintains world transform; if false,
 marks transforms dirty for recalculation
 @return Vector where each element corresponds to a node: `1` for success, `0`
 for failure

 @see MakeNodeRoot() for detailed single-node behavior
*/
auto Scene::MakeNodesRoot(std::span<SceneNode> nodes,
  bool preserve_world_transform) noexcept -> std::vector<uint8_t>
{
  DLOG_SCOPE_F(3, "Make Nodes Root");

  // Bailout early if no nodes to destroy
  if (nodes.empty()) {
    return {};
  }

  std::vector<uint8_t> results;
  results.reserve(nodes.size());
  for (auto& node : nodes) {
    const auto result = MakeNodeRoot(node, preserve_world_transform);
    results.push_back(result); // NOLINT(*-implicit-bool-conversion)
  }

  LogPartialFailure(results, "MakeNodesRoot");

  return results;
}

/*!
 This operation moves the entire subtree rooted at the specified node from its
 current location to become a child of the new parent. The complete hierarchy
 is moved atomically while preserving all parent-child relationships within the
 moved subtree.

 ### Cycle Detection

 The operation includes cycle detection to prevent creating circular references
 in the hierarchy. If reparenting would result in a cycle (e.g., making a node
 a child of its own descendant), the operation fails safely.

 ### Failure Scenarios

 - If either \p node or \p new_parent handles are invalid or belong to different
 scenes
 - If the operation would create a cycle in the hierarchy
 - If either node was removed from the scene (triggers lazy invalidation)

 ### Post-Conditions

 - On success: Node becomes child of new parent, entire hierarchy moves as unit
 - On failure: Scene hierarchy remains unchanged, no nodes are modified
 - Transform dirty flags are updated for affected nodes

 @note This method will terminate the program if either node does not belong to
 this scene.

 @note **Atomicity:** Only hierarchy pointers are modified without
 destroying/recreating node data. Either fully succeeds or leaves scene
 unchanged.

 @note **Transform Preservation:** When \p preserve_world_transform is true, the
 node stands where all edits so far have put it, also those made since the last
 Update().

 @param node Root of hierarchy to reparent (must be in this scene)
 @param new_parent New parent node (must be in this scene)
 @param preserve_world_transform If true, adjusts the local transform so that
 the node stands where it stood in the world
 @return true if operation succeeded, false if invalid nodes or would create
 cycle

 @see MakeNodeRoot() for moving nodes to become root nodes
 @see LinkChild() for the underlying hierarchy linking operation
 @see StandAt() for the transform preservation implementation
*/
auto Scene::ReparentNode(SceneNode& node, SceneNode& new_parent,
  bool preserve_world_transform) noexcept -> bool
{
  return SafeCall(
    NodeIsValidAndMine(node), [&](const SafeCallState& node_state) -> bool {
      return SafeCall(NodeIsValidAndMine(new_parent),
        [&](const SafeCallState& parent_state) -> bool {
          // Check for potential cycles before making any changes
          if (WouldCreateCycle(node, new_parent)) {
            return false;
          }

          const auto place = preserve_world_transform
            ? ComputeWorldPlace(*node_state.node_impl)
            : WorldPlace {};

          // Unlink the node from its current parent (or root nodes if it's a
          // root)
          if (node.IsRoot()) {
            RemoveRootNode(node.GetHandle());
          } else {
            // Mark old parent transform dirty since it's losing a child
            auto old_parent_opt = node.GetParent();
            if (old_parent_opt.has_value()) {
              auto old_parent_impl_opt = GetNodeImpl(*old_parent_opt);
              if (old_parent_impl_opt.has_value()) {
                NoteMoved(
                  old_parent_opt->GetHandle(), old_parent_impl_opt->get());
              }
            }
            UnlinkNode(node.GetHandle(), node_state.node_impl);
          }

          // Link the node as a child of the new parent
          LinkChild(new_parent.GetHandle(), parent_state.node_impl,
            node.GetHandle(), node_state.node_impl);

          // Mark new parent transform dirty since it's gaining a child
          NoteMoved(new_parent.GetHandle(), *parent_state.node_impl);

          if (preserve_world_transform) {
            StandAt(*node_state.node_impl, place);
          }
          MarkSubtreeTransformDirty(node.GetHandle());
          NotifyParentChanged(node.GetHandle());

          return true;
        });
    });
}

/*!
 Batch operation that reparents multiple nodes to a new parent by calling
 `ReparentNode` for each one. Each node's entire subtree is moved as a unit
 under the new parent.

 Individual operations may fail based on `ReparentNode` criteria (invalid nodes,
 cycle detection, etc.). If any operations fail, a warning will be logged
 indicating partial success.

 @note **Atomicity:** Each `ReparentNode` call is atomic, but the batch
 processes sequentially. Partial failures result in partial scene updates.

 @param nodes Span of nodes to reparent (each must be valid and belong to this
 scene)
 @param new_parent The new parent node (must be valid and belong to this scene)
 @param preserve_world_transform If true, maintains world transform; if false,
 marks transforms dirty for recalculation
 @return Vector where each element corresponds to a node: `1` for success, `0`
 for failure

 @see ReparentNode() for detailed single-node behavior
*/
auto Scene::ReparentNodes(std::span<SceneNode> nodes, SceneNode& new_parent,
  bool preserve_world_transform) noexcept -> std::vector<uint8_t>
{
  DLOG_SCOPE_F(3, "Reparent Nodes");

  // Bailout early if no nodes to destroy
  if (nodes.empty()) {
    return {};
  }

  std::vector<uint8_t> results;
  results.reserve(nodes.size());
  for (auto& node : nodes) {
    const auto result
      = ReparentNode(node, new_parent, preserve_world_transform);
    results.push_back(result); // NOLINT(*-implicit-bool-conversion)
  }

  LogPartialFailure(results, "ReparentNodes");

  return results;
}
