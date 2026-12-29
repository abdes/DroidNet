//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Lights.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Api/Scene/Generated.Lights.h>
#include <Oxygen/Scripting/Api/Scene/Handles.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsSetting<decltype(oxygen::scene::ShadowSettings::bias)>,
  "ShadowSettings::bias is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::ShadowSettings::normal_bias)>,
  "ShadowSettings::normal_bias is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::ShadowSettings::contact_shadows)>,
  "ShadowSettings::contact_shadows is a bool, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::ShadowSettings::resolution_hint)>,
  "ShadowSettings::resolution_hint is a ShadowResolutionHint, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::CommonLightProperties::affects_world)>,
  "CommonLightProperties::affects_world is a bool, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::CommonLightProperties::color_rgb)>,
  "CommonLightProperties::color_rgb is a Vec3, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::CommonLightProperties::casts_shadows)>,
  "CommonLightProperties::casts_shadows is a bool, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::CommonLightProperties::shadow)>,
  "CommonLightProperties::shadow is a ShadowSettings, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::CommonLightProperties::exposure_compensation_ev)>,
  "CommonLightProperties::exposure_compensation_ev is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::CascadedShadowSettings::cascade_count)>,
  "CascadedShadowSettings::cascade_count is a std::uint32_t, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::CascadedShadowSettings::split_mode)>,
  "CascadedShadowSettings::split_mode is a DirectionalCsmSplitMode, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::CascadedShadowSettings::max_shadow_distance)>,
  "CascadedShadowSettings::max_shadow_distance is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::CascadedShadowSettings::cascade_distances)>,
  "CascadedShadowSettings::cascade_distances is a std::array<float, kMaxShadowCascades>, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::CascadedShadowSettings::distribution_exponent)>,
  "CascadedShadowSettings::distribution_exponent is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::CascadedShadowSettings::transition_fraction)>,
  "CascadedShadowSettings::transition_fraction is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::CascadedShadowSettings::distance_fadeout_fraction)>,
  "CascadedShadowSettings::distance_fadeout_fraction is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::DirectionalLightSettings::common)>,
  "DirectionalLightSettings::common is a CommonLightProperties, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::DirectionalLightSettings::angular_size_radians)>,
  "DirectionalLightSettings::angular_size_radians is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::DirectionalLightSettings::intensity_lux)>,
  "DirectionalLightSettings::intensity_lux is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::DirectionalLightSettings::atmosphere_light_slot)>,
  "DirectionalLightSettings::atmosphere_light_slot is a AtmosphereLightSlot, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::DirectionalLightSettings::use_per_pixel_atmosphere_transmittance)>,
  "DirectionalLightSettings::use_per_pixel_atmosphere_transmittance is a bool, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::DirectionalLightSettings::atmosphere_disk_luminance_scale)>,
  "DirectionalLightSettings::atmosphere_disk_luminance_scale is a Vec3, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::DirectionalLightSettings::cascaded_shadows)>,
  "DirectionalLightSettings::cascaded_shadows is a CascadedShadowSettings, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::PointLightSettings::common)>,
  "PointLightSettings::common is a CommonLightProperties, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::PointLightSettings::range)>,
  "PointLightSettings::range is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::PointLightSettings::source_radius)>,
  "PointLightSettings::source_radius is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::PointLightSettings::luminous_flux_lm)>,
  "PointLightSettings::luminous_flux_lm is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::SpotLightSettings::common)>,
  "SpotLightSettings::common is a CommonLightProperties, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::SpotLightSettings::range)>,
  "SpotLightSettings::range is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::SpotLightSettings::inner_cone_angle_radians)>,
  "SpotLightSettings::inner_cone_angle_radians is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::SpotLightSettings::outer_cone_angle_radians)>,
  "SpotLightSettings::outer_cone_angle_radians is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::SpotLightSettings::source_radius)>,
  "SpotLightSettings::source_radius is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scene::SpotLightSettings::luminous_flux_lm)>,
  "SpotLightSettings::luminous_flux_lm is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsParameter<api::kSceneSceneNodeGetLight, 0>,
  "'self' of GetLight is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeGetLight>,
  "GetLight returns a std::optional<Light>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeAttachDirectionalLight, 0>,
  "'self' of AttachDirectionalLight is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeAttachDirectionalLight, 1>,
  "'settings' of AttachDirectionalLight is a std::optional<DirectionalLightSettings>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeAttachDirectionalLight>,
  "AttachDirectionalLight returns a Result<Light, Failure>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeAttachPointLight, 0>,
  "'self' of AttachPointLight is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeAttachPointLight, 1>,
  "'settings' of AttachPointLight is a std::optional<PointLightSettings>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeAttachPointLight>,
  "AttachPointLight returns a Result<Light, Failure>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeAttachSpotLight, 0>,
  "'self' of AttachSpotLight is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeAttachSpotLight, 1>,
  "'settings' of AttachSpotLight is a std::optional<SpotLightSettings>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeAttachSpotLight>,
  "AttachSpotLight returns a Result<Light, Failure>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneNodeDetachLight, 0>,
  "'self' of DetachLight is a SceneNode, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneNodeDetachLight>,
  "DetachLight returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneLightGetKind, 0>,
  "'self' of GetKind is a Light, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneLightGetKind>,
  "GetKind returns a WhileThere<LightKind>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneLightGetSettings, 0>,
  "'self' of GetSettings is a Light, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneLightGetSettings>,
  "GetSettings returns a std::optional<LightSettings>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneLightSetSettings, 0>,
  "'self' of SetSettings is a Light, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneLightSetSettings, 1>,
  "'changes' of SetSettings is a Changes<LightSettings>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneLightSetSettings>,
  "SetSettings returns a Result<void, Failure>, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeSceneLights()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::SceneLights>();
}

} // namespace oxygen::scripting::bindings
