//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Lights.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Scene/Lights.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

template <> struct Words<oxygen::scene::ShadowResolutionHint> {
  using Choice = oxygen::scene::ShadowResolutionHint;
  static constexpr const char* kName = "ShadowResolutionHint";
  static constexpr auto kAll = std::array {
    Word { "low", Choice::kLow },
    Word { "medium", Choice::kMedium },
    Word { "high", Choice::kHigh },
    Word { "ultra", Choice::kUltra },
  };
};

template <> struct Fields<oxygen::scene::ShadowSettings> {
  using Settings = oxygen::scene::ShadowSettings;
  static constexpr const char* kName = "ShadowSettings";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::bias> { "bias",
      "Moves the depth of the shadow map away from the light, against stripes on lit surfaces. Too much detaches a shadow from its caster." },
    Field<&Settings::normal_bias> { "normal_bias",
      "Moves the receiving point along its normal, in meters. Too much makes thin shadows disappear." },
    Field<&Settings::contact_shadows> { "contact_shadows",
      "Whether small shadows where things touch are added from the depth of the picture." },
    Field<&Settings::resolution_hint> { "resolution_hint",
      "How fine the shadow map should be. The renderer may use less." },
  };
};

template <> struct Fields<oxygen::scene::CommonLightProperties> {
  using Settings = oxygen::scene::CommonLightProperties;
  static constexpr const char* kName = "CommonLightProperties";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::affects_world> { "affects_world",
      "Whether the light shines at all. It keeps its other settings meanwhile." },
    Field<&Settings::color_rgb> { "color_rgb",
      "Linear RGB, multiplied with the intensity." },
    Field<&Settings::casts_shadows> { "casts_shadows",
      "Whether things that the light hits throw shadows." },
    Field<&Settings::shadow> { "shadow",
      "How its shadows are made, when it casts any." },
    Field<&Settings::exposure_compensation_ev> { "exposure_compensation_ev",
      "Exposure compensation in stops (EV). Scale: logarithmic (base 2). Variation: +/- 1.0 reflects a doubling/halving of perceived intensity." },
  };
};

template <> struct Words<oxygen::scene::AtmosphereLightSlot> {
  using Choice = oxygen::scene::AtmosphereLightSlot;
  static constexpr const char* kName = "AtmosphereLightSlot";
  static constexpr auto kAll = std::array {
    Word { "none", Choice::kNone },
    Word { "primary", Choice::kPrimary },
    Word { "secondary", Choice::kSecondary },
  };
};

template <> struct Words<oxygen::scene::DirectionalCsmSplitMode> {
  using Choice = oxygen::scene::DirectionalCsmSplitMode;
  static constexpr const char* kName = "DirectionalCsmSplitMode";
  static constexpr auto kAll = std::array {
    Word { "generated", Choice::kGenerated },
    Word { "manual_distances", Choice::kManualDistances },
  };
};

template <> struct Fields<oxygen::scene::CascadedShadowSettings> {
  using Settings = oxygen::scene::CascadedShadowSettings;
  static constexpr const char* kName = "CascadedShadowSettings";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::cascade_count> { "cascade_count",
      "Into how many parts the distance is split, from 1 to 4." },
    Field<&Settings::split_mode> { "split_mode",
      "Whether the parts are computed, or given by the cascade distances." },
    Field<&Settings::max_shadow_distance> { "max_shadow_distance",
      "How far from the camera there are shadows, in meters." },
    Field<&Settings::cascade_distances> { "cascade_distances",
      "Where each part ends, in meters from the camera, in rising order. Used with manual distances." },
    Field<&Settings::distribution_exponent> { "distribution_exponent",
      "How much more of the computed parts lies near the camera. 1 makes all parts equally long." },
    Field<&Settings::transition_fraction> { "transition_fraction",
      "The share of each part in which it blends into the next, from 0 to 1." },
    Field<&Settings::distance_fadeout_fraction> { "distance_fadeout_fraction",
      "The share of the whole distance in which shadows fade out, from 0 to 1." },
  };
};

template <> struct Fields<oxygen::scene::DirectionalLightSettings> {
  using Settings = oxygen::scene::DirectionalLightSettings;
  static constexpr const char* kName = "DirectionalLightSettings";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::common> { "common", "" },
    Field<&Settings::angular_size_radians> { "angular_size_radians",
      "Full source angle / angular diameter of the light source in radians. Scale: 0 to pi (radians). Variation: Changes the analytic atmosphere disk's apparent diameter. It does not control the current conventional shadow filter or finite-source surface highlights." },
    Field<&Settings::intensity_lux> { "intensity_lux",
      "Illuminance in lux (lm/m^2). Scale: linear (base 10). Typical: 100,000 (sun), 1,000 (office). Variation: Large strides (e.g. 10x) are needed for significant shifts in mood or time-of-day." },
    Field<&Settings::atmosphere_light_slot> { "atmosphere_light_slot",
      "Which light of the sky it is, if any. The sun is the primary one. Only one light of a scene can have each place." },
    Field<&Settings::use_per_pixel_atmosphere_transmittance> { "use_per_pixel_atmosphere_transmittance",
      "Whether each pixel looks up how much light the air lets through, instead of once for the whole scene." },
    Field<&Settings::atmosphere_disk_luminance_scale> { "atmosphere_disk_luminance_scale",
      "Makes the disk of the light in the sky brighter or tints it." },
    Field<&Settings::cascaded_shadows> { "cascaded_shadows",
      "How its shadows are spread over the distance." },
  };
};

template <> struct Fields<oxygen::scene::PointLightSettings> {
  using Settings = oxygen::scene::PointLightSettings;
  static constexpr const char* kName = "PointLightSettings";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::common> { "common", "" },
    Field<&Settings::range> { "range",
      "Maximum reach of the light in world units. Scale: linear (meters). Variation: Small changes affect the falloff volume; determines shader culling." },
    Field<&Settings::source_radius> { "source_radius",
      "Radius of the emission sphere in world units. Scale: linear (meters). Variation: Small changes affect the softness of specular highlights and contact shadows." },
    Field<&Settings::luminous_flux_lm> { "luminous_flux_lm",
      "Total light power in lumens (lm). Scale: linear. Typical: 800 (60W bulb), 1600 (100W bulb). Variation: Large strides (e.g. 500+) are needed for noticeable brightness changes." },
  };
};

template <> struct Fields<oxygen::scene::SpotLightSettings> {
  using Settings = oxygen::scene::SpotLightSettings;
  static constexpr const char* kName = "SpotLightSettings";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::common> { "common", "" },
    Field<&Settings::range> { "range",
      "Maximum reach of the light in world units. Scale: linear (meters). Variation: Small changes affect the falloff volume; determines shader culling." },
    Field<&Settings::inner_cone_angle_radians> { "inner_cone_angle_radians",
      "Angle of the inner cone where attenuation starts. Scale: radians. Must be <= outer angle. Variation: Small changes affect the sharpness of the light cone's edge." },
    Field<&Settings::outer_cone_angle_radians> { "outer_cone_angle_radians",
      "Angle of the outer cone where light reaches zero. Scale: radians. Must be >= inner angle. Variation: Small changes affect the overall spread of the spot." },
    Field<&Settings::source_radius> { "source_radius",
      "Radius of the emission disk in world units. Scale: linear (meters). Variation: Small changes affect the softness of specular highlights and contact shadows." },
    Field<&Settings::luminous_flux_lm> { "luminous_flux_lm",
      "Total light power in lumens (lm). Scale: linear. Typical: 800 (60W bulb), 1600 (100W bulb). Variation: Large strides (e.g. 500+) are needed for noticeable brightness changes." },
  };
};

template <> struct Words<oxygen::scripting::api::scene::LightKind> {
  using Choice = oxygen::scripting::api::scene::LightKind;
  static constexpr const char* kName = "LightKind";
  static constexpr auto kAll = std::array {
    Word { "directional", Choice::kDirectional },
    Word { "point", Choice::kPoint },
    Word { "spot", Choice::kSpot },
  };
};

inline constexpr auto kSceneSceneNodeGetLight
  = FunctionNames<For<const oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::GetLight)> {
      .name = "light",
      .full_name = "SceneNode.light",
      .parameters = { "self" },
      .comment = "The light of the node, or nil when it has none.",
    };

inline constexpr auto kSceneSceneNodeAttachDirectionalLight
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::AttachDirectionalLight)> {
      .name = "attach_directional_light",
      .full_name = "SceneNode:attach_directional_light",
      .parameters = { "self", "settings" },
      .comment = "Gives the node a light at infinity, such as the sun. What `settings` does not name has its usual value. Refused when the node has a light already, or when another light has the same place in the sky.",
    };

inline constexpr auto kSceneSceneNodeAttachPointLight
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::AttachPointLight)> {
      .name = "attach_point_light",
      .full_name = "SceneNode:attach_point_light",
      .parameters = { "self", "settings" },
      .comment = "Gives the node a light that shines in all directions. What `settings` does not name has its usual value. Refused when the node has a light already.",
    };

inline constexpr auto kSceneSceneNodeAttachSpotLight
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::AttachSpotLight)> {
      .name = "attach_spot_light",
      .full_name = "SceneNode:attach_spot_light",
      .parameters = { "self", "settings" },
      .comment = "Gives the node a light that shines in a cone. What `settings` does not name has its usual value. Refused when the node has a light already.",
    };

inline constexpr auto kSceneSceneNodeDetachLight
  = FunctionNames<For<oxygen::scene::SceneNode &>(&oxygen::scripting::api::scene::DetachLight)> {
      .name = "detach_light",
      .full_name = "SceneNode:detach_light",
      .parameters = { "self" },
      .comment = "Takes the light away from the node. False when it has none.",
    };

inline constexpr auto kSceneLightGetKind
  = FunctionNames<For<const oxygen::scripting::api::scene::Light &>(&oxygen::scripting::api::scene::GetKind)> {
      .name = "kind",
      .full_name = "Light.kind",
      .parameters = { "self" },
      .comment = "What kind of light it is. It decides which settings the light has.",
    };

inline constexpr auto kSceneLightGetSettings
  = FunctionNames<For<const oxygen::scripting::api::scene::Light &>(&oxygen::scripting::api::scene::GetSettings)> {
      .name = "settings",
      .full_name = "Light.settings",
      .parameters = { "self" },
      .comment = "The settings of the light.",
    };

inline constexpr auto kSceneLightSetSettings
  = FunctionNames<For<oxygen::scripting::api::scene::Light &>(&oxygen::scripting::api::scene::SetSettings)> {
      .name = "set",
      .full_name = "Light:set",
      .parameters = { "self", "changes" },
      .comment = "Changes several settings together, and leaves the others as they are. Refused when another light has the same place in the sky.",
    };

//! What `Lights.h` declares.
struct SceneLights {
  static constexpr const char* kPath = "scene";
  static constexpr auto kMembers = std::tuple {
    Property<kSceneSceneNodeGetLight> {},
    Function<kSceneSceneNodeAttachDirectionalLight> {},
    Function<kSceneSceneNodeAttachPointLight> {},
    Function<kSceneSceneNodeAttachSpotLight> {},
    Function<kSceneSceneNodeDetachLight> {},
    Property<kSceneLightGetKind> {},
    SettingProperties<kSceneLightGetSettings, kSceneLightSetSettings> {},
  };
};

} // namespace oxygen::scripting::api
