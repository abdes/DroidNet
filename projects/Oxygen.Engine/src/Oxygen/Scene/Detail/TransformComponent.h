//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <glm/gtc/quaternion.hpp>

#include <Oxygen/Base/Compilers.h>
#include <Oxygen/Composition/Composition.h>
#include <Oxygen/Composition/ObjectMetadata.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene::detail {

// Padding will be expected here as we align all glm types to 16 bytes for
// SIMD optimizations to be possible
OXYGEN_DIAGNOSTIC_PUSH
OXYGEN_DIAGNOSTIC_DISABLE_MSVC(4324)
OXYGEN_DIAGNOSTIC_DISABLE_CLANG("-Wpadded")

//! Component managing 3D spatial transformations with hierarchical support and
//! performance optimization.
/*!
 The TransformComponent stores transformation data using the standard TRS
 (Translation-Rotation-Scale) decomposition and provides efficient
 local-to-world space conversion through dirty tracking and lazy matrix
 evaluation. Supports parent-child hierarchical relationships for scene graph
 operations.

 __Key features__

 - Stores position (translation), rotation (quaternion), and scale as separate
   components.
 - Lazy world matrix computation with dirty tracking for performance.
 - Hierarchical transform inheritance via UpdateWorldTransform().
 - SIMD-optimized GLM operations with 16-byte aligned data members.
 - Whoever has the component can read it. What changes it asks for a `WriteKey`,
   which comes only from `SceneNode::Transform` and from the scene.

 @note All GLM data types are 16-byte aligned for optimal SIMD performance.
*/
class TransformComponent final : public Component {
  OXYGEN_POOLED_COMPONENT(TransformComponent)
  OXYGEN_COMPONENT_REQUIRES(ObjectMetadata)

public:
  using Vec3 = glm::vec3;
  using Quat = glm::quat;
  using Mat4 = glm::mat4;
  //! What the scene notes when it comes to a node or goes from it.
  using Change = PlaceChange;

  //! Constructs a TransformComponent with identity transformation values.
  /*!
   Creates a new TransformComponent initialized to represent no transformation:
   - Position: (0, 0, 0) - positioned at world origin.
   - Rotation: (w=1, x=0, y=0, z=0) - identity quaternion (no rotation).
   - Scale: (1, 1, 1) - uniform scale factor of 1 (no size change).
   - World matrix: 4×4 identity matrix.
   - Dirty flag: true (computes world matrix on first access).

   The identity transformation means objects will appear at the origin with
   their original orientation and size until explicitly transformed.
  */
  OXGN_SCN_API TransformComponent() = default;

  OXGN_SCN_API ~TransformComponent() override = default;

  TransformComponent(const TransformComponent&) = default;
  TransformComponent(TransformComponent&&) = default;
  // To assign would change it without the scene knowing.
  auto operator=(const TransformComponent&) -> TransformComponent& = delete;
  auto operator=(TransformComponent&&) -> TransformComponent& = delete;

  //=== Local Transform Operations ===--------------------------------------//

  //! Sets all local transformation components atomically.
  OXGN_SCN_API auto SetLocalTransform(WriteKey key, const Vec3& position,
    const Quat& rotation, const Vec3& scale) noexcept
    -> WriteResult<PlaceChange>;

  //! Sets the local position (translation component).
  OXGN_SCN_API auto SetLocalPosition(
    WriteKey key, const Vec3& position) noexcept -> WriteResult<PlaceChange>;

  //! Sets the local rotation (rotation component).
  OXGN_SCN_API auto SetLocalRotation(
    WriteKey key, const Quat& rotation) noexcept -> WriteResult<PlaceChange>;

  //! Sets the local scale (scale component).
  OXGN_SCN_API auto SetLocalScale(WriteKey key, const Vec3& scale) noexcept
    -> WriteResult<PlaceChange>;

  //! Puts it at another place without having moved there. The scale stays.
  OXGN_SCN_API auto Teleport(WriteKey key, const Vec3& position,
    const Quat& rotation) noexcept -> WriteResult<TeleportChange>;

  //=== Local Transform Getters ===----------------------------------------//

  //! Gets the local position (translation component).
  [[nodiscard]] auto GetLocalPosition() const noexcept -> const Vec3&
  {
    return local_position_;
  }

  //! Gets the local rotation (rotation component).
  [[nodiscard]] auto GetLocalRotation() const noexcept -> const Quat&
  {
    return local_rotation_;
  }

  //! Gets the local scale (scale component).
  [[nodiscard]] auto GetLocalScale() const noexcept -> const Vec3&
  {
    return local_scale_;
  }

  //=== Transform Operations ===--------------------------------------------//

  //! Applies a translation (movement) to the current position.
  OXGN_SCN_API auto Translate(WriteKey key, const Vec3& offset,
    bool local = true) noexcept -> WriteResult<PlaceChange>;

  //! Applies a rotation to the current orientation.
  OXGN_SCN_API auto Rotate(WriteKey key, const Quat& rotation,
    bool local = true) noexcept -> WriteResult<PlaceChange>;

  //! Applies a scaling factor to the current scale.
  OXGN_SCN_API auto Scale(WriteKey key, const Vec3& scale_factor) noexcept
    -> WriteResult<PlaceChange>;

  //=== World Transform Access ===------------------------------------------//

  //! Whether an update of the scene has seen it. Before that, it has no place
  //! in the world.
  [[nodiscard]] auto HasWorldTransform() const noexcept -> bool
  {
    return has_world_transform_;
  }

  //! Gets the world transformation matrix of the last update. What was written
  //! since is not in it.
  OXGN_SCN_NDAPI auto GetWorldMatrix() const -> const Mat4&;

  //! Updates world transform from parent's world matrix (used by scene
  //! graph). True when it came out differently.
  OXGN_SCN_API auto UpdateWorldTransform(const Mat4& parent_world_matrix)
    -> bool;

  //! Updates world transform for root nodes (no parent). True when it came out
  //! differently.
  OXGN_SCN_API auto UpdateWorldTransformAsRoot() -> bool;

  //! Extracts the world-space position from the world transformation matrix.
  OXGN_SCN_NDAPI auto GetWorldPosition() const -> Vec3;

  //! Extracts the world-space rotation from the world transformation matrix.
  OXGN_SCN_NDAPI auto GetWorldRotation() const -> Quat;

  //! Extracts the world-space scale from the world transformation matrix.
  OXGN_SCN_NDAPI auto GetWorldScale() const -> Vec3;

  //! Computes the local transformation matrix from TRS components.
  OXGN_SCN_NDAPI auto GetLocalMatrix() const -> Mat4;

  //=== Dirty State Management ===------------------------------------------//

  //! Sets the dirty flag to indicate that the world matrix cache is invalid
  //! and needs to be recomputed. Called automatically by setter methods.
  auto MarkDirty() noexcept -> void { is_dirty_ = true; }

  //! Checks if the transform is dirty and needs matrix re-computation.
  [[nodiscard]] auto IsDirty() const noexcept -> bool { return is_dirty_; }

  //! Clears the dirty flag without recomputing the world matrix.
  void ForceClearDirty() noexcept { is_dirty_ = false; }

  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }
  [[nodiscard]] auto Clone() const -> std::unique_ptr<Component> override
  {
    auto clone = std::make_unique<TransformComponent>();
    clone->local_position_ = this->local_position_;
    clone->local_rotation_ = this->local_rotation_;
    clone->local_scale_ = this->local_scale_;
    // Clone starts dirty to ensure world matrix is computed fresh
    clone->is_dirty_ = true;
    return clone;
  }

protected:
  //! Updates the dependencies of this component.
  /*!
   This method is called when the component is cloned, to ensure that the
   dependencies are properly set up in the cloned component.
   */
  void UpdateDependencies(
    const std::function<Component&(TypeId)>& get_component) noexcept override
  {
    meta_data_ = &static_cast<ObjectMetadata&>(
      get_component(ObjectMetadata::ClassTypeId()));
  }

private:
  //! Takes a place over, unless it has a number that is not finite.
  template <typename NotedChange>
  auto Take(const Vec3& position, const Quat& rotation,
    const Vec3& scale) noexcept -> WriteResult<NotedChange>;
  auto TakeWorldMatrix(const Mat4& world_matrix) -> bool;

  //! Local position (translation) component in local coordinate space.
  alignas(16) Vec3 local_position_ { 0.0F, 0.0F, 0.0F };

  //! Local rotation component as normalized quaternion (w, x, y, z).
  alignas(16) Quat local_rotation_ { 1.0F, 0.0F, 0.0F, 0.0F };

  //! Local scale component (multiplicative scale factors per axis).
  alignas(16) Vec3 local_scale_ { 1.0F, 1.0F, 1.0F };

  //! Cached world transformation matrix (lazy-computed, mutable for const
  //! access).
  alignas(16) mutable Mat4 world_matrix_ { 1.0F };

  ObjectMetadata* meta_data_ { nullptr };

  //! Dirty flag indicating world matrix cache needs re-computation.
  bool is_dirty_ = true;

  bool has_world_transform_ = false;
};

OXYGEN_DIAGNOSTIC_POP

} // namespace oxygen::scene::detail
