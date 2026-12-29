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
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/StableId.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Data/SurfaceInventory.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Scene/AssetChoices.h>
#include <Oxygen/Scripting/Api/Scene/ShownNodes.h>
#include <Oxygen/Scripting/Api/Scene/Surfaces.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/MayLeaveOut.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/WhileThere.h>

namespace oxygen::scripting::api::scene {

namespace {

  //! Whether the model has this material on the surface, in any level of
  //! detail.
  auto CameWith(const data::Surface& surface, const data::AssetKey& material)
    -> bool
  {
    return std::ranges::contains(
      surface.bindings, material, &data::SurfaceBinding::default_material_key);
  }

  auto Collect(const EngineAccess& engine, const SurfaceSelection& selection)
    -> std::vector<Surface>
  {
    auto found = std::vector<Surface> {};
    const auto& worn = selection.Worn();
    for (const auto& node : NodesThatShow(engine, selection.Thing())) {
      const auto geometry = node.GetRenderable().GetGeometry();
      for (const auto& surface : geometry->Surfaces().surfaces) {
        if (!worn || CameWith(surface, *worn)) {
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

  auto Show(Surface& surface, const std::optional<bool>& visible) -> bool
  {
    auto renderable = surface.Node().GetRenderable();
    return surface.IsThere()
      && (visible ? renderable.SetVisibilityOverride(surface.Id(), *visible)
                  : renderable.ClearVisibilityOverride(surface.Id()));
  }

  auto CastShadows(Surface& surface, const std::optional<bool>& casts_shadows)
    -> bool
  {
    auto renderable = surface.Node().GetRenderable();
    return surface.IsThere()
      && (casts_shadows
          ? renderable.SetCastsShadowsOverride(surface.Id(), *casts_shadows)
          : renderable.ClearCastsShadowsOverride(surface.Id()));
  }

  //! The material that a script gives, or null for nil.
  auto FindGiven(
    const EngineAccess& engine, const std::optional<MaterialChoice>& material)
    -> Result<MaterialPtr, Mistake>
  {
    return material ? FindMaterial(engine, *material) : Ok(MaterialPtr {});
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
  const std::optional<MaterialChoice>& material) -> Result<bool, Mistake>
{
  const auto given = FindGiven(now, material);
  if (!given) {
    return Err(given.error());
  }
  return Ok(ChangeAll(
    now, self, [&](Surface& surface) -> void { Wear(surface, *given); }));
}

auto SetVisible(const Changing& now, SurfaceSelection& self,
  const std::optional<bool>& visible) -> bool
{
  return ChangeAll(
    now, self, [&](Surface& surface) -> void { Show(surface, visible); });
}

auto SetCastsShadows(const Changing& now, SurfaceSelection& self,
  const std::optional<bool>& casts_shadows) -> bool
{
  return ChangeAll(now, self,
    [&](Surface& surface) -> void { CastShadows(surface, casts_shadows); });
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
  const std::optional<MaterialChoice>& material) -> Result<bool, Mistake>
{
  const auto given = FindGiven(now, material);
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

auto SetVisible(const Changing& /*now*/, Surface& self,
  const std::optional<bool>& visible) -> bool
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

auto SetCastsShadows(const Changing& /*now*/, Surface& self,
  const std::optional<bool>& casts_shadows) -> bool
{
  return CastShadows(self, casts_shadows);
}

} // namespace oxygen::scripting::api::scene
