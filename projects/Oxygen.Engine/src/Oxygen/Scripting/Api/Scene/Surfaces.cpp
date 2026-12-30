//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/StableId.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Data/SurfaceInventory.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/SurfaceEffect.h>
#include <Oxygen/Scripting/Api/Scene/AssetChoices.h>
#include <Oxygen/Scripting/Api/Scene/ShownNodes.h>
#include <Oxygen/Scripting/Api/Scene/Surfaces.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/MayLeaveOut.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/WhileThere.h>

namespace oxygen::scripting::api::scene {

using oxygen::scene::SurfaceEffect;
using oxygen::scene::ValidateEffect;

namespace {

  //! Whether the surface wears this material now, in any level of detail.
  auto Wears(const SceneNode::Renderable& renderable,
    const data::Surface& surface, const data::AssetKey& material) -> bool
  {
    return std::ranges::any_of(
      surface.bindings, [&](const data::SurfaceBinding& place) -> bool {
        const auto worn = renderable.ResolveSubmeshMaterial(
          place.lod_index, place.submesh_index);
        return worn != nullptr && worn->GetAssetKey() == material;
      });
  }

  auto Collect(const EngineAccess& engine, const SurfaceSelection& selection)
    -> std::vector<Surface>
  {
    auto found = std::vector<Surface> {};
    const auto& worn = selection.Worn();
    for (const auto& node : NodesThatShow(engine, selection.Thing())) {
      const auto renderable = node.GetRenderable();
      const auto geometry = renderable.GetGeometry();
      for (const auto& surface : geometry->Surfaces().surfaces) {
        if (!worn || Wears(renderable, surface, *worn)) {
          found.emplace_back(node, surface.surface_id);
        }
      }
    }
    return found;
  }

  //! Does the same with each surface. False when there is none.
  template <typename Change>
  auto ChangeAll(const EngineAccess& engine, const SurfaceSelection& selection,
    const Change& change) -> bool
  {
    auto surfaces = Collect(engine, selection);
    for (auto& surface : surfaces) {
      change(surface);
    }
    return !surfaces.empty();
  }

  auto Wear(Surface& surface, const MaterialPtr& material) -> bool
  {
    return surface.IsThere()
      && surface.Node().GetRenderable().SetMaterialOverride(
        surface.Id(), material);
  }

  auto Show(Surface& surface, const bool visible) -> bool
  {
    return surface.IsThere()
      && surface.Node().GetRenderable().SetVisibilityOverride(
        surface.Id(), visible);
  }

  auto CastShadows(Surface& surface, const bool casts_shadows) -> bool
  {
    return surface.IsThere()
      && surface.Node().GetRenderable().SetCastsShadowsOverride(
        surface.Id(), casts_shadows);
  }

  //! A value that makes no sense is a mistake, whether there is a surface or
  //! not.
  auto FindMistake(const SurfaceEffect& effect) -> std::optional<Mistake>
  {
    return ValidateEffect(effect).transform(
      [](const oxygen::scene::EditError& why) -> Mistake {
        return { .message = why.message };
      });
  }

  //! Gives one of the values of an effect to a surface.
  template <typename Value>
  auto Lay(Surface& surface, Value SurfaceEffect::* const which,
    const Value& value) -> bool
  {
    const auto renderable = surface.Node().GetRenderable();
    auto effect = renderable.GetEffect(surface.Id());
    if (!effect) {
      return false;
    }
    (*effect).*which = value;
    return surface.Node().GetRenderable().SetEffect(surface.Id(), *effect);
  }

  //! The effect that has only this value. It tells if the value makes sense.
  template <typename Value>
  auto EffectWith(Value SurfaceEffect::* const which, const Value& value)
    -> SurfaceEffect
  {
    auto effect = SurfaceEffect {};
    effect.*which = value;
    return effect;
  }

  template <typename Value>
  auto LayOnOne(Surface& surface, Value SurfaceEffect::* const which,
    const Value& value) -> Result<bool, Mistake>
  {
    if (auto mistake = FindMistake(EffectWith(which, value))) {
      return Err(*std::move(mistake));
    }
    return Ok(Lay(surface, which, value));
  }

  template <typename Value>
  auto LayOnAll(const EngineAccess& engine, const SurfaceSelection& selection,
    Value SurfaceEffect::* const which, const Value& value)
    -> Result<bool, Mistake>
  {
    if (auto mistake = FindMistake(EffectWith(which, value))) {
      return Err(*std::move(mistake));
    }
    return Ok(ChangeAll(engine, selection,
      [&](Surface& surface) -> void { Lay(surface, which, value); }));
  }

  template <typename Value>
  auto ReadEffect(const Surface& surface, Value SurfaceEffect::* const which)
    -> WhileThere<Value>
  {
    const auto effect = surface.Node().GetRenderable().GetEffect(surface.Id());
    return effect ? std::optional { (*effect).*which } : std::nullopt;
  }

  //! Calls \p read with the node's renderable and a place where the surface is
  //! used. All places have the same values. Nothing when the surface is gone.
  template <typename Value, typename Read>
  auto ReadAt(const Surface& self, const Read& read) -> WhileThere<Value>
  {
    const auto renderable = self.Node().GetRenderable();
    const auto geometry = renderable.GetGeometry();
    const auto* const surface
      = geometry ? geometry->FindSurface(self.Id()) : nullptr;
    if (surface == nullptr || surface->bindings.empty()) {
      return std::nullopt;
    }
    return Value { read(renderable, surface->bindings.front()) };
  }

} // namespace

auto Surface::IsThere() const -> bool
{
  const auto geometry = node_.GetRenderable().GetGeometry();
  return geometry != nullptr && geometry->FindSurface(id_) != nullptr;
}

//=== Surfaces of a thing ===----------------------------------------------//

auto Surfaces(const Asking& /*now*/, const SceneNode& self,
  const MayLeaveOut<MaterialChoice>& material)
  -> Result<SurfaceSelection, Mistake>
{
  if (!material.value) {
    return Ok(SurfaceSelection { self, std::nullopt });
  }
  const auto key = KeyOf(*material.value);
  if (!key) {
    auto mistake = key.error();
    mistake.subject = "material";
    return Err(std::move(mistake));
  }
  return Ok(SurfaceSelection { self, *key });
}

auto All(const Asking& now, const SurfaceSelection& self)
  -> std::vector<Surface>
{
  return Collect(now, self);
}

auto SetMaterial(const Changing& now, SurfaceSelection& self,
  const MaterialChoice& material) -> Result<bool, Mistake>
{
  const auto given = FindMaterial(now, material);
  if (!given) {
    return Err(given.error());
  }
  return Ok(ChangeAll(
    now, self, [&](Surface& surface) -> void { Wear(surface, *given); }));
}

auto SetVisible(const Changing& now, SurfaceSelection& self, const bool visible)
  -> bool
{
  return ChangeAll(
    now, self, [&](Surface& surface) -> void { Show(surface, visible); });
}

auto SetCastsShadows(
  const Changing& now, SurfaceSelection& self, const bool casts_shadows) -> bool
{
  return ChangeAll(now, self,
    [&](Surface& surface) -> void { CastShadows(surface, casts_shadows); });
}

auto SetTint(const Changing& now, SurfaceSelection& self, const Vec3& tint)
  -> Result<bool, Mistake>
{
  return LayOnAll(now, self, &SurfaceEffect::tint, tint);
}

auto SetGlow(const Changing& now, SurfaceSelection& self, const Vec3& glow)
  -> Result<bool, Mistake>
{
  return LayOnAll(now, self, &SurfaceEffect::glow, glow);
}

auto SetOpacity(const Changing& now, SurfaceSelection& self,
  const float opacity) -> Result<bool, Mistake>
{
  return LayOnAll(now, self, &SurfaceEffect::opacity, opacity);
}

//=== One surface ===------------------------------------------------------//

auto GetNode(const Asking& /*now*/, const Surface& self)
  -> WhileThere<SceneNode>
{
  return self.Node().IsAlive() ? std::optional { self.Node() } : std::nullopt;
}

auto GetId(const Asking& /*now*/, const Surface& self)
  -> WhileThere<std::string>
{
  return self.IsThere() ? std::optional { data::to_string(self.Id()) }
                        : std::nullopt;
}

auto GetName(const Asking& /*now*/, const Surface& self)
  -> WhileThere<std::string>
{
  const auto geometry = self.Node().GetRenderable().GetGeometry();
  const auto* const surface
    = geometry ? geometry->FindSurface(self.Id()) : nullptr;
  return surface != nullptr ? std::optional { surface->display_name }
                            : std::nullopt;
}

auto GetMaterial(const Asking& /*now*/, const Surface& self)
  -> WhileThere<MaterialPtr>
{
  return ReadAt<MaterialPtr>(
    self, [](const auto& renderable, const data::SurfaceBinding& place) {
      return renderable.ResolveSubmeshMaterial(
        place.lod_index, place.submesh_index);
    });
}

auto SetMaterial(const Changing& now, Surface& self,
  const MaterialChoice& material) -> Result<bool, Mistake>
{
  const auto given = FindMaterial(now, material);
  if (!given) {
    return Err(given.error());
  }
  return Ok(Wear(self, *given));
}

auto GetVisible(const Asking& /*now*/, const Surface& self) -> WhileThere<bool>
{
  return ReadAt<bool>(
    self, [](const auto& renderable, const data::SurfaceBinding& place) {
      return renderable.IsSubmeshVisible(place.lod_index, place.submesh_index);
    });
}

auto SetVisible(const Changing& /*now*/, Surface& self, const bool visible)
  -> bool
{
  return Show(self, visible);
}

auto GetCastsShadows(const Asking& /*now*/, const Surface& self)
  -> WhileThere<bool>
{
  return ReadAt<bool>(
    self, [](const auto& renderable, const data::SurfaceBinding& place) {
      return renderable.SubmeshCastsShadows(
        place.lod_index, place.submesh_index);
    });
}

auto SetCastsShadows(
  const Changing& /*now*/, Surface& self, const bool casts_shadows) -> bool
{
  return CastShadows(self, casts_shadows);
}

auto GetTint(const Asking& /*now*/, const Surface& self) -> WhileThere<Vec3>
{
  return ReadEffect(self, &SurfaceEffect::tint);
}

auto SetTint(const Changing& /*now*/, Surface& self, const Vec3& tint)
  -> Result<bool, Mistake>
{
  return LayOnOne(self, &SurfaceEffect::tint, tint);
}

auto GetGlow(const Asking& /*now*/, const Surface& self) -> WhileThere<Vec3>
{
  return ReadEffect(self, &SurfaceEffect::glow);
}

auto SetGlow(const Changing& /*now*/, Surface& self, const Vec3& glow)
  -> Result<bool, Mistake>
{
  return LayOnOne(self, &SurfaceEffect::glow, glow);
}

auto GetOpacity(const Asking& /*now*/, const Surface& self) -> WhileThere<float>
{
  return ReadEffect(self, &SurfaceEffect::opacity);
}

auto SetOpacity(const Changing& /*now*/, Surface& self, const float opacity)
  -> Result<bool, Mistake>
{
  return LayOnOne(self, &SurfaceEffect::opacity, opacity);
}

} // namespace oxygen::scripting::api::scene
