//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/Types/RenderablePolicies.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Scene/Types/SurfaceEffect.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::data {
class GeometryAsset;
class MaterialAsset;
} // namespace oxygen::data

namespace oxygen::scene::detail {

//! Draws one geometry asset, with this instance's overrides of its defaults.
/*!
 The overrides are the scene schema's asset-sourced properties: per surface,
 `Material`, `Visibility` and `CastsShadows`; per renderable, the LOD policy.
 Without an override a surface takes the geometry's default, and a geometry
 that declares none takes the schema's default.

 Surface overrides are kept by SurfaceId. Replacing the geometry with one of
 the same identity keeps those of the surfaces it still declares; any other
 geometry drops them. The LOD policy override is kept across replacement.
 Edits and replacement resolve the overrides into a per-submesh state, which
 drawing reads without identity lookups.
*/
class RenderableComponent final : public Component {
  OXYGEN_COMPONENT(RenderableComponent)
  OXYGEN_COMPONENT_LISTED
  OXYGEN_COMPONENT_REQUIRES(TransformComponent)

public:
  using LodPolicy = scene::LodPolicy;
  //! What the scene notes when it comes to a node or goes from it.
  using Change = LookChange;

  // Preferred: full geometry asset with LODs and submeshes
  OXGN_SCN_API explicit RenderableComponent(
    std::shared_ptr<const data::GeometryAsset> geometry);

  ~RenderableComponent() override = default;

  RenderableComponent(const RenderableComponent&) = default;
  RenderableComponent(RenderableComponent&&) = default;
  // To assign would change it without the scene knowing.
  auto operator=(const RenderableComponent&) -> RenderableComponent& = delete;
  auto operator=(RenderableComponent&&) -> RenderableComponent& = delete;

  // Revisions. The update of the scene counts, and sets them.
  [[nodiscard]] auto GetLookRevision() const noexcept -> LookRevision
  {
    return look_revision_;
  }
  auto SetLookRevision(WriteKey /*key*/, const LookRevision revision) noexcept
    -> void
  {
    look_revision_ = revision;
  }
  //! Another one when an effect changes, and nothing else of the look.
  [[nodiscard]] auto GetEffectRevision() const noexcept -> EffectRevision
  {
    return effect_revision_;
  }
  auto SetEffectRevision(
    WriteKey /*key*/, const EffectRevision revision) noexcept -> void
  {
    effect_revision_ = revision;
  }
  [[nodiscard]] auto GetPlaceRevision() const noexcept -> PlaceRevision
  {
    return place_revision_;
  }
  auto SetPlaceRevision(WriteKey /*key*/, const PlaceRevision revision) noexcept
    -> void
  {
    place_revision_ = revision;
  }

  [[nodiscard]] auto GetStartRevision() const noexcept -> StartRevision
  {
    return start_revision_;
  }
  auto SetStartRevision(WriteKey /*key*/, const StartRevision revision) noexcept
    -> void
  {
    start_revision_ = revision;
  }

  // Geometry API
  OXGN_SCN_API auto SetGeometry(
    WriteKey key, std::shared_ptr<const data::GeometryAsset> geometry)
    -> WriteResult<LookChange>;

  [[nodiscard]] auto GetGeometry() const noexcept
    -> const std::shared_ptr<const data::GeometryAsset>&
  {
    return geometry_asset_;
  }

  OXGN_SCN_NDAPI auto UsesFixedPolicy() const noexcept -> bool;
  OXGN_SCN_NDAPI auto UsesDistancePolicy() const noexcept -> bool;
  OXGN_SCN_NDAPI auto UsesScreenSpaceErrorPolicy() const noexcept -> bool;

  //! The LOD policy in effect: the override, else the geometry's default,
  //! else the schema's default.
  [[nodiscard]] auto GetLodPolicy() const noexcept -> const LodPolicy&
  {
    return policy_;
  }

  //! Selects LODs with `policy` instead of the geometry's default.
  OXGN_SCN_API auto SetLodPolicyOverride(WriteKey key, LodPolicy policy)
    -> WriteResult<LookChange>;
  //! Returns to the geometry's default LOD policy.
  OXGN_SCN_API auto ClearLodPolicyOverride(WriteKey key)
    -> WriteResult<LookChange>;
  OXGN_SCN_NDAPI auto HasLodPolicyOverride() const noexcept -> bool;

  //! The LOD that every view shows, because the policy says so or there is no
  //! other. Empty when each view chooses its own.
  OXGN_SCN_NDAPI auto GetFixedLod() const noexcept
    -> std::optional<data::LodIndex>;
  OXGN_SCN_NDAPI auto EffectiveLodCount() const noexcept -> std::size_t;

  // Bounds and transform hook
  void OnWorldTransformUpdated(const Mat4& world);

  //! World sphere (center.xyz, radius.w) of the fixed LOD, or of the whole
  //! asset when each view chooses. All zero without a geometry.
  [[nodiscard]] auto GetWorldBoundingSphere() const noexcept -> Vec4
  {
    return world_bounding_sphere_;
  }

  //! The world sphere of one LOD, or of the whole asset without one.
  OXGN_SCN_NDAPI auto GetWorldBoundingSphere(
    std::optional<data::LodIndex> lod) const noexcept -> Vec4;

  //! The same at another place in the world than its own.
  OXGN_SCN_NDAPI auto ComputeBoundingSphereAt(const Mat4& world,
    std::optional<data::LodIndex> lod) const noexcept -> Vec4;

  //! World AABB of a submesh of one LOD, computed on demand.
  OXGN_SCN_NDAPI auto GetWorldSubMeshBoundingBox(
    data::LodIndex lod, data::SubmeshIndex submesh) const noexcept
    -> std::optional<std::pair<Vec3, Vec3>>;

  //! World AABB of a submesh of the fixed LOD, or of the finest one when each
  //! view chooses.
  OXGN_SCN_NDAPI auto GetWorldSubMeshBoundingBox(
    data::SubmeshIndex submesh) const noexcept
    -> std::optional<std::pair<Vec3, Vec3>>;

  //=== Surface overrides ==================================================//

  // All of them are refused when the geometry does not declare the surface.

  //! Binds `material` to every submesh of `surface`; nullptr clears the
  //! override.
  OXGN_SCN_API auto SetMaterialOverride(WriteKey key, data::SurfaceId surface,
    std::shared_ptr<const data::MaterialAsset> material) noexcept
    -> WriteResult<LookChange>;

  //! Shows or hides `surface`.
  OXGN_SCN_API auto SetVisibilityOverride(WriteKey key, data::SurfaceId surface,
    bool visible) noexcept -> WriteResult<LookChange>;
  OXGN_SCN_API auto ClearVisibilityOverride(
    WriteKey key, data::SurfaceId surface) noexcept -> WriteResult<LookChange>;

  //! Sets whether `surface` casts shadows.
  OXGN_SCN_API auto SetCastsShadowsOverride(
    WriteKey key, data::SurfaceId surface, bool casts_shadows) noexcept
    -> WriteResult<LookChange>;
  OXGN_SCN_API auto ClearCastsShadowsOverride(
    WriteKey key, data::SurfaceId surface) noexcept -> WriteResult<LookChange>;

  //! Lays an effect over the material of `surface`. It stays when the surface
  //! gets another material.
  OXGN_SCN_API auto SetEffect(WriteKey key, data::SurfaceId surface,
    const SurfaceEffect& effect) -> WriteResult<EffectChange>;
  //! Empty when the geometry does not declare the surface.
  OXGN_SCN_NDAPI auto GetEffect(data::SurfaceId surface) const noexcept
    -> std::optional<SurfaceEffect>;
  //! The effect of the surface bound to the submesh. The neutral one for a
  //! submesh the geometry does not have.
  OXGN_SCN_NDAPI auto GetSubmeshEffect(data::LodIndex lod,
    data::SubmeshIndex submesh) const noexcept -> SurfaceEffect;

  //! Whether the surface bound to the submesh is visible; false for a submesh
  //! the geometry does not have.
  OXGN_SCN_NDAPI auto IsSubmeshVisible(
    data::LodIndex lod, data::SubmeshIndex submesh) const noexcept -> bool;

  //! Whether the surface bound to the submesh casts shadows: it is visible and
  //! its CastsShadows is on. The node's own shadow flag is not included.
  OXGN_SCN_NDAPI auto SubmeshCastsShadows(
    data::LodIndex lod, data::SubmeshIndex submesh) const noexcept -> bool;

  //! Resolves the effective material applying override → submesh → default.
  OXGN_SCN_NDAPI auto ResolveSubmeshMaterial(
    data::LodIndex lod, data::SubmeshIndex submesh) const noexcept
    -> std::shared_ptr<const data::MaterialAsset>;

  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }

  [[nodiscard]] auto Clone() const -> std::unique_ptr<Component> override
  {
    auto copy = std::make_unique<RenderableComponent>(*this);
    // The scene of the copy counts anew.
    copy->look_revision_ = {};
    copy->effect_revision_ = {};
    copy->place_revision_ = {};
    copy->start_revision_ = {};
    return copy;
  }

protected:
  //! Takes the node's world transform when it is already resolved, so bounds
  //! are right for geometry attached to a placed node. A dirty transform
  //! reaches the renderable through the next scene update.
  OXGN_SCN_API auto UpdateDependencies(
    const std::function<Component&(TypeId)>& get_component) noexcept
    -> void override;

private:
  struct LodBounds {
    Vec3 mesh_bbox_min { 0.0F, 0.0F, 0.0F };
    Vec3 mesh_bbox_max { 0.0F, 0.0F, 0.0F };
    Vec4 mesh_sphere { 0.0F, 0.0F, 0.0F, 0.0F };
    std::vector<std::pair<Vec3, Vec3>> submesh_aabbs; // local
    //! World AABB per submesh, computed on demand and reset when the world
    //! transform changes. Sized with the local bounds, so reading it
    //! never allocates.
    mutable std::vector<std::optional<std::pair<Vec3, Vec3>>>
      submesh_world_aabbs;
  };

  //! This instance's overrides of one surface's asset defaults.
  struct SurfaceOverrides {
    std::shared_ptr<const data::MaterialAsset> material;
    std::optional<bool> visible;
    std::optional<bool> casts_shadows;
    SurfaceEffect effect;
  };

  //! What drawing reads for one submesh, resolved from its surface.
  struct SubmeshState {
    bool visible { true };
    bool casts_shadows { true };
    std::shared_ptr<const data::MaterialAsset> override_material;
    SurfaceEffect effect;
  };

  void RebuildLocalBoundsCache();
  void RecomputeWorldBoundingSphere() noexcept;
  void InvalidateWorldAabbCache() const noexcept;
  void RebuildSubmeshStateCache(
    const data::GeometryAsset* previous_geometry = nullptr);
  void ResolveLodPolicy();
  void ResolveSurface(std::size_t index) noexcept;
  [[nodiscard]] auto FindSubmeshState(
    data::LodIndex lod, data::SubmeshIndex submesh) const noexcept
    -> observer_ptr<const SubmeshState>;
  //! Where the surface is in the inventory. Empty when it is not.
  [[nodiscard]] auto IndexOf(data::SurfaceId surface) const noexcept
    -> std::optional<std::size_t>;
  //! Gives one of the overrides of a surface another value. The scene notes it
  //! as `Noted`.
  template <typename Noted, typename Value>
  auto Override(data::SurfaceId surface, Value SurfaceOverrides::* which,
    Value value) noexcept -> WriteResult<Noted>;

  LookRevision look_revision_;
  EffectRevision effect_revision_;
  PlaceRevision place_revision_;
  StartRevision start_revision_;

  // Preferred data
  std::shared_ptr<const data::GeometryAsset> geometry_asset_;

  // This instance's LOD policy, replacing the geometry's default when set.
  std::optional<LodPolicy> lod_policy_override_;

  // LOD policy in effect, resolved on geometry and override changes.
  LodPolicy policy_ { FixedPolicy {} };

  // Per-LOD and per-submesh local bounds cache (rebuilt on SetGeometry)
  std::vector<LodBounds> lod_bounds_;

  // Surface overrides in the current inventory's declaration order.
  // Resolved into submesh_state_ only on edits and geometry replacement.
  std::vector<SurfaceOverrides> surface_overrides_;

  // World transform state and derived bounds
  Mat4 world_matrix_ { 1.0F };
  Vec4 world_bounding_sphere_ { 0.0F, 0.0F, 0.0F, 0.0F };

  // Per-LOD submesh state resolved from the surface overrides and defaults.
  std::vector<std::vector<SubmeshState>> submesh_state_;
};

} // namespace oxygen::scene::detail
