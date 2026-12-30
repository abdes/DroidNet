//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>
#include <tuple>
#include <utility>
#include <variant>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Scene/SameNode.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Changes.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/WhileThere.h>

namespace oxygen::scripting::api::scene {

using oxygen::scene::DirectionalLightSettings;
using oxygen::scene::PointLightSettings;
using oxygen::scene::SceneNode;
using oxygen::scene::SpotLightSettings;

enum class LightKind : std::uint8_t {
  kDirectional,
  kPoint,
  kSpot,
};

//! The settings of a light, of whatever kind.
using LightSettings = std::variant<DirectionalLightSettings, PointLightSettings,
  SpotLightSettings>;

//! The light of a node. It is gone when the node has none any more.
class Light {
public:
  explicit Light(SceneNode node)
    : node_(std::move(node))
  {
  }

  [[nodiscard]] auto Node(this auto& self) -> auto& { return self.node_; }

  [[nodiscard]] auto operator==(const Light& other) const -> bool
  {
    return AreSameNode(node_, other.node_);
  }

private:
  SceneNode node_;
};

//=== On a node ===---------------------------------------------------------//

//! The light of the node, or nil when it has none.
auto GetLight(const Asking& now, const SceneNode& self) -> std::optional<Light>;

//! Gives the node a light at infinity, such as the sun. What `settings` does
//! not name has its usual value. Refused when the node has a light already, or
//! when another light has the same place in the sky.
auto AttachDirectionalLight(const Changing& now, SceneNode& self,
  const std::optional<DirectionalLightSettings>& settings)
  -> Result<Light, Failure>;

//! Gives the node a light that shines in all directions. What `settings` does
//! not name has its usual value. Refused when the node has a light already.
auto AttachPointLight(const Changing& now, SceneNode& self,
  const std::optional<PointLightSettings>& settings) -> Result<Light, Failure>;

//! Gives the node a light that shines in a cone. What `settings` does not name
//! has its usual value. Refused when the node has a light already.
auto AttachSpotLight(const Changing& now, SceneNode& self,
  const std::optional<SpotLightSettings>& settings) -> Result<Light, Failure>;

//! Takes the light away from the node. False when it has none.
auto DetachLight(const Changing& now, SceneNode& self) -> bool;

//=== On a light ===--------------------------------------------------------//

//! What kind of light it is. It decides which settings the light has.
auto GetKind(const Asking& now, const Light& self) -> WhileThere<LightKind>;

//! The settings of the light.
auto GetSettings(const Asking& now, const Light& self)
  -> std::optional<LightSettings>;

//! Changes several settings together, and leaves the others as they are.
//! Refused when another light has the same place in the sky.
auto SetSettings(const Changing& now, Light& self,
  const Changes<LightSettings>& changes) -> Result<void, Failure>;

} // namespace oxygen::scripting::api::scene

namespace oxygen::scripting::api {

//! The engine refuses all but one of its values.
template <> struct ScriptView<oxygen::scene::CommonLightProperties> {
  static constexpr auto kHidden
    = std::tuple { &oxygen::scene::CommonLightProperties::mobility };
};

// What all lights have in common stands beside what only one kind has.
template <> struct ScriptView<scene::DirectionalLightSettings> {
  static constexpr auto kBeside = &scene::DirectionalLightSettings::common;
  //! Each place in the sky is for one light only.
  static constexpr auto kRefusable
    = std::tuple { &scene::DirectionalLightSettings::atmosphere_light_slot };
};
template <> struct ScriptView<scene::PointLightSettings> {
  static constexpr auto kBeside = &scene::PointLightSettings::common;
};
template <> struct ScriptView<scene::SpotLightSettings> {
  static constexpr auto kBeside = &scene::SpotLightSettings::common;
};
template <> struct ScriptView<scene::LightSettings> {
  static constexpr const char* kName = "LightSettings";
};

} // namespace oxygen::scripting::api
