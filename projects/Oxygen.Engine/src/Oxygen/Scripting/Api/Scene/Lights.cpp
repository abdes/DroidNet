//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>
#include <utility>
#include <variant>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Base/VariantHelpers.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scripting/Api/Scene/ComponentSettings.h>
#include <Oxygen/Scripting/Api/Scene/Generated.Lights.h> // IWYU pragma: keep
#include <Oxygen/Scripting/Api/Scene/Lights.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Changes.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/WhileThere.h>

namespace oxygen::scripting::api::scene {

namespace {

  using oxygen::scene::DirectionalLight;
  using oxygen::scene::LightType;
  using oxygen::scene::PointLight;
  using oxygen::scene::SpotLight;

  template <LightType Component>
  auto Attach(SceneNode& node,
    const std::optional<typename Component::Settings>& settings)
    -> Result<Light, Failure>
  {
    if (auto done = AttachWith(node.GetLight<Component>(), settings); !done) {
      return Err(std::move(done).error());
    }
    return Ok(Light { node });
  }

  auto SettingsOf(const SceneNode& node) -> std::optional<LightSettings>
  {
    return PresentSettings<LightSettings>(node.GetLight<DirectionalLight>(),
      node.GetLight<PointLight>(), node.GetLight<SpotLight>());
  }

} // namespace

auto GetLight(const Asking& /*now*/, const SceneNode& self)
  -> std::optional<Light>
{
  return self.HasLight() ? std::optional { Light { self } } : std::nullopt;
}

auto AttachDirectionalLight(const Changing& /*now*/, SceneNode& self,
  const std::optional<DirectionalLightSettings>& settings)
  -> Result<Light, Failure>
{
  return Attach<DirectionalLight>(self, settings);
}

auto AttachPointLight(const Changing& /*now*/, SceneNode& self,
  const std::optional<PointLightSettings>& settings) -> Result<Light, Failure>
{
  return Attach<PointLight>(self, settings);
}

auto AttachSpotLight(const Changing& /*now*/, SceneNode& self,
  const std::optional<SpotLightSettings>& settings) -> Result<Light, Failure>
{
  return Attach<SpotLight>(self, settings);
}

auto DetachLight(const Changing& /*now*/, SceneNode& self) -> bool
{
  return self.DetachLight();
}

auto GetKind(const Asking& /*now*/, const Light& self) -> WhileThere<LightKind>
{
  const auto settings = SettingsOf(self.Node());
  if (!settings) {
    return std::nullopt;
  }
  return std::visit(
    Overloads {
      [](const DirectionalLightSettings&) -> LightKind {
        return LightKind::kDirectional;
      },
      [](const PointLightSettings&) -> LightKind { return LightKind::kPoint; },
      [](const SpotLightSettings&) -> LightKind { return LightKind::kSpot; },
    },
    *settings);
}

auto GetSettings(const Asking& /*now*/, const Light& self)
  -> std::optional<LightSettings>
{
  return SettingsOf(self.Node());
}

auto SetSettings(const Changing& /*now*/, Light& self,
  const Changes<LightSettings>& changes) -> Result<void, Failure>
{
  auto& node = self.Node();
  return SetChanged(SettingsOf(node), changes,
    Overloads {
      [&node](
        const DirectionalLightSettings& changed) -> Result<void, Failure> {
        return SetWith(node.GetLight<DirectionalLight>(), changed);
      },
      [&node](const PointLightSettings& changed) -> Result<void, Failure> {
        return SetWith(node.GetLight<PointLight>(), changed);
      },
      [&node](const SpotLightSettings& changed) -> Result<void, Failure> {
        return SetWith(node.GetLight<SpotLight>(), changed);
      },
    });
}

} // namespace oxygen::scripting::api::scene
