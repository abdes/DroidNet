//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <utility>
#include <variant>
#include <vector>

#include <glm/common.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_access.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/Schema/Generated.SceneComponents.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Data/SurfaceInventory.h>
#include <Oxygen/Scene/Detail/RenderableComponent.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/Types/RenderablePolicies.h>
#include <Oxygen/Scene/Types/SurfaceEffect.h>

using oxygen::scene::detail::RenderableComponent;

auto RenderableComponent::UsesFixedPolicy() const noexcept -> bool
{
  return std::holds_alternative<FixedPolicy>(policy_);
}

auto RenderableComponent::UsesDistancePolicy() const noexcept -> bool
{
  return std::holds_alternative<DistancePolicy>(policy_);
}

auto RenderableComponent::UsesScreenSpaceErrorPolicy() const noexcept -> bool
{
  return std::holds_alternative<ScreenSpaceErrorPolicy>(policy_);
}

auto RenderableComponent::HasLodPolicyOverride() const noexcept -> bool
{
  return lod_policy_override_.has_value();
}

auto RenderableComponent::SetLodPolicyOverride(
  WriteKey /*key*/, LodPolicy policy) -> WriteResult<LookChange>
{
  if (lod_policy_override_ == policy) {
    return WriteResult<LookChange>::Same();
  }
  lod_policy_override_ = std::move(policy);
  ResolveLodPolicy();
  return WriteResult<LookChange>::Changed();
}

auto RenderableComponent::ClearLodPolicyOverride(WriteKey /*key*/)
  -> WriteResult<LookChange>
{
  if (!lod_policy_override_.has_value()) {
    return WriteResult<LookChange>::Same();
  }
  lod_policy_override_.reset();
  ResolveLodPolicy();
  return WriteResult<LookChange>::Changed();
}

void RenderableComponent::ResolveLodPolicy()
{
  if (lod_policy_override_.has_value()) {
    policy_ = *lod_policy_override_;
  } else if (geometry_asset_ && geometry_asset_->DefaultLodPolicy()) {
    policy_ = MakeLodPolicy(*geometry_asset_->DefaultLodPolicy());
  } else {
    policy_ = MakeLodPolicy(data::schema::geometry::kLodPolicyDefault);
  }
  RecomputeWorldBoundingSphere();
}

RenderableComponent::RenderableComponent(
  std::shared_ptr<const data::GeometryAsset> geometry)
  : geometry_asset_(std::move(geometry))
{
  // Build the caches now, so queries like IsSubmeshVisible() work without a
  // SetGeometry() call.
  RebuildLocalBoundsCache();
  RebuildSubmeshStateCache();
  ResolveLodPolicy();
}

auto RenderableComponent::GetFixedLod() const noexcept
  -> std::optional<data::LodIndex>
{
  const auto lod_count = EffectiveLodCount();
  if (lod_count == 0) {
    return std::nullopt;
  }
  if (const auto* const fixed = std::get_if<FixedPolicy>(&policy_)) {
    return fixed->Clamp(lod_count);
  }
  return lod_count == 1 ? std::optional { data::LodIndex {} } : std::nullopt;
}

auto RenderableComponent::EffectiveLodCount() const noexcept -> std::size_t
{
  return geometry_asset_ ? geometry_asset_->LodCount() : 0U;
}

//=== Local bounds cache and world bounds recompute ===--------------------//

auto RenderableComponent::SetGeometry(
  WriteKey /*key*/, std::shared_ptr<const data::GeometryAsset> geometry)
  -> WriteResult<LookChange>
{
  if (geometry_asset_.get() == geometry.get()) {
    return WriteResult<LookChange>::Same();
  }

  const auto previous_geometry = std::move(geometry_asset_);
  geometry_asset_ = std::move(geometry);

  RebuildLocalBoundsCache();
  RebuildSubmeshStateCache(previous_geometry.get());
  ResolveLodPolicy();
  return WriteResult<LookChange>::Changed();
}

void RenderableComponent::RebuildLocalBoundsCache()
{
  lod_bounds_.clear();
  if (!geometry_asset_) {
    return;
  }

  const auto meshes = geometry_asset_->Meshes();
  lod_bounds_.resize(meshes.size());

  for (auto&& [lb, mesh_ptr] : std::views::zip(lod_bounds_, meshes)) {
    if (!mesh_ptr) {
      continue;
    }

    lb.mesh_bbox_min = mesh_ptr->BoundingBoxMin();
    lb.mesh_bbox_max = mesh_ptr->BoundingBoxMax();
    lb.mesh_sphere = mesh_ptr->BoundingSphere();

    const auto submeshes = mesh_ptr->SubMeshes();
    lb.submesh_aabbs.reserve(submeshes.size());
    for (const auto& sm : submeshes) {
      lb.submesh_aabbs.emplace_back(sm.BoundingBoxMin(), sm.BoundingBoxMax());
    }
    lb.submesh_world_aabbs.resize(submeshes.size());
  }
}

void RenderableComponent::RebuildSubmeshStateCache(
  const data::GeometryAsset* previous_geometry)
{
  auto previous_overrides = std::move(surface_overrides_);
  surface_overrides_.clear();
  submesh_state_.clear();
  if (!geometry_asset_) {
    return;
  }
  const auto& surfaces = geometry_asset_->Surfaces().surfaces;
  surface_overrides_.resize(surfaces.size());
  const auto meshes = geometry_asset_->Meshes();
  submesh_state_.resize(meshes.size());
  for (auto&& [lod_states, mesh] : std::views::zip(submesh_state_, meshes)) {
    lod_states.resize(mesh->SubMeshes().size());
  }
  const auto same_geometry = previous_geometry != nullptr
    && !previous_geometry->GetAssetKey().IsNil()
    && previous_geometry->GetAssetKey() == geometry_asset_->GetAssetKey();
  const auto& previous_surfaces = same_geometry
    ? previous_geometry->Surfaces().surfaces
    : std::vector<data::Surface> {};
  for (std::size_t index = 0; index < surfaces.size(); ++index) {
    const auto previous = std::ranges::find(previous_surfaces,
      surfaces.at(index).surface_id, &data::Surface::surface_id);
    if (previous != previous_surfaces.end()) {
      surface_overrides_.at(index)
        = std::move(previous_overrides.at(static_cast<std::size_t>(
          std::distance(previous_surfaces.begin(), previous))));
    }
    ResolveSurface(index);
  }
}

void RenderableComponent::ResolveSurface(const std::size_t index) noexcept
{
  const auto& surface = geometry_asset_->Surfaces().surfaces.at(index);
  const auto& overrides = surface_overrides_.at(index);
  const auto defaults = surface.defaults.value_or(data::SurfaceDefaults {
    .visible = data::schema::geometry::surface::kVisibilityDefault,
    .casts_shadows = data::schema::geometry::surface::kCastsShadowsDefault,
  });
  const auto visible = overrides.visible.value_or(defaults.visible);
  const auto casts_shadows
    = visible && overrides.casts_shadows.value_or(defaults.casts_shadows);
  for (const auto& binding : surface.bindings) {
    submesh_state_.at(binding.lod_index.get()).at(binding.submesh_index.get())
      = SubmeshState {
          .visible = visible,
          .casts_shadows = casts_shadows,
          .override_material = overrides.material,
          .effect = overrides.effect,
        };
  }
}

static inline auto MaxScaleFromMatrix(const glm::mat4& m) noexcept -> float
{
  // Columns represent basis vectors (assuming column-major GLM). Compute their
  // lengths and take the maximum as conservative uniform scale for sphere.
  const auto sx = glm::length(glm::vec3(glm::column(m, 0)));
  const auto sy = glm::length(glm::vec3(glm::column(m, 1)));
  const auto sz = glm::length(glm::vec3(glm::column(m, 2)));
  return (std::max)({ sx, sy, sz });
}

static inline auto TransformPoint(
  const glm::mat4& m, const glm::vec3& p) noexcept -> glm::vec3
{
  return { m * glm::vec4(p, 1.0F) };
}

static inline auto SphereFromBounds(const glm::vec3& bounds_min,
  const glm::vec3& bounds_max) noexcept -> glm::vec4
{
  const auto center = 0.5F * (bounds_min + bounds_max);
  const auto radius = 0.5F * glm::length(bounds_max - bounds_min);
  return { center.x, center.y, center.z, radius };
}

static inline auto IsFiniteVec3(const glm::vec3& v) noexcept -> bool
{
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

static inline auto IsUsableBounds(
  const glm::vec3& bounds_min, const glm::vec3& bounds_max) noexcept -> bool
{
  return IsFiniteVec3(bounds_min) && IsFiniteVec3(bounds_max)
    && bounds_max.x >= bounds_min.x && bounds_max.y >= bounds_min.y
    && bounds_max.z >= bounds_min.z;
}

static inline auto IsUsableSphere(const glm::vec4& sphere) noexcept -> bool
{
  return std::isfinite(sphere.x) && std::isfinite(sphere.y)
    && std::isfinite(sphere.z) && std::isfinite(sphere.w) && sphere.w > 0.0F;
}

void RenderableComponent::RecomputeWorldBoundingSphere() noexcept
{
  world_bounding_sphere_
    = ComputeBoundingSphereAt(world_matrix_, GetFixedLod());
}

auto RenderableComponent::GetWorldBoundingSphere(
  const std::optional<data::LodIndex> lod) const noexcept -> glm::vec4
{
  return lod == GetFixedLod() ? world_bounding_sphere_
                              : ComputeBoundingSphereAt(world_matrix_, lod);
}

auto RenderableComponent::ComputeBoundingSphereAt(const glm::mat4& world,
  const std::optional<data::LodIndex> lod) const noexcept -> glm::vec4
{
  constexpr auto kNone = glm::vec4 { 0.0F, 0.0F, 0.0F, 0.0F };
  if (!geometry_asset_) {
    return kNone;
  }

  auto local_sphere = kNone;
  if (lod.has_value() && lod->get() < geometry_asset_->LodCount()) {
    const auto& mesh_ptr = geometry_asset_->MeshAt(*lod);
    if (mesh_ptr) {
      local_sphere = mesh_ptr->BoundingSphere();
      if (!IsUsableSphere(local_sphere)) {
        const auto mesh_bounds_min = mesh_ptr->BoundingBoxMin();
        const auto mesh_bounds_max = mesh_ptr->BoundingBoxMax();
        if (IsUsableBounds(mesh_bounds_min, mesh_bounds_max)) {
          local_sphere = SphereFromBounds(mesh_bounds_min, mesh_bounds_max);
        }
      }
    }
  }

  if (!IsUsableSphere(local_sphere)) {
    const auto asset_bounds_min = geometry_asset_->BoundingBoxMin();
    const auto asset_bounds_max = geometry_asset_->BoundingBoxMax();
    if (IsUsableBounds(asset_bounds_min, asset_bounds_max)) {
      local_sphere = SphereFromBounds(asset_bounds_min, asset_bounds_max);
    }
  }

  if (!IsUsableSphere(local_sphere)) {
    // An asset that was made at run time may have no box of its own.
    return lod.has_value() || geometry_asset_->LodCount() == 0
      ? kNone
      : ComputeBoundingSphereAt(world, data::LodIndex {});
  }

  // Transform sphere: center by full transform, radius by max-scale
  const auto world_center = TransformPoint(
    world, glm::vec3 { local_sphere.x, local_sphere.y, local_sphere.z });
  const float s = MaxScaleFromMatrix(world);
  return { world_center.x, world_center.y, world_center.z, local_sphere.w * s };
}

void RenderableComponent::InvalidateWorldAabbCache() const noexcept
{
  for (const auto& lb : lod_bounds_) {
    std::ranges::fill(lb.submesh_world_aabbs, std::nullopt);
  }
}

auto RenderableComponent::GetWorldSubMeshBoundingBox(
  const data::SubmeshIndex submesh) const noexcept
  -> std::optional<std::pair<glm::vec3, glm::vec3>>
{
  return GetWorldSubMeshBoundingBox(
    GetFixedLod().value_or(data::LodIndex {}), submesh);
}

auto RenderableComponent::GetWorldSubMeshBoundingBox(
  const data::LodIndex lod, const data::SubmeshIndex submesh) const noexcept
  -> std::optional<std::pair<glm::vec3, glm::vec3>>
{
  if (lod.get() >= lod_bounds_.size()) {
    return std::nullopt;
  }
  const auto& lb
    = *std::next(lod_bounds_.begin(), static_cast<std::ptrdiff_t>(lod.get()));
  if (submesh.get() >= lb.submesh_aabbs.size()
    || submesh.get() >= lb.submesh_world_aabbs.size()) {
    return std::nullopt;
  }

  const auto offset = static_cast<std::ptrdiff_t>(submesh.get());
  auto& slot = *std::next(lb.submesh_world_aabbs.begin(), offset);
  if (slot.has_value()) {
    return slot; // cached
  }

  // Compute world AABB by transforming 8 corners of local AABB
  const auto [bmin, bmax] = *std::next(lb.submesh_aabbs.begin(), offset);
  const auto corners = std::array<glm::vec3, 8> {
    glm::vec3 { bmin.x, bmin.y, bmin.z },
    glm::vec3 { bmax.x, bmin.y, bmin.z },
    glm::vec3 { bmin.x, bmax.y, bmin.z },
    glm::vec3 { bmin.x, bmin.y, bmax.z },
    glm::vec3 { bmax.x, bmax.y, bmin.z },
    glm::vec3 { bmax.x, bmin.y, bmax.z },
    glm::vec3 { bmin.x, bmax.y, bmax.z },
    glm::vec3 { bmax.x, bmax.y, bmax.z },
  };

  glm::vec3 wmin { std::numeric_limits<float>::infinity() };
  glm::vec3 wmax { -std::numeric_limits<float>::infinity() };

  for (const auto& corner : corners) {
    const auto wc = TransformPoint(world_matrix_, corner);
    wmin = glm::min(wmin, wc);
    wmax = glm::max(wmax, wc);
  }

  slot = std::make_pair(wmin, wmax);
  return slot;
}

//=== Submesh visibility and material overrides ==========================//

auto RenderableComponent::FindSubmeshState(
  const data::LodIndex lod, const data::SubmeshIndex submesh) const noexcept
  -> observer_ptr<const SubmeshState>
{
  if (lod.get() >= submesh_state_.size()) {
    return nullptr;
  }
  const auto& lod_states = submesh_state_.at(lod.get());
  if (submesh.get() >= lod_states.size()) {
    return nullptr;
  }
  return observer_ptr { &lod_states.at(submesh.get()) };
}

auto RenderableComponent::IsSubmeshVisible(const data::LodIndex lod,
  const data::SubmeshIndex submesh) const noexcept -> bool
{
  const auto state = FindSubmeshState(lod, submesh);
  return state != nullptr && state->visible;
}

auto RenderableComponent::SubmeshCastsShadows(const data::LodIndex lod,
  const data::SubmeshIndex submesh) const noexcept -> bool
{
  const auto state = FindSubmeshState(lod, submesh);
  return state != nullptr && state->casts_shadows;
}

auto RenderableComponent::IndexOf(
  const oxygen::data::SurfaceId surface) const noexcept
  -> std::optional<std::size_t>
{
  if (!geometry_asset_) {
    return std::nullopt;
  }
  const auto& surfaces = geometry_asset_->Surfaces().surfaces;
  const auto declaration
    = std::ranges::find(surfaces, surface, &data::Surface::surface_id);
  if (declaration == surfaces.end()) {
    return std::nullopt;
  }
  return static_cast<std::size_t>(std::distance(surfaces.begin(), declaration));
}

template <typename Noted, typename Value>
auto RenderableComponent::Override(const oxygen::data::SurfaceId surface,
  Value SurfaceOverrides::* const which, Value value) noexcept
  -> WriteResult<Noted>
{
  const auto index = IndexOf(surface);
  if (!index) {
    return WriteResult<Noted>::Refused({
      .field = "surface",
      .message = geometry_asset_ ? "The geometry has no such surface"
                                 : "The shape has no geometry",
    });
  }
  auto& current = surface_overrides_.at(*index).*which;
  if (current == value) {
    return WriteResult<Noted>::Same();
  }
  current = std::move(value);
  ResolveSurface(*index);
  return WriteResult<Noted>::Changed();
}

auto RenderableComponent::SetEffect(
  WriteKey /*key*/, const data::SurfaceId surface, const SurfaceEffect& effect)
  -> WriteResult<EffectChange>
{
  if (auto problem = ValidateEffect(effect)) {
    return WriteResult<EffectChange>::Refused(*std::move(problem));
  }
  return Override<EffectChange>(surface, &SurfaceOverrides::effect, effect);
}

auto RenderableComponent::GetEffect(
  const data::SurfaceId surface) const noexcept -> std::optional<SurfaceEffect>
{
  return IndexOf(surface).transform(
    [this](const std::size_t index) -> SurfaceEffect {
      return surface_overrides_.at(index).effect;
    });
}

auto RenderableComponent::GetSubmeshEffect(const data::LodIndex lod,
  const data::SubmeshIndex submesh) const noexcept -> SurfaceEffect
{
  const auto state = FindSubmeshState(lod, submesh);
  return state != nullptr ? state->effect : SurfaceEffect {};
}

auto RenderableComponent::SetMaterialOverride(WriteKey /*key*/,
  const data::SurfaceId surface,
  std::shared_ptr<const data::MaterialAsset> material) noexcept
  -> WriteResult<LookChange>
{
  return Override<LookChange>(
    surface, &SurfaceOverrides::material, std::move(material));
}

auto RenderableComponent::SetVisibilityOverride(
  WriteKey /*key*/, const data::SurfaceId surface, const bool visible) noexcept
  -> WriteResult<LookChange>
{
  return Override<LookChange>(
    surface, &SurfaceOverrides::visible, std::optional { visible });
}

auto RenderableComponent::ClearVisibilityOverride(WriteKey /*key*/,
  const data::SurfaceId surface) noexcept -> WriteResult<LookChange>
{
  return Override<LookChange>(
    surface, &SurfaceOverrides::visible, std::optional<bool> {});
}

auto RenderableComponent::SetCastsShadowsOverride(WriteKey /*key*/,
  const data::SurfaceId surface, const bool casts_shadows) noexcept
  -> WriteResult<LookChange>
{
  return Override<LookChange>(
    surface, &SurfaceOverrides::casts_shadows, std::optional { casts_shadows });
}

auto RenderableComponent::ClearCastsShadowsOverride(WriteKey /*key*/,
  const data::SurfaceId surface) noexcept -> WriteResult<LookChange>
{
  return Override<LookChange>(
    surface, &SurfaceOverrides::casts_shadows, std::optional<bool> {});
}

auto RenderableComponent::ResolveSubmeshMaterial(
  const data::LodIndex lod, const data::SubmeshIndex submesh) const noexcept
  -> std::shared_ptr<const data::MaterialAsset>
{
  bool had_override = false;
  bool had_asset = false;
  // 1) Override if set
  if (lod.get() < submesh_state_.size()) {
    const auto& lod_states = submesh_state_.at(lod.get());
    if (submesh.get() < lod_states.size()) {
      const auto& ov = lod_states.at(submesh.get()).override_material;
      if (ov) {
        had_override = true;
        return ov;
      }
    }
  }

  // 2) Submesh material from asset
  if (geometry_asset_) {
    const auto& mesh_ptr = geometry_asset_->MeshAt(lod);
    if (mesh_ptr) {
      const auto submeshes = mesh_ptr->SubMeshes();
      if (submesh.get() < submeshes.size()) {
        auto mat = std::next(
          submeshes.begin(), static_cast<std::ptrdiff_t>(submesh.get()))
                     ->Material();
        if (mat) {
          had_asset = true;
          return mat;
        }
      }
    }
  }

  // 3) Fallback to default (or debug) material
  if (!had_override && !had_asset) {
    LOG_F(WARNING,
      "RenderableComponent::ResolveSubmeshMaterial: Missing material (lod={}, "
      "sm={}). "
      "Using default material.",
      lod, submesh);
  }
  auto fallback = data::MaterialAsset::CreateDefault();
  if (fallback) {
    return fallback;
  }
  LOG_F(ERROR,
    "RenderableComponent::ResolveSubmeshMaterial: Failed to create default "
    "material "
    "(lod={}, sm={}). Using debug material.",
    lod, submesh);
  return data::MaterialAsset::CreateDebug();
}

void RenderableComponent::OnWorldTransformUpdated(const glm::mat4& world)
{
  world_matrix_ = world;
  RecomputeWorldBoundingSphere();
  InvalidateWorldAabbCache();
}

auto RenderableComponent::UpdateDependencies(
  const std::function<Component&(TypeId)>& get_component) noexcept -> void
{
  const auto& transform = static_cast<const TransformComponent&>(
    get_component(TransformComponent::ClassTypeId()));
  if (transform.HasWorldTransform()) {
    OnWorldTransformUpdated(transform.GetWorldMatrix());
  }
}
