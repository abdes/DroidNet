//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

#include <glm/common.hpp>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/HighlightComponent.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/RenderablePolicies.h>
#include <Oxygen/Scripting/Api/Scene/Appearance.h>
#include <Oxygen/Scripting/Api/Scene/AssetChoices.h>
#include <Oxygen/Scripting/Api/Scene/ShownNodes.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/WhileThere.h>

namespace oxygen::scripting::api::scene {

using oxygen::scene::SceneNodeFlags;

//=== What it shows ===----------------------------------------------------//

auto GetGeometry(const Asking& /*now*/, const SceneNode& self)
  -> std::optional<GeometryPtr>
{
  auto geometry = self.GetRenderable().GetGeometry();
  return geometry ? std::optional { std::move(geometry) } : std::nullopt;
}

auto SetGeometry(const Changing& now, SceneNode& self,
  const std::optional<GeometryChoice>& geometry) -> Result<bool, Mistake>
{
  if (!geometry) {
    return Ok(self.GetRenderable().Detach());
  }
  auto found = FindGeometry(now, *geometry);
  if (!found) {
    return Err(std::move(found).error());
  }
  if (!self.IsAlive()) {
    return Ok(false);
  }
  self.GetRenderable().SetGeometry(*std::move(found));
  return Ok(true);
}

namespace {

  //! Makes the box larger, so that it holds another one.
  auto Include(std::optional<WorldBounds>& bounds, const Vec3& min,
    const Vec3& max) -> void
  {
    if (!bounds) {
      bounds = WorldBounds { .min = min, .max = max };
      return;
    }
    bounds->min = glm::min(bounds->min, min);
    bounds->max = glm::max(bounds->max, max);
  }

} // namespace

auto GetWorldBounds(const Asking& now, const SceneNode& self)
  -> std::optional<WorldBounds>
{
  auto bounds = std::optional<WorldBounds> {};
  for (const auto& node : NodesThatShow(now, self)) {
    if (!node.GetTransform().GetWorldPosition()) {
      continue; // no update has seen it
    }
    const auto renderable = node.GetRenderable();
    const auto lod = renderable.GetFixedLod().value_or(data::LodIndex {});
    for (const auto& surface : renderable.GetGeometry()->Surfaces().surfaces) {
      for (const auto& binding : surface.bindings) {
        if (binding.lod_index != lod) {
          continue;
        }
        if (const auto box
          = renderable.GetWorldSubMeshBoundingBox(binding.submesh_index)) {
          Include(bounds, box->first, box->second);
        }
      }
    }
  }
  if (bounds) {
    bounds->center = 0.5F * (bounds->min + bounds->max);
  }
  return bounds;
}

//=== Whether it is seen ===-----------------------------------------------//

namespace {

  auto SetFlag(SceneNode& node, const SceneNodeFlags flag,
    const std::optional<bool>& value) -> bool
  {
    auto flags = node.GetFlags();
    return value ? flags.SetLocalValue(flag, *value)
                 : flags.SetInherited(flag, true);
  }

} // namespace

auto GetVisible(const Asking& /*now*/, const SceneNode& self)
  -> WhileThere<bool>
{
  return self.GetFlags().GetCurrentValue(SceneNodeFlags::kVisible);
}

auto SetVisible(const Changing& /*now*/, SceneNode& self,
  const std::optional<bool>& visible) -> bool
{
  return SetFlag(self, SceneNodeFlags::kVisible, visible);
}

auto GetCastsShadows(const Asking& /*now*/, const SceneNode& self)
  -> WhileThere<bool>
{
  return self.GetFlags().GetCurrentValue(SceneNodeFlags::kCastsShadows);
}

auto SetCastsShadows(const Changing& /*now*/, SceneNode& self,
  const std::optional<bool>& casts_shadows) -> bool
{
  return SetFlag(self, SceneNodeFlags::kCastsShadows, casts_shadows);
}

auto GetReceivesShadows(const Asking& /*now*/, const SceneNode& self)
  -> WhileThere<bool>
{
  return self.GetFlags().GetCurrentValue(SceneNodeFlags::kReceivesShadows);
}

auto SetReceivesShadows(const Changing& /*now*/, SceneNode& self,
  const std::optional<bool>& receives_shadows) -> bool
{
  return SetFlag(self, SceneNodeFlags::kReceivesShadows, receives_shadows);
}

//=== What is drawn over the picture ===----------------------------------//

namespace {

  using oxygen::scene::HighlightSettings;

  auto ReadHighlight(const SceneNode& node,
    std::optional<Vec3> HighlightSettings::* const which) -> std::optional<Vec3>
  {
    const auto settings = node.GetHighlight().GetSettings();
    return settings ? (*settings).*which : std::nullopt;
  }

  //! A color that makes no sense is a mistake, whether the node is there or
  //! not.
  auto FindMistake(const HighlightSettings& settings) -> std::optional<Mistake>
  {
    return ValidateSettings(settings).transform(
      [](const oxygen::scene::EditError& why) -> Mistake {
        return { .message = why.message };
      });
  }

} // namespace

auto GetOutline(const Asking& /*now*/, const SceneNode& self)
  -> std::optional<Vec3>
{
  return ReadHighlight(self, &HighlightSettings::outline);
}

auto SetOutline(const Changing& /*now*/, SceneNode& self,
  const std::optional<Vec3>& color) -> Result<bool, Mistake>
{
  if (auto mistake = FindMistake({ .outline = color })) {
    return Err(*std::move(mistake));
  }
  return Ok(self.GetHighlight().SetOutline(color));
}

auto GetSilhouette(const Asking& /*now*/, const SceneNode& self)
  -> std::optional<Vec3>
{
  return ReadHighlight(self, &HighlightSettings::silhouette);
}

auto SetSilhouette(const Changing& /*now*/, SceneNode& self,
  const std::optional<Vec3>& color) -> Result<bool, Mistake>
{
  if (auto mistake = FindMistake({ .silhouette = color })) {
    return Err(*std::move(mistake));
  }
  return Ok(self.GetHighlight().SetSilhouette(color));
}

//=== How fine it is drawn ===---------------------------------------------//

namespace {

  auto IsNotFor(const char* const setting, const char* const kind) -> Mistake
  {
    return {
      .subject = setting,
      .message = std::string("is not a setting of a policy that is ") + kind,
    };
  }

  auto MakeFixed(const LodPolicy& policy)
    -> Result<oxygen::scene::LodPolicy, Mistake>
  {
    const auto index = policy.index.value_or(1U);
    if (index == 0U) {
      return Err(Mistake {
        .subject = "index",
        .message = "must be at least 1, which is the finest level",
      });
    }
    if (policy.thresholds) {
      return Err(IsNotFor("thresholds", "fixed"));
    }
    if (policy.hysteresis_ratio) {
      return Err(IsNotFor("hysteresis_ratio", "fixed"));
    }
    if (policy.enter_finer_sse) {
      return Err(IsNotFor("enter_finer_sse", "fixed"));
    }
    if (policy.exit_coarser_sse) {
      return Err(IsNotFor("exit_coarser_sse", "fixed"));
    }
    return Ok(oxygen::scene::LodPolicy {
      oxygen::scene::FixedPolicy { .index = data::LodIndex { index - 1U } },
    });
  }

  auto MakeByDistance(const LodPolicy& policy)
    -> Result<oxygen::scene::LodPolicy, Mistake>
  {
    if (policy.index) {
      return Err(IsNotFor("index", "distance"));
    }
    if (policy.enter_finer_sse) {
      return Err(IsNotFor("enter_finer_sse", "distance"));
    }
    if (policy.exit_coarser_sse) {
      return Err(IsNotFor("exit_coarser_sse", "distance"));
    }
    if (!policy.thresholds) {
      return Err(
        Mistake { .subject = "thresholds", .message = "must be given" });
    }
    auto made = oxygen::scene::DistancePolicy {};
    made.thresholds = *policy.thresholds;
    made.hysteresis_ratio
      = policy.hysteresis_ratio.value_or(made.hysteresis_ratio);
    return Ok(oxygen::scene::LodPolicy { std::move(made) });
  }

  auto MakeBySize(const LodPolicy& policy)
    -> Result<oxygen::scene::LodPolicy, Mistake>
  {
    if (policy.index) {
      return Err(IsNotFor("index", "screen_space_error"));
    }
    if (policy.thresholds) {
      return Err(IsNotFor("thresholds", "screen_space_error"));
    }
    if (policy.hysteresis_ratio) {
      return Err(IsNotFor("hysteresis_ratio", "screen_space_error"));
    }
    if (!policy.enter_finer_sse) {
      return Err(
        Mistake { .subject = "enter_finer_sse", .message = "must be given" });
    }
    if (!policy.exit_coarser_sse) {
      return Err(
        Mistake { .subject = "exit_coarser_sse", .message = "must be given" });
    }
    return Ok(oxygen::scene::LodPolicy {
      oxygen::scene::ScreenSpaceErrorPolicy {
        .enter_finer_sse = *policy.enter_finer_sse,
        .exit_coarser_sse = *policy.exit_coarser_sse,
      },
    });
  }

  auto MakePolicy(const LodPolicy& policy)
    -> Result<oxygen::scene::LodPolicy, Mistake>
  {
    switch (policy.kind) {
    case LodPolicyKind::kFixed:
      return MakeFixed(policy);
    case LodPolicyKind::kDistance:
      return MakeByDistance(policy);
    case LodPolicyKind::kScreenSpaceError:
      return MakeBySize(policy);
    }
    std::unreachable();
  }

  auto Describe(const oxygen::scene::FixedPolicy& policy) -> LodPolicy
  {
    return {
      .kind = LodPolicyKind::kFixed,
      .index = policy.index.get() + 1U,
    };
  }

  auto Describe(const oxygen::scene::DistancePolicy& policy) -> LodPolicy
  {
    return {
      .kind = LodPolicyKind::kDistance,
      .thresholds = policy.thresholds,
      .hysteresis_ratio = policy.hysteresis_ratio,
    };
  }

  auto Describe(const oxygen::scene::ScreenSpaceErrorPolicy& policy)
    -> LodPolicy
  {
    return {
      .kind = LodPolicyKind::kScreenSpaceError,
      .enter_finer_sse = policy.enter_finer_sse,
      .exit_coarser_sse = policy.exit_coarser_sse,
    };
  }

} // namespace

auto GetLodCount(const Asking& /*now*/, const SceneNode& self)
  -> WhileThere<std::uint32_t>
{
  if (!self.IsAlive()) {
    return std::nullopt;
  }
  return static_cast<std::uint32_t>(self.GetRenderable().EffectiveLodCount());
}

auto GetLodPolicy(const Asking& /*now*/, const SceneNode& self)
  -> std::optional<LodPolicy>
{
  return self.GetRenderable().GetLodPolicy().transform(
    [](const auto& policy) -> LodPolicy {
      return std::visit(
        [](const auto& kind) -> LodPolicy { return Describe(kind); }, policy);
    });
}

auto SetLodPolicy(const Changing& /*now*/, SceneNode& self,
  const LodPolicy& policy) -> Result<bool, Mistake>
{
  auto made = MakePolicy(policy);
  if (!made) {
    return Err(std::move(made).error());
  }
  auto renderable = self.GetRenderable();
  if (!renderable.HasGeometry()) {
    return Ok(false);
  }
  renderable.SetLodPolicyOverride(*std::move(made));
  return Ok(true);
}

} // namespace oxygen::scripting::api::scene
