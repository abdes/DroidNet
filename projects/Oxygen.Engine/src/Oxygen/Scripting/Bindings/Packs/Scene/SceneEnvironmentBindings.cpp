//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>

#include <lua.h>
#include <lualib.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/PostProcess.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/EnvironmentInterfaces.h>
#include <Oxygen/Scene/Environment/Fog.h>
#include <Oxygen/Scene/Environment/PostProcessVolume.h>
#include <Oxygen/Scene/Environment/SceneEnvironment.h>
#include <Oxygen/Scene/Environment/SkyAtmosphere.h>
#include <Oxygen/Scene/Environment/SkyLight.h>
#include <Oxygen/Scene/Environment/SkySphere.h>
#include <Oxygen/Scene/Environment/VolumetricClouds.h>
#include <Oxygen/Scene/ExposureSettings.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scripting/Bindings/BindingTable.h>
#include <Oxygen/Scripting/Bindings/Contracts/BindingDescription.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>
#include <Oxygen/Scripting/Bindings/Packs/Scene/SceneEnvironmentBindings.h>
#include <Oxygen/Scripting/Bindings/Packs/Scene/SceneNodeBindings.h>

namespace oxygen::scripting::bindings {

namespace {
  namespace env = scene::environment;
  using env::PostProcessVolumeSettings;

  auto HasMetatable(
    lua_State* state, const int index, const char* metatable_name) -> bool
  {
    if (lua_type(state, index) != LUA_TUSERDATA) {
      return false;
    }
    if (lua_getmetatable(state, index) == 0) {
      return false;
    }
    luaL_getmetatable(state, metatable_name);
    const bool matches = lua_rawequal(state, -1, -2) != 0;
    lua_pop(state, 2);
    return matches;
  }

  constexpr const char* kEnvironmentMetatable = "oxygen.scene.environment";

  //! What scripts get for the environment, and for each of its systems. The
  //! metatable says which one it is. A script can keep it for longer than the
  //! scene lives.
  struct SceneUserdata {
    std::weak_ptr<scene::Scene> scene;
  };

  auto DestroySceneUserdata(lua_State* /*state*/, void* data) -> void
  {
    static_cast<SceneUserdata*>(data)->~SceneUserdata();
  }

  auto PushSceneUserdata(lua_State* state,
    const observer_ptr<scene::Scene> scene_ref, const char* metatable_name)
    -> int
  {
    void* data = lua_newuserdatatagged(
      state, sizeof(SceneUserdata), kTagSceneEnvironment);
    new (data) SceneUserdata {};
    if (scene_ref != nullptr) {
      static_cast<SceneUserdata*>(data)->scene = scene_ref->weak_from_this();
    }
    luaL_getmetatable(state, metatable_name);
    lua_setmetatable(state, -2);
    return 1;
  }

  //! The scene of the first argument, or null when that is another thing or its
  //! scene is over.
  auto SceneOf(lua_State* state, const char* metatable_name)
    -> observer_ptr<scene::Scene>
  {
    if (!HasMetatable(state, 1, metatable_name)) {
      return nullptr;
    }
    // Whoever runs the scene keeps it during the call.
    const auto& userdata
      = *static_cast<const SceneUserdata*>(lua_touserdata(state, 1));
    return observer_ptr { userdata.scene.lock().get() };
  }

  auto ReturnNil(lua_State* state) -> int
  {
    lua_pushnil(state);
    return 1;
  }

  auto ReturnBoolean(lua_State* state, const bool value) -> int
  {
    lua_pushboolean(state, value ? 1 : 0);
    return 1;
  }

  //=== Systems ===-----------------------------------------------------------//

  //! What scripts call a system, and how the scene changes it.
  template <typename System> struct Scripted;
  template <> struct Scripted<env::Fog> {
    static constexpr const char* kName = "fog";
    static constexpr const char* kMetatable = "oxygen.scene.environment.fog";
    static auto Edit(scene::Scene& scene) { return scene.GetFog(); }
  };
  template <> struct Scripted<env::SkyAtmosphere> {
    static constexpr const char* kName = "sky_atmosphere";
    static constexpr const char* kMetatable
      = "oxygen.scene.environment.sky_atmosphere";
    static auto Edit(scene::Scene& scene) { return scene.GetSkyAtmosphere(); }
  };
  template <> struct Scripted<env::SkyLight> {
    static constexpr const char* kName = "sky_light";
    static constexpr const char* kMetatable
      = "oxygen.scene.environment.sky_light";
    static auto Edit(scene::Scene& scene) { return scene.GetSkyLight(); }
  };
  template <> struct Scripted<env::SkySphere> {
    static constexpr const char* kName = "sky_sphere";
    static constexpr const char* kMetatable
      = "oxygen.scene.environment.sky_sphere";
    static auto Edit(scene::Scene& scene) { return scene.GetSkySphere(); }
  };
  template <> struct Scripted<env::VolumetricClouds> {
    static constexpr const char* kName = "clouds";
    static constexpr const char* kMetatable = "oxygen.scene.environment.clouds";
    static auto Edit(scene::Scene& scene)
    {
      return scene.GetVolumetricClouds();
    }
  };
  template <> struct Scripted<env::PostProcessVolume> {
    static constexpr const char* kName = "post_process";
    static constexpr const char* kMetatable
      = "oxygen.scene.environment.post_process";
    static auto Edit(scene::Scene& scene)
    {
      return scene.GetPostProcessVolume();
    }
  };

  //! Asks \p visit for each system that scripts know, until one says true.
  template <typename Visit> auto AnySystem(const Visit& visit) -> bool
  {
    return visit.template operator()<env::Fog>()
      || visit.template operator()<env::SkyAtmosphere>()
      || visit.template operator()<env::SkyLight>()
      || visit.template operator()<env::SkySphere>()
      || visit.template operator()<env::VolumetricClouds>()
      || visit.template operator()<env::PostProcessVolume>();
  }

  template <typename System>
  auto FindSystem(const observer_ptr<scene::Scene> scene_ref)
    -> observer_ptr<const System>
  {
    const auto environment
      = scene_ref != nullptr ? scene_ref->GetEnvironment() : nullptr;
    return environment != nullptr ? environment->TryGetSystem<System>()
                                  : nullptr;
  }

  //! The second argument, when it is a string.
  auto SystemNameArgument(lua_State* state) -> std::string_view
  {
    size_t length = 0;
    const char* const name = lua_tolstring(state, 2, &length);
    return name != nullptr ? std::string_view { name, length }
                           : std::string_view {};
  }

  auto EnvironmentSystems(lua_State* state) -> int
  {
    const auto scene_ref = SceneOf(state, kEnvironmentMetatable);
    lua_newtable(state);
    int index = 1;
    AnySystem([&]<typename System> -> bool {
      if (FindSystem<System>(scene_ref) != nullptr) {
        lua_pushstring(state, Scripted<System>::kName);
        lua_rawseti(state, -2, index++);
      }
      return false; // on to the next
    });
    return 1;
  }

  auto EnvironmentHasSystem(lua_State* state) -> int
  {
    const auto scene_ref = SceneOf(state, kEnvironmentMetatable);
    const auto name = SystemNameArgument(state);
    return ReturnBoolean(state, AnySystem([&]<typename System> -> bool {
      return name == Scripted<System>::kName
        && FindSystem<System>(scene_ref) != nullptr;
    }));
  }

  auto EnvironmentRemoveSystem(lua_State* state) -> int
  {
    const auto scene_ref = SceneOf(state, kEnvironmentMetatable);
    const auto name = SystemNameArgument(state);
    return ReturnBoolean(
      state, scene_ref != nullptr && AnySystem([&]<typename System> -> bool {
        return name == Scripted<System>::kName
          && Scripted<System>::Edit(*scene_ref).Detach();
      }));
  }

  template <typename System> auto GetSystem(lua_State* state) -> int
  {
    const auto scene_ref = SceneOf(state, kEnvironmentMetatable);
    if (FindSystem<System>(scene_ref) == nullptr) {
      return ReturnNil(state);
    }
    return PushSceneUserdata(state, scene_ref, Scripted<System>::kMetatable);
  }

  template <typename System> auto EnsureSystem(lua_State* state) -> int
  {
    const auto scene_ref = SceneOf(state, kEnvironmentMetatable);
    if (scene_ref != nullptr && FindSystem<System>(scene_ref) == nullptr) {
      Scripted<System>::Edit(*scene_ref).Attach();
    }
    return GetSystem<System>(state);
  }

  //=== Fog ===---------------------------------------------------------------//

  auto FogGetModel(lua_State* state) -> int
  {
    const auto fog
      = FindSystem<env::Fog>(SceneOf(state, Scripted<env::Fog>::kMetatable));
    if (fog == nullptr) {
      return ReturnNil(state);
    }
    lua_pushstring(state,
      fog->GetModel() == env::FogModel::kVolumetric ? "volumetric"
                                                    : "exponential_height");
    return 1;
  }

  auto FogSetModel(lua_State* state) -> int
  {
    const auto scene_ref = SceneOf(state, Scripted<env::Fog>::kMetatable);
    const auto model = SystemNameArgument(state);
    const bool volumetric = model == "volumetric";
    if (scene_ref == nullptr
      || (!volumetric && model != "exponential_height")) {
      return ReturnBoolean(state, false);
    }
    return ReturnBoolean(state,
      scene_ref->GetFog().SetModel(volumetric
          ? env::FogModel::kVolumetric
          : env::FogModel::kExponentialHeight));
  }

  template <auto Getter> auto FogGetFloat(lua_State* state) -> int
  {
    const auto fog
      = FindSystem<env::Fog>(SceneOf(state, Scripted<env::Fog>::kMetatable));
    if (fog == nullptr) {
      return ReturnNil(state);
    }
    lua_pushnumber(state, ((*fog).*Getter)());
    return 1;
  }

  template <auto Setter> auto FogSetFloat(lua_State* state) -> int
  {
    const auto scene_ref = SceneOf(state, Scripted<env::Fog>::kMetatable);
    if (scene_ref == nullptr || lua_isnumber(state, 2) == 0) {
      return ReturnBoolean(state, false);
    }
    auto fog = scene_ref->GetFog();
    return ReturnBoolean(state,
      (fog.*Setter)(static_cast<float>(lua_tonumber(state, 2)), nullptr));
  }

  auto FogGetSingleScatteringAlbedoRgb(lua_State* state) -> int
  {
    const auto fog
      = FindSystem<env::Fog>(SceneOf(state, Scripted<env::Fog>::kMetatable));
    if (fog == nullptr) {
      return ReturnNil(state);
    }
    return PushVec3(state, fog->GetSingleScatteringAlbedoRgb());
  }

  auto FogSetSingleScatteringAlbedoRgb(lua_State* state) -> int
  {
    const auto scene_ref = SceneOf(state, Scripted<env::Fog>::kMetatable);
    Vec3 albedo {};
    return ReturnBoolean(state,
      scene_ref != nullptr && TryCheckVec3(state, 2, albedo)
        && scene_ref->GetFog().SetSingleScatteringAlbedoRgb(albedo));
  }

  //=== Systems that are read and set as a table ===--------------------------//

  //! A setting that has the same type in a script.
  template <typename Settings> struct SettingField {
    const char* name;
    std::variant<float Settings::*, bool Settings::*, Vec3 Settings::*> member;
  };

  auto PushValue(lua_State* state, const float value) -> void
  {
    lua_pushnumber(state, value);
  }
  auto PushValue(lua_State* state, const bool value) -> void
  {
    lua_pushboolean(state, value ? 1 : 0);
  }
  auto PushValue(lua_State* state, const Vec3& value) -> void
  {
    PushVec3(state, value);
  }

  // Each takes over what is on top of the stack, when it has the right type.
  auto ReadValue(lua_State* state, float& value) -> void
  {
    if (lua_isnumber(state, -1) != 0) {
      value = static_cast<float>(lua_tonumber(state, -1));
    }
  }
  auto ReadValue(lua_State* state, bool& value) -> void
  {
    if (lua_isboolean(state, -1)) {
      value = lua_toboolean(state, -1) != 0;
    }
  }
  auto ReadValue(lua_State* state, Vec3& value) -> void
  {
    static_cast<void>(TryCheckVec3(state, -1, value));
  }

  template <typename Settings>
  auto PushFields(lua_State* state, const Settings& settings,
    const std::span<const SettingField<Settings>> fields) -> void
  {
    for (const auto& field : fields) {
      std::visit(
        [&](const auto member) -> void { PushValue(state, settings.*member); },
        field.member);
      lua_setfield(state, -2, field.name);
    }
  }

  template <typename Settings>
  auto ReadFields(lua_State* state, Settings& settings,
    const std::span<const SettingField<Settings>> fields) -> void
  {
    for (const auto& field : fields) {
      lua_getfield(state, 2, field.name);
      std::visit(
        [&](const auto member) -> void { ReadValue(state, settings.*member); },
        field.member);
      lua_pop(state, 1);
    }
  }

  constexpr auto kFieldsOfSkyAtmosphere
    = std::to_array<SettingField<env::SkyAtmosphereSettings>>({
      {
        .name = "planet_radius_meters",
        .member = &env::SkyAtmosphereSettings::planet_radius_m,
      },
      {
        .name = "atmosphere_height_meters",
        .member = &env::SkyAtmosphereSettings::atmosphere_height_m,
      },
      {
        .name = "planet_anchor_world_position",
        .member = &env::SkyAtmosphereSettings::planet_anchor_position_ws,
      },
      {
        .name = "ground_albedo_rgb",
        .member = &env::SkyAtmosphereSettings::ground_albedo_rgb,
      },
      {
        .name = "rayleigh_scattering_rgb",
        .member = &env::SkyAtmosphereSettings::rayleigh_scattering_rgb,
      },
      {
        .name = "rayleigh_scale_height_meters",
        .member = &env::SkyAtmosphereSettings::rayleigh_scale_height_m,
      },
      {
        .name = "mie_scattering_rgb",
        .member = &env::SkyAtmosphereSettings::mie_scattering_rgb,
      },
      {
        .name = "mie_scale_height_meters",
        .member = &env::SkyAtmosphereSettings::mie_scale_height_m,
      },
      {
        .name = "mie_absorption_rgb",
        .member = &env::SkyAtmosphereSettings::mie_absorption_rgb,
      },
      {
        .name = "mie_anisotropy",
        .member = &env::SkyAtmosphereSettings::mie_anisotropy,
      },
      {
        .name = "ozone_absorption_rgb",
        .member = &env::SkyAtmosphereSettings::ozone_absorption_rgb,
      },
      {
        .name = "multi_scattering_factor",
        .member = &env::SkyAtmosphereSettings::multi_scattering_factor,
      },
      {
        .name = "sun_disk_enabled",
        .member = &env::SkyAtmosphereSettings::sun_disk_enabled,
      },
      {
        .name = "aerial_perspective_distance_scale",
        .member
        = &env::SkyAtmosphereSettings::aerial_perspective_distance_scale,
      },
      {
        .name = "aerial_scattering_strength",
        .member = &env::SkyAtmosphereSettings::aerial_scattering_strength,
      },
    });
  constexpr auto kFieldsOfSkyLight
    = std::to_array<SettingField<env::SkyLightSettings>>({
      {
        .name = "intensity_mul",
        .member = &env::SkyLightSettings::intensity_mul,
      },
      { .name = "tint_rgb", .member = &env::SkyLightSettings::tint_rgb },
      {
        .name = "diffuse_intensity",
        .member = &env::SkyLightSettings::diffuse_intensity,
      },
      {
        .name = "specular_intensity",
        .member = &env::SkyLightSettings::specular_intensity,
      },
      {
        .name = "illuminance_lux",
        .member = &env::SkyLightSettings::illuminance_lux,
      },
    });
  constexpr auto kFieldsOfSkySphere
    = std::to_array<SettingField<env::SkySphereSettings>>({
      {
        .name = "solid_color_rgb",
        .member = &env::SkySphereSettings::solid_color_rgb,
      },
      { .name = "intensity", .member = &env::SkySphereSettings::intensity },
      {
        .name = "rotation_radians",
        .member = &env::SkySphereSettings::rotation_radians,
      },
      {
        .name = "illuminance_lux",
        .member = &env::SkySphereSettings::illuminance_lux,
      },
      { .name = "tint_rgb", .member = &env::SkySphereSettings::tint_rgb },
    });
  constexpr auto kFieldsOfVolumetricClouds
    = std::to_array<SettingField<env::VolumetricCloudsSettings>>({
      {
        .name = "base_altitude_meters",
        .member = &env::VolumetricCloudsSettings::base_altitude_m,
      },
      {
        .name = "layer_thickness_meters",
        .member = &env::VolumetricCloudsSettings::layer_thickness_m,
      },
      {
        .name = "coverage",
        .member = &env::VolumetricCloudsSettings::coverage,
      },
      {
        .name = "extinction_sigma_t_per_meter",
        .member = &env::VolumetricCloudsSettings::extinction_sigma_t_per_m,
      },
      {
        .name = "single_scattering_albedo_rgb",
        .member = &env::VolumetricCloudsSettings::single_scattering_albedo_rgb,
      },
      {
        .name = "phase_anisotropy",
        .member = &env::VolumetricCloudsSettings::phase_g,
      },
      {
        .name = "wind_direction_ws",
        .member = &env::VolumetricCloudsSettings::wind_dir_ws,
      },
      {
        .name = "wind_speed_mps",
        .member = &env::VolumetricCloudsSettings::wind_speed_mps,
      },
      {
        .name = "shadow_strength",
        .member = &env::VolumetricCloudsSettings::shadow_strength,
      },
    });

  auto ReadIntegerField(lua_State* state, const char* name)
    -> std::optional<std::uint64_t>
  {
    lua_getfield(state, 2, name);
    auto value = std::optional<std::uint64_t> {};
    if (lua_isnumber(state, -1) != 0) {
      value = static_cast<std::uint64_t>(lua_tointeger(state, -1));
    }
    lua_pop(state, 1);
    return value;
  }

  auto PushSettings(
    lua_State* state, const env::SkyAtmosphereSettings& settings) -> void
  {
    PushFields<env::SkyAtmosphereSettings>(
      state, settings, kFieldsOfSkyAtmosphere);
    lua_pushinteger(state, static_cast<lua_Integer>(settings.transform_mode));
    lua_setfield(state, -2, "transform_mode");
  }
  auto ReadSettings(lua_State* state, env::SkyAtmosphereSettings& settings)
    -> void
  {
    ReadFields<env::SkyAtmosphereSettings>(
      state, settings, kFieldsOfSkyAtmosphere);
    if (const auto mode = ReadIntegerField(state, "transform_mode")) {
      constexpr std::uint64_t kNoMode
        = std::numeric_limits<std::uint8_t>::max();
      settings.transform_mode = static_cast<env::SkyAtmosphereTransformMode>(
        std::min(*mode, kNoMode));
    }
  }

  //! What the sky light and the sky sphere have in common: a source with a
  //! name, and a cubemap.
  template <typename Settings, typename Source>
  auto PushSource(lua_State* state, const Settings& settings,
    const std::array<std::pair<std::string_view, Source>, 2>& names) -> void
  {
    const auto& name = settings.source == names.front().second
      ? names.front().first
      : names.back().first;
    lua_pushlstring(state, name.data(), name.size());
    lua_setfield(state, -2, "source");
    lua_pushinteger(
      state, static_cast<lua_Integer>(settings.cubemap_resource.get()));
    lua_setfield(state, -2, "cubemap_resource_key");
  }
  template <typename Settings, typename Source>
  auto ReadSource(lua_State* state, Settings& settings,
    const std::array<std::pair<std::string_view, Source>, 2>& names) -> void
  {
    lua_getfield(state, 2, "source");
    size_t length = 0;
    if (const char* const text = lua_tolstring(state, -1, &length)) {
      for (const auto& [name, source] : names) {
        if (name == std::string_view { text, length }) {
          settings.source = source;
        }
      }
    }
    lua_pop(state, 1);
    if (const auto key = ReadIntegerField(state, "cubemap_resource_key")) {
      settings.cubemap_resource = content::ResourceKey { *key };
    }
  }

  constexpr auto kSkyLightSources
    = std::array<std::pair<std::string_view, env::SkyLightSource>, 2> {
        {
          { "captured_scene", env::SkyLightSource::kCapturedScene },
          { "specified_cubemap", env::SkyLightSource::kSpecifiedCubemap },
        },
      };
  constexpr auto kSkySphereSources
    = std::array<std::pair<std::string_view, env::SkySphereSource>, 2> {
        {
          { "cubemap", env::SkySphereSource::kCubemap },
          { "solid_color", env::SkySphereSource::kSolidColor },
        },
      };

  auto PushSettings(lua_State* state, const env::SkyLightSettings& settings)
    -> void
  {
    PushFields<env::SkyLightSettings>(state, settings, kFieldsOfSkyLight);
    PushSource(state, settings, kSkyLightSources);
  }
  auto ReadSettings(lua_State* state, env::SkyLightSettings& settings) -> void
  {
    ReadFields<env::SkyLightSettings>(state, settings, kFieldsOfSkyLight);
    ReadSource(state, settings, kSkyLightSources);
  }

  auto PushSettings(lua_State* state, const env::SkySphereSettings& settings)
    -> void
  {
    PushFields<env::SkySphereSettings>(state, settings, kFieldsOfSkySphere);
    PushSource(state, settings, kSkySphereSources);
  }
  auto ReadSettings(lua_State* state, env::SkySphereSettings& settings) -> void
  {
    ReadFields<env::SkySphereSettings>(state, settings, kFieldsOfSkySphere);
    ReadSource(state, settings, kSkySphereSources);
  }

  auto PushSettings(
    lua_State* state, const env::VolumetricCloudsSettings& settings) -> void
  {
    PushFields<env::VolumetricCloudsSettings>(
      state, settings, kFieldsOfVolumetricClouds);
  }
  auto ReadSettings(lua_State* state, env::VolumetricCloudsSettings& settings)
    -> void
  {
    ReadFields<env::VolumetricCloudsSettings>(
      state, settings, kFieldsOfVolumetricClouds);
  }

  template <typename System> auto SystemGet(lua_State* state) -> int
  {
    const auto system
      = FindSystem<System>(SceneOf(state, Scripted<System>::kMetatable));
    if (system == nullptr) {
      return ReturnNil(state);
    }
    lua_newtable(state);
    PushSettings(state, system->GetSettings());
    return 1;
  }

  //! Sets the fields that the table has. When one of them is refused, none is
  //! set.
  template <typename System> auto SystemSet(lua_State* state) -> int
  {
    const auto scene_ref = SceneOf(state, Scripted<System>::kMetatable);
    const auto system = FindSystem<System>(scene_ref);
    if (system == nullptr || lua_type(state, 2) != LUA_TTABLE) {
      return ReturnBoolean(state, false);
    }
    auto settings = system->GetSettings();
    ReadSettings(state, settings);
    return ReturnBoolean(
      state, Scripted<System>::Edit(*scene_ref).Set(settings));
  }

  //=== Post process ===------------------------------------------------------//

  struct ExposureFloatField {
    const char* name;
    float scene::ExposureSettings::* member;
  };

  constexpr auto kExposureFloatFields = std::array {
    ExposureFloatField {
      .name = "exposure_compensation_ev",
      .member = &scene::ExposureSettings::compensation_ev,
    },
    ExposureFloatField {
      .name = "exposure_key",
      .member = &scene::ExposureSettings::key,
    },
    ExposureFloatField {
      .name = "manual_exposure_ev",
      .member = &scene::ExposureSettings::manual_ev,
    },
    ExposureFloatField {
      .name = "auto_exposure_min_ev",
      .member = &scene::ExposureSettings::min_ev,
    },
    ExposureFloatField {
      .name = "auto_exposure_max_ev",
      .member = &scene::ExposureSettings::max_ev,
    },
    ExposureFloatField {
      .name = "auto_exposure_speed_up",
      .member = &scene::ExposureSettings::speed_up,
    },
    ExposureFloatField {
      .name = "auto_exposure_speed_down",
      .member = &scene::ExposureSettings::speed_down,
    },
    ExposureFloatField {
      .name = "auto_exposure_low_percentile",
      .member = &scene::ExposureSettings::low_percentile,
    },
    ExposureFloatField {
      .name = "auto_exposure_high_percentile",
      .member = &scene::ExposureSettings::high_percentile,
    },
    ExposureFloatField {
      .name = "auto_exposure_min_log_luminance",
      .member = &scene::ExposureSettings::min_log_luminance,
    },
    ExposureFloatField {
      .name = "auto_exposure_log_luminance_range",
      .member = &scene::ExposureSettings::log_luminance_range,
    },
    ExposureFloatField {
      .name = "auto_exposure_target_luminance",
      .member = &scene::ExposureSettings::target_luminance,
    },
    ExposureFloatField {
      .name = "auto_exposure_spot_meter_radius",
      .member = &scene::ExposureSettings::spot_meter_radius,
    },
    ExposureFloatField {
      .name = "auto_exposure_black_influence",
      .member = &scene::ExposureSettings::black_influence,
    },
    ExposureFloatField {
      .name = "auto_exposure_transition_distance_ev",
      .member = &scene::ExposureSettings::transition_distance,
    },
  };

  constexpr auto kPostProcessFloatFields
    = std::to_array<std::pair<const char*, float PostProcessVolumeSettings::*>>(
      {
        { "bloom_intensity", &PostProcessVolumeSettings::bloom_intensity },
        { "bloom_threshold", &PostProcessVolumeSettings::bloom_threshold },
        { "saturation", &PostProcessVolumeSettings::saturation },
        { "contrast", &PostProcessVolumeSettings::contrast },
        {
          "vignette_intensity",
          &PostProcessVolumeSettings::vignette_intensity,
        },
        { "display_gamma", &PostProcessVolumeSettings::display_gamma },
      });

  constexpr auto kToneMappers = std::array {
    std::pair { std::string_view { "none" }, engine::ToneMapper::kNone },
    std::pair {
      std::string_view { "aces_fitted" }, engine::ToneMapper::kAcesFitted },
    std::pair { std::string_view { "filmic" }, engine::ToneMapper::kFilmic },
    std::pair {
      std::string_view { "reinhard" }, engine::ToneMapper::kReinhard },
  };
  constexpr auto kExposureModes = std::array {
    std::pair { std::string_view { "manual" }, engine::ExposureMode::kManual },
    std::pair { std::string_view { "manual_camera" },
      engine::ExposureMode::kManualCamera },
    std::pair { std::string_view { "auto" }, engine::ExposureMode::kAuto },
  };
  constexpr auto kMeteringModes = std::array {
    std::pair {
      std::string_view { "average" }, engine::MeteringMode::kAverage },
    std::pair { std::string_view { "center_weighted" },
      engine::MeteringMode::kCenterWeighted },
    std::pair { std::string_view { "spot" }, engine::MeteringMode::kSpot },
  };

  auto RejectPostProcess(lua_State* state, const std::string_view reason) -> int
  {
    LOG_F(WARNING, "Script post-process edit rejected: {}", reason);
    lua_pushboolean(state, 0);
    lua_pushlstring(state, reason.data(), reason.size());
    return 2;
  }

  //! Sets a field to the name of an enumerator.
  template <typename Enum, size_t Size>
  auto SetEnumField(lua_State* state, const char* field, const Enum value,
    const std::array<std::pair<std::string_view, Enum>, Size>& choices) -> void
  {
    for (const auto& [name, candidate] : choices) {
      if (candidate == value) {
        lua_pushlstring(state, name.data(), name.size());
        lua_setfield(state, -2, field);
      }
    }
  }

  auto ReadOptionalPostProcessFloat(
    lua_State* state, const int table, const char* field, float& value) -> bool
  {
    lua_getfield(state, table, field);
    const auto type = lua_type(state, -1);
    if (type == LUA_TNIL) {
      lua_pop(state, 1);
      return true;
    }
    const auto number = type == LUA_TNUMBER
      ? lua_tonumber(state, -1)
      : std::numeric_limits<double>::quiet_NaN();
    lua_pop(state, 1);
    if (!std::isfinite(number)
      || std::abs(number) > std::numeric_limits<float>::max()) {
      return false;
    }
    value = static_cast<float>(number);
    return true;
  }

  template <typename Enum, size_t Size>
  auto ReadOptionalPostProcessEnum(lua_State* state, const char* field,
    Enum& value,
    const std::array<std::pair<std::string_view, Enum>, Size>& choices) -> bool
  {
    lua_getfield(state, 2, field);
    if (lua_isnil(state, -1)) {
      lua_pop(state, 1);
      return true;
    }
    size_t length = 0;
    const auto* text = lua_type(state, -1) == LUA_TSTRING
      ? lua_tolstring(state, -1, &length)
      : nullptr;
    const auto requested
      = text != nullptr ? std::string_view(text, length) : std::string_view {};
    for (const auto& [name, candidate] : choices) {
      if (name == requested) {
        value = candidate;
        lua_pop(state, 1);
        return true;
      }
    }
    lua_pop(state, 1);
    return false;
  }

  auto ReadExposureCurve(lua_State* state, scene::ExposureSettings& settings)
    -> bool
  {
    lua_getfield(state, 2, "auto_exposure_compensation_curve");
    if (lua_isnil(state, -1)) {
      lua_pop(state, 1);
      return true;
    }
    if (lua_type(state, -1) != LUA_TTABLE
      || std::cmp_greater(
        lua_objlen(state, -1), engine::kMaxExposureCompensationCurveKeys)) {
      lua_pop(state, 1);
      return false;
    }
    const auto count = lua_objlen(state, -1);
    settings.compensation_curve.clear();
    settings.compensation_curve.reserve(static_cast<size_t>(count));
    for (int index = 1; index <= count; ++index) {
      lua_rawgeti(state, -1, index);
      if (lua_type(state, -1) != LUA_TTABLE) {
        lua_pop(state, 2);
        return false;
      }
      auto key = scene::ExposureCompensationKey {};
      lua_getfield(state, -1, "metered_ev");
      const bool has_ev = lua_type(state, -1) == LUA_TNUMBER;
      lua_pop(state, 1);
      lua_getfield(state, -1, "compensation_ev");
      const bool has_compensation = lua_type(state, -1) == LUA_TNUMBER;
      lua_pop(state, 1);
      const auto table = lua_gettop(state);
      const bool valid = has_ev && has_compensation
        && ReadOptionalPostProcessFloat(
          state, table, "metered_ev", key.metered_ev)
        && ReadOptionalPostProcessFloat(
          state, table, "compensation_ev", key.compensation_ev);
      lua_pop(state, 1);
      if (!valid) {
        lua_pop(state, 1);
        return false;
      }
      settings.compensation_curve.push_back(key);
    }
    lua_pop(state, 1);
    return true;
  }

  auto ReadExposureMask(lua_State* state, content::ResourceKey& key) -> bool
  {
    lua_getfield(state, 2, "auto_exposure_metering_mask");
    if (lua_isnil(state, -1)) {
      lua_pop(state, 1);
      return true;
    }
    size_t length = 0;
    const auto* text = lua_type(state, -1) == LUA_TSTRING
      ? lua_tolstring(state, -1, &length)
      : nullptr;
    uint64_t raw = 0;
    bool valid = false;
    constexpr auto kMaxResourceKeyDigits
      = std::numeric_limits<uint64_t>::digits10 + 1;
    if (text != nullptr && length > 0
      && std::cmp_less_equal(length, kMaxResourceKeyDigits)) {
      const auto* end = std::next(text, static_cast<std::ptrdiff_t>(length));
      const auto parsed = std::from_chars(text, end, raw);
      valid = parsed.ec == std::errc {} && parsed.ptr == end;
    }
    lua_pop(state, 1);
    if (valid) {
      key = content::ResourceKey { raw };
    }
    return valid;
  }

  auto PostProcessGet(lua_State* state) -> int
  {
    const auto system = FindSystem<env::PostProcessVolume>(
      SceneOf(state, Scripted<env::PostProcessVolume>::kMetatable));
    if (system == nullptr) {
      return ReturnNil(state);
    }
    const auto& settings = system->GetSettings();
    const auto& exposure = settings.exposure;
    lua_newtable(state);
    SetEnumField(state, "tone_mapper", settings.tone_mapper, kToneMappers);
    SetEnumField(state, "exposure_mode", exposure.mode, kExposureModes);
    SetEnumField(state, "auto_exposure_metering_mode", exposure.metering_mode,
      kMeteringModes);
    lua_pushboolean(state, exposure.enabled ? 1 : 0);
    lua_setfield(state, -2, "exposure_enabled");
    for (const auto& field : kExposureFloatFields) {
      lua_pushnumber(state, exposure.*field.member);
      lua_setfield(state, -2, field.name);
    }
    for (const auto& [name, member] : kPostProcessFloatFields) {
      lua_pushnumber(state, settings.*member);
      lua_setfield(state, -2, name);
    }
    // Luau numbers cannot represent all uint64 resource identities exactly.
    const auto mask = std::to_string(exposure.metering_mask.get());
    lua_pushlstring(state, mask.data(), mask.size());
    lua_setfield(state, -2, "auto_exposure_metering_mask");
    lua_createtable(
      state, static_cast<int>(exposure.compensation_curve.size()), 0);
    int key_index = 1;
    for (const auto& key : exposure.compensation_curve) {
      lua_createtable(state, 0, 2);
      lua_pushnumber(state, key.metered_ev);
      lua_setfield(state, -2, "metered_ev");
      lua_pushnumber(state, key.compensation_ev);
      lua_setfield(state, -2, "compensation_ev");
      lua_rawseti(state, -2, key_index++);
    }
    lua_setfield(state, -2, "auto_exposure_compensation_curve");
    return 1;
  }

  auto PostProcessSet(lua_State* state) -> int
  {
    const auto scene_ref
      = SceneOf(state, Scripted<env::PostProcessVolume>::kMetatable);
    const auto system = FindSystem<env::PostProcessVolume>(scene_ref);
    if (system == nullptr || lua_type(state, 2) != LUA_TTABLE) {
      return RejectPostProcess(state,
        "an active post-process system and a settings table are required");
    }
    auto settings = system->GetSettings();
    auto& exposure = settings.exposure;
    if (!ReadOptionalPostProcessEnum(
          state, "tone_mapper", settings.tone_mapper, kToneMappers)
      || !ReadOptionalPostProcessEnum(
        state, "exposure_mode", exposure.mode, kExposureModes)
      || !ReadOptionalPostProcessEnum(state, "auto_exposure_metering_mode",
        exposure.metering_mode, kMeteringModes)) {
      return RejectPostProcess(
        state, "unknown tone mapper, exposure mode or metering mode");
    }
    lua_getfield(state, 2, "exposure_enabled");
    if (!lua_isnil(state, -1) && lua_type(state, -1) != LUA_TBOOLEAN) {
      lua_pop(state, 1);
      return RejectPostProcess(state, "exposure_enabled must be a boolean");
    }
    if (!lua_isnil(state, -1)) {
      exposure.enabled = lua_toboolean(state, -1) != 0;
    }
    lua_pop(state, 1);
    for (const auto& field : kExposureFloatFields) {
      if (!ReadOptionalPostProcessFloat(
            state, 2, field.name, exposure.*field.member)) {
        return RejectPostProcess(state, field.name);
      }
    }
    for (const auto& [name, member] : kPostProcessFloatFields) {
      if (!ReadOptionalPostProcessFloat(state, 2, name, settings.*member)) {
        return RejectPostProcess(state, name);
      }
    }
    if (!ReadExposureCurve(state, exposure)
      || !ReadExposureMask(state, exposure.metering_mask)) {
      return RejectPostProcess(
        state, "invalid compensation curve or metering mask resource key");
    }
    auto error = scene::EditError {};
    if (!scene_ref->GetPostProcessVolume().Set(settings, &error)) {
      return RejectPostProcess(state, error.field + ": " + error.message);
    }
    return ReturnBoolean(state, true);
  }

  constexpr auto kEnvironmentMethods = std::to_array<BindingFunction>({
    {
      .name = "systems",
      .function = EnvironmentSystems,
      .signature = "() -> { EnvironmentSystemName }",
    },
    {
      .name = "has_system",
      .function = EnvironmentHasSystem,
      .signature = "(name: EnvironmentSystemName) -> boolean",
    },
    {
      .name = "remove_system",
      .function = EnvironmentRemoveSystem,
      .signature = "(name: EnvironmentSystemName) -> boolean",
    },
    {
      .name = "ensure_fog",
      .function = EnsureSystem<env::Fog>,
      .signature = "() -> FogSystem?",
    },
    {
      .name = "fog",
      .function = GetSystem<env::Fog>,
      .signature = "() -> FogSystem?",
    },
    {
      .name = "ensure_sky_atmosphere",
      .function = EnsureSystem<env::SkyAtmosphere>,
      .signature = "() -> SkyAtmosphereSystem?",
    },
    {
      .name = "sky_atmosphere",
      .function = GetSystem<env::SkyAtmosphere>,
      .signature = "() -> SkyAtmosphereSystem?",
    },
    {
      .name = "ensure_sky_light",
      .function = EnsureSystem<env::SkyLight>,
      .signature = "() -> SkyLightSystem?",
    },
    {
      .name = "sky_light",
      .function = GetSystem<env::SkyLight>,
      .signature = "() -> SkyLightSystem?",
    },
    {
      .name = "ensure_sky_sphere",
      .function = EnsureSystem<env::SkySphere>,
      .signature = "() -> SkySphereSystem?",
    },
    {
      .name = "sky_sphere",
      .function = GetSystem<env::SkySphere>,
      .signature = "() -> SkySphereSystem?",
    },
    {
      .name = "ensure_clouds",
      .function = EnsureSystem<env::VolumetricClouds>,
      .signature = "() -> CloudsSystem?",
    },
    {
      .name = "clouds",
      .function = GetSystem<env::VolumetricClouds>,
      .signature = "() -> CloudsSystem?",
    },
    {
      .name = "ensure_post_process",
      .function = EnsureSystem<env::PostProcessVolume>,
      .signature = "() -> PostProcessSystem?",
    },
    {
      .name = "post_process",
      .function = GetSystem<env::PostProcessVolume>,
      .signature = "() -> PostProcessSystem?",
    },
  });

  constexpr auto kFogMethods = std::to_array<BindingFunction>({
    {
      .name = "get_model",
      .function = FogGetModel,
      .signature = "() -> FogModel?",
    },
    {
      .name = "set_model",
      .function = FogSetModel,
      .signature = "(model: FogModel) -> boolean",
    },
    {
      .name = "get_extinction_sigma_t_per_meter",
      .function = FogGetFloat<&env::Fog::GetExtinctionSigmaTPerMeter>,
      .signature = "() -> number?",
    },
    {
      .name = "set_extinction_sigma_t_per_meter",
      .function
      = FogSetFloat<&scene::FogInterface::SetExtinctionSigmaTPerMeter>,
      .signature = "(value: number) -> boolean",
    },
    {
      .name = "get_height_falloff_per_meter",
      .function = FogGetFloat<&env::Fog::GetHeightFalloffPerMeter>,
      .signature = "() -> number?",
    },
    {
      .name = "set_height_falloff_per_meter",
      .function = FogSetFloat<&scene::FogInterface::SetHeightFalloffPerMeter>,
      .signature = "(value: number) -> boolean",
    },
    {
      .name = "get_height_offset_meters",
      .function = FogGetFloat<&env::Fog::GetHeightOffsetMeters>,
      .signature = "() -> number?",
    },
    {
      .name = "set_height_offset_meters",
      .function = FogSetFloat<&scene::FogInterface::SetHeightOffsetMeters>,
      .signature = "(value: number) -> boolean",
    },
    {
      .name = "get_start_distance_meters",
      .function = FogGetFloat<&env::Fog::GetStartDistanceMeters>,
      .signature = "() -> number?",
    },
    {
      .name = "set_start_distance_meters",
      .function = FogSetFloat<&scene::FogInterface::SetStartDistanceMeters>,
      .signature = "(value: number) -> boolean",
    },
    {
      .name = "get_max_opacity",
      .function = FogGetFloat<&env::Fog::GetMaxOpacity>,
      .signature = "() -> number?",
    },
    {
      .name = "set_max_opacity",
      .function = FogSetFloat<&scene::FogInterface::SetMaxOpacity>,
      .signature = "(value: number) -> boolean",
    },
    {
      .name = "get_single_scattering_albedo_rgb",
      .function = FogGetSingleScatteringAlbedoRgb,
      .signature = "() -> vector?",
    },
    {
      .name = "set_single_scattering_albedo_rgb",
      .function = FogSetSingleScatteringAlbedoRgb,
      .signature = "(albedo: vector) -> boolean",
    },
    {
      .name = "get_anisotropy",
      .function = FogGetFloat<&env::Fog::GetAnisotropy>,
      .signature = "() -> number?",
    },
    {
      .name = "set_anisotropy",
      .function = FogSetFloat<&scene::FogInterface::SetAnisotropy>,
      .signature = "(value: number) -> boolean",
    },
  });

  constexpr auto kSkyAtmosphereMethods = std::to_array<BindingFunction>({
    {
      .name = "get",
      .function = SystemGet<env::SkyAtmosphere>,
      .signature = "() -> SkyAtmosphereSettings?",
    },
    {
      .name = "set",
      .function = SystemSet<env::SkyAtmosphere>,
      .signature = "(settings: SkyAtmosphereSettingsInput) -> boolean",
    },
  });

  constexpr auto kSkyLightMethods = std::to_array<BindingFunction>({
    {
      .name = "get",
      .function = SystemGet<env::SkyLight>,
      .signature = "() -> SkyLightSettings?",
    },
    {
      .name = "set",
      .function = SystemSet<env::SkyLight>,
      .signature = "(settings: SkyLightSettingsInput) -> boolean",
    },
  });

  constexpr auto kSkySphereMethods = std::to_array<BindingFunction>({
    {
      .name = "get",
      .function = SystemGet<env::SkySphere>,
      .signature = "() -> SkySphereSettings?",
    },
    {
      .name = "set",
      .function = SystemSet<env::SkySphere>,
      .signature = "(settings: SkySphereSettingsInput) -> boolean",
    },
  });

  constexpr auto kCloudsMethods = std::to_array<BindingFunction>({
    {
      .name = "get",
      .function = SystemGet<env::VolumetricClouds>,
      .signature = "() -> CloudsSettings?",
    },
    {
      .name = "set",
      .function = SystemSet<env::VolumetricClouds>,
      .signature = "(settings: CloudsSettingsInput) -> boolean",
    },
  });

  constexpr auto kPostProcessMethods = std::to_array<BindingFunction>({
    {
      .name = "get",
      .function = PostProcessGet,
      .signature = "() -> PostProcessSettings?",
    },
    {
      .name = "set",
      .function = PostProcessSet,
      .signature = "(settings: PostProcessSettingsInput) -> (boolean, string?)",
    },
  });

  constexpr auto kEnvironmentClasses = std::to_array<BindingClass>({
    {
      .name = "SceneEnvironment",
      .metatable = kEnvironmentMetatable,
      .methods = kEnvironmentMethods,
    },
    {
      .name = "FogSystem",
      .metatable = Scripted<env::Fog>::kMetatable,
      .methods = kFogMethods,
    },
    {
      .name = "SkyAtmosphereSystem",
      .metatable = Scripted<env::SkyAtmosphere>::kMetatable,
      .methods = kSkyAtmosphereMethods,
    },
    {
      .name = "SkyLightSystem",
      .metatable = Scripted<env::SkyLight>::kMetatable,
      .methods = kSkyLightMethods,
    },
    {
      .name = "SkySphereSystem",
      .metatable = Scripted<env::SkySphere>::kMetatable,
      .methods = kSkySphereMethods,
    },
    {
      .name = "CloudsSystem",
      .metatable = Scripted<env::VolumetricClouds>::kMetatable,
      .methods = kCloudsMethods,
    },
    {
      .name = "PostProcessSystem",
      .metatable = Scripted<env::PostProcessVolume>::kMetatable,
      .methods = kPostProcessMethods,
    },
  });

  constexpr auto kEnvironmentTypes = std::to_array<BindingTypeAlias>({
    {
      .name = "EnvironmentSystemName",
      .definition = R"("fog" | "sky_atmosphere" | "sky_light" | "sky_sphere" )"
                    R"(| "clouds" | "post_process")",
    },
    {
      .name = "FogModel",
      .definition = R"("exponential_height" | "volumetric")",
    },
    {
      .name = "SkyLightSource",
      .definition = R"("captured_scene" | "specified_cubemap")",
    },
    {
      .name = "SkySphereSource",
      .definition = R"("cubemap" | "solid_color")",
    },
    {
      .name = "ToneMapper",
      .definition = R"("none" | "aces_fitted" | "filmic" | "reinhard")",
    },
    {
      .name = "ExposureMode",
      .definition = R"("manual" | "manual_camera" | "auto")",
    },
    {
      .name = "MeteringMode",
      .definition = R"("average" | "center_weighted" | "spot")",
    },
    {
      .name = "ExposureCurveKey",
      .definition = "{ metered_ev: number, compensation_ev: number }",
    },
    {
      .name = "SkyAtmosphereSettings",
      .definition
      = "{ transform_mode: number, planet_radius_meters: number, "
        "atmosphere_height_meters: number, "
        "planet_anchor_world_position: vector, "
        "ground_albedo_rgb: vector, rayleigh_scattering_rgb: vector, "
        "rayleigh_scale_height_meters: number, "
        "mie_scattering_rgb: vector, mie_scale_height_meters: number, "
        "mie_absorption_rgb: vector, mie_anisotropy: number, "
        "ozone_absorption_rgb: vector, "
        "multi_scattering_factor: number, sun_disk_enabled: boolean, "
        "aerial_perspective_distance_scale: number, "
        "aerial_scattering_strength: number }",
    },
    {
      .name = "SkyAtmosphereSettingsInput",
      .definition = "{ transform_mode: number?, planet_radius_meters: number?, "
                    "atmosphere_height_meters: number?, "
                    "planet_anchor_world_position: vector?, "
                    "ground_albedo_rgb: vector?, "
                    "rayleigh_scattering_rgb: vector?, "
                    "rayleigh_scale_height_meters: number?, "
                    "mie_scattering_rgb: vector?, "
                    "mie_scale_height_meters: number?, "
                    "mie_absorption_rgb: vector?, mie_anisotropy: number?, "
                    "ozone_absorption_rgb: vector?, "
                    "multi_scattering_factor: number?, "
                    "sun_disk_enabled: boolean?, "
                    "aerial_perspective_distance_scale: number?, "
                    "aerial_scattering_strength: number? }",
    },
    {
      .name = "SkyLightSettings",
      .definition = "{ source: SkyLightSource, cubemap_resource_key: number, "
                    "intensity_mul: number, tint_rgb: vector, "
                    "diffuse_intensity: number, specular_intensity: number, "
                    "illuminance_lux: number }",
    },
    {
      .name = "SkyLightSettingsInput",
      .definition = "{ source: SkyLightSource?, cubemap_resource_key: number?, "
                    "intensity_mul: number?, tint_rgb: vector?, "
                    "diffuse_intensity: number?, specular_intensity: number?, "
                    "illuminance_lux: number? }",
    },
    {
      .name = "SkySphereSettings",
      .definition = "{ source: SkySphereSource, cubemap_resource_key: number, "
                    "solid_color_rgb: vector, intensity: number, "
                    "rotation_radians: number, illuminance_lux: number, "
                    "tint_rgb: vector }",
    },
    {
      .name = "SkySphereSettingsInput",
      .definition
      = "{ source: SkySphereSource?, cubemap_resource_key: number?, "
        "solid_color_rgb: vector?, intensity: number?, "
        "rotation_radians: number?, illuminance_lux: number?, "
        "tint_rgb: vector? }",
    },
    {
      .name = "CloudsSettings",
      .definition = "{ base_altitude_meters: number, "
                    "layer_thickness_meters: number, coverage: number, "
                    "extinction_sigma_t_per_meter: number, "
                    "single_scattering_albedo_rgb: vector, "
                    "phase_anisotropy: number, wind_direction_ws: vector, "
                    "wind_speed_mps: number, shadow_strength: number }",
    },
    {
      .name = "CloudsSettingsInput",
      .definition = "{ base_altitude_meters: number?, "
                    "layer_thickness_meters: number?, coverage: number?, "
                    "extinction_sigma_t_per_meter: number?, "
                    "single_scattering_albedo_rgb: vector?, "
                    "phase_anisotropy: number?, wind_direction_ws: vector?, "
                    "wind_speed_mps: number?, shadow_strength: number? }",
    },
    {
      .name = "PostProcessSettings",
      .definition
      = "{ tone_mapper: ToneMapper, exposure_mode: ExposureMode, "
        "exposure_enabled: boolean, exposure_compensation_ev: number, "
        "exposure_key: number, manual_exposure_ev: number, "
        "auto_exposure_min_ev: number, auto_exposure_max_ev: number, "
        "auto_exposure_speed_up: number, "
        "auto_exposure_speed_down: number, "
        "auto_exposure_low_percentile: number, "
        "auto_exposure_high_percentile: number, "
        "auto_exposure_min_log_luminance: number, "
        "auto_exposure_log_luminance_range: number, "
        "auto_exposure_target_luminance: number, "
        "auto_exposure_spot_meter_radius: number, "
        "auto_exposure_black_influence: number, "
        "auto_exposure_transition_distance_ev: number, "
        "auto_exposure_metering_mask: string, "
        "auto_exposure_compensation_curve: { ExposureCurveKey }, "
        "auto_exposure_metering_mode: MeteringMode, "
        "bloom_intensity: number, bloom_threshold: number, "
        "saturation: number, contrast: number, "
        "vignette_intensity: number, display_gamma: number }",
    },
    {
      .name = "PostProcessSettingsInput",
      .definition
      = "{ tone_mapper: ToneMapper?, exposure_mode: ExposureMode?, "
        "exposure_enabled: boolean?, "
        "exposure_compensation_ev: number?, exposure_key: number?, "
        "manual_exposure_ev: number?, auto_exposure_min_ev: number?, "
        "auto_exposure_max_ev: number?, "
        "auto_exposure_speed_up: number?, "
        "auto_exposure_speed_down: number?, "
        "auto_exposure_low_percentile: number?, "
        "auto_exposure_high_percentile: number?, "
        "auto_exposure_min_log_luminance: number?, "
        "auto_exposure_log_luminance_range: number?, "
        "auto_exposure_target_luminance: number?, "
        "auto_exposure_spot_meter_radius: number?, "
        "auto_exposure_black_influence: number?, "
        "auto_exposure_transition_distance_ev: number?, "
        "auto_exposure_metering_mask: string?, "
        "auto_exposure_compensation_curve: { ExposureCurveKey }?, "
        "auto_exposure_metering_mode: MeteringMode?, "
        "bloom_intensity: number?, bloom_threshold: number?, "
        "saturation: number?, contrast: number?, "
        "vignette_intensity: number?, display_gamma: number? }",
    },
  });

  constexpr auto kEnvironmentDescription
    = std::to_array<BindingNamespaceDescription>({
      {
        .path = "scene",
        .classes = kEnvironmentClasses,
        .types = kEnvironmentTypes,
      },
    });
} // namespace

auto RegisterSceneEnvironmentMetatables(lua_State* state) -> void
{
  const auto register_methods
    = [state](const char* metatable_name,
        const std::span<const BindingFunction> methods) -> void {
    luaL_newmetatable(state, metatable_name);
    lua_pushvalue(state, -1);
    lua_setfield(state, -2, "__index");
    RegisterFunctions(state, -1, methods);
    lua_pop(state, 1);
  };
  lua_setuserdatadtor(state, kTagSceneEnvironment, DestroySceneUserdata);
  register_methods(kEnvironmentMetatable, kEnvironmentMethods);
  register_methods(Scripted<env::Fog>::kMetatable, kFogMethods);
  register_methods(
    Scripted<env::SkyAtmosphere>::kMetatable, kSkyAtmosphereMethods);
  register_methods(Scripted<env::SkyLight>::kMetatable, kSkyLightMethods);
  register_methods(Scripted<env::SkySphere>::kMetatable, kSkySphereMethods);
  register_methods(Scripted<env::VolumetricClouds>::kMetatable, kCloudsMethods);
  register_methods(
    Scripted<env::PostProcessVolume>::kMetatable, kPostProcessMethods);
}

auto DescribeSceneEnvironmentBindings()
  -> std::span<const BindingNamespaceDescription>
{
  return kEnvironmentDescription;
}

auto PushSceneEnvironment(
  lua_State* state, observer_ptr<scene::Scene> scene_ref) -> int
{
  return PushSceneUserdata(state, scene_ref, kEnvironmentMetatable);
}

} // namespace oxygen::scripting::bindings
