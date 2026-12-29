//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <memory>
#include <optional>
#include <tuple>
#include <utility>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/NoStd.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Scene/Detail/RenderableComponent.h>
#include <Oxygen/Scene/Detail/SceneNode_safecall_impl.h> // IWYU pragma: keep
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/RenderablePolicies.h>
#include <Oxygen/Scene/Types/SurfaceEffect.h>

using oxygen::scene::SceneNode;
using oxygen::scene::SurfaceEffect;
using oxygen::scene::detail::RenderableComponent;

// =============================================================================
// SceneNode::Renderable Implementations
// =============================================================================

auto SceneNode::Renderable::SetGeometry(GeometryAssetPtr geometry) -> void
{
  if (!geometry) {
    LOG_F(ERROR, "Cannot set a null geometry. SceneNode: {}",
      nostd::to_string(*owner_));
    return;
  }
  if (HasGeometry()) {
    std::ignore = Write(owner_->MustHave<RenderableComponent>(),
      &RenderableComponent::SetGeometry, std::move(geometry));
    return;
  }
  SafeCall(owner_->MustExist(), [&](const SafeCallState& state) -> void {
    AttachComponent<RenderableComponent>(*state.node_impl, std::move(geometry));
  });
}

auto SceneNode::Renderable::GetGeometry() const noexcept
  -> std::shared_ptr<const data::GeometryAsset>
{
  return owner_->Read<RenderableComponent>()
    .transform([](const auto& shape) -> GeometryAssetPtr {
      return shape.get().GetGeometry();
    })
    .value_or(nullptr);
}

auto SceneNode::Renderable::Detach() noexcept -> bool
{
  return TryDetach<RenderableComponent>();
}

auto SceneNode::Renderable::HasGeometry() const noexcept -> bool
{
  return owner_->Read<RenderableComponent>().has_value();
}

auto SceneNode::Renderable::UsesFixedPolicy() const noexcept -> bool
{
  const auto shape = owner_->Read<RenderableComponent>();
  return shape && shape->get().UsesFixedPolicy();
}

auto SceneNode::Renderable::UsesDistancePolicy() const noexcept -> bool
{
  const auto shape = owner_->Read<RenderableComponent>();
  return shape && shape->get().UsesDistancePolicy();
}

auto SceneNode::Renderable::UsesScreenSpaceErrorPolicy() const noexcept -> bool
{
  const auto shape = owner_->Read<RenderableComponent>();
  return shape && shape->get().UsesScreenSpaceErrorPolicy();
}

auto SceneNode::Renderable::GetLodPolicy() const noexcept
  -> std::optional<LodPolicy>
{
  return owner_->Read<RenderableComponent>().transform(
    [](const auto& shape) -> LodPolicy { return shape.get().GetLodPolicy(); });
}

auto SceneNode::Renderable::SetLodPolicyOverride(LodPolicy policy) -> void
{
  std::ignore = Write(owner_->MustHave<RenderableComponent>(),
    &RenderableComponent::SetLodPolicyOverride, std::move(policy));
}

auto SceneNode::Renderable::ClearLodPolicyOverride() -> void
{
  std::ignore = Write(owner_->MustHave<RenderableComponent>(),
    &RenderableComponent::ClearLodPolicyOverride);
}

auto SceneNode::Renderable::HasLodPolicyOverride() const noexcept -> bool
{
  const auto shape = owner_->Read<RenderableComponent>();
  return shape && shape->get().HasLodPolicyOverride();
}

auto SceneNode::Renderable::GetFixedLod() const noexcept
  -> std::optional<data::LodIndex>
{
  return owner_->Read<RenderableComponent>().and_then(
    [](const auto& shape) -> std::optional<data::LodIndex> {
      return shape.get().GetFixedLod();
    });
}

auto SceneNode::Renderable::EffectiveLodCount() const noexcept -> std::size_t
{
  return owner_->Read<RenderableComponent>()
    .transform([](const auto& shape) -> std::size_t {
      return shape.get().EffectiveLodCount();
    })
    .value_or(0U);
}

auto SceneNode::Renderable::GetWorldBoundingSphere() const noexcept -> Vec4
{
  return owner_->Read<RenderableComponent>()
    .transform([](const auto& shape) -> Vec4 {
      return shape.get().GetWorldBoundingSphere();
    })
    .value_or(Vec4 {});
}

auto SceneNode::Renderable::GetWorldSubMeshBoundingBox(
  const data::SubmeshIndex submesh) const noexcept
  -> std::optional<std::pair<Vec3, Vec3>>
{
  return owner_->Read<RenderableComponent>().and_then(
    [&](const auto& shape) -> std::optional<std::pair<Vec3, Vec3>> {
      return shape.get().GetWorldSubMeshBoundingBox(submesh);
    });
}

auto SceneNode::Renderable::SetMaterialOverride(
  const data::SurfaceId surface, MaterialAssetPtr material) noexcept -> bool
{
  return Write(owner_->MustHave<RenderableComponent>(),
    &RenderableComponent::SetMaterialOverride, surface, std::move(material));
}

auto SceneNode::Renderable::ClearMaterialOverride(
  const data::SurfaceId surface) noexcept -> bool
{
  return SetMaterialOverride(surface, nullptr);
}

auto SceneNode::Renderable::SetVisibilityOverride(
  const data::SurfaceId surface, const bool visible) noexcept -> bool
{
  return Write(owner_->MustHave<RenderableComponent>(),
    &RenderableComponent::SetVisibilityOverride, surface, visible);
}

auto SceneNode::Renderable::ClearVisibilityOverride(
  const data::SurfaceId surface) noexcept -> bool
{
  return Write(owner_->MustHave<RenderableComponent>(),
    &RenderableComponent::ClearVisibilityOverride, surface);
}

auto SceneNode::Renderable::SetCastsShadowsOverride(
  const data::SurfaceId surface, const bool casts_shadows) noexcept -> bool
{
  return Write(owner_->MustHave<RenderableComponent>(),
    &RenderableComponent::SetCastsShadowsOverride, surface, casts_shadows);
}

auto SceneNode::Renderable::ClearCastsShadowsOverride(
  const data::SurfaceId surface) noexcept -> bool
{
  return Write(owner_->MustHave<RenderableComponent>(),
    &RenderableComponent::ClearCastsShadowsOverride, surface);
}

auto SceneNode::Renderable::SetEffect(const data::SurfaceId surface,
  const SurfaceEffect& effect, EditError* const error) noexcept -> bool
{
  return TryWrite(owner_->MustHave<RenderableComponent>(), error,
    &RenderableComponent::SetEffect, surface, effect);
}

auto SceneNode::Renderable::GetEffect(
  const data::SurfaceId surface) const noexcept -> std::optional<SurfaceEffect>
{
  return owner_->Read<RenderableComponent>().and_then(
    [&](const auto& shape) -> std::optional<SurfaceEffect> {
      return shape.get().GetEffect(surface);
    });
}

auto SceneNode::Renderable::IsSubmeshVisible(const data::LodIndex lod,
  const data::SubmeshIndex submesh) const noexcept -> bool
{
  const auto shape = owner_->Read<RenderableComponent>();
  return shape && shape->get().IsSubmeshVisible(lod, submesh);
}

auto SceneNode::Renderable::SubmeshCastsShadows(const data::LodIndex lod,
  const data::SubmeshIndex submesh) const noexcept -> bool
{
  const auto shape = owner_->Read<RenderableComponent>();
  return shape && shape->get().SubmeshCastsShadows(lod, submesh);
}

auto SceneNode::Renderable::ResolveSubmeshMaterial(const data::LodIndex lod,
  const data::SubmeshIndex submesh) const noexcept -> MaterialAssetPtr
{
  return owner_->Read<RenderableComponent>()
    .transform([&](const auto& shape) -> MaterialAssetPtr {
      return shape.get().ResolveSubmeshMaterial(lod, submesh);
    })
    .value_or(nullptr);
}
