//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <utility>

#include <Oxygen/Scene/Environment/SceneEnvironment.h>
#include <Oxygen/Scene/Environment/SkyAtmosphere.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/DirectionalLightResolver.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Vortex/Environment/Internal/AtmosphereLightState.h>
#include <Oxygen/Vortex/Environment/Internal/AtmosphereLightTranslation.h>
#include <Oxygen/Vortex/Environment/Types/AtmosphereLightModel.h>

namespace oxygen::vortex::environment::internal {

namespace {

  auto HashCombineU64(std::uint64_t seed, const std::uint64_t value)
    -> std::uint64_t
  {
    seed ^= value + 0x9e3779b97f4a7c15ULL + (seed << 6U) + (seed >> 2U);
    return seed;
  }

  auto FloatBits(const float value) -> std::uint32_t
  {
    return std::bit_cast<std::uint32_t>(value);
  }

  auto AssignLightToSlot(const scene::ResolvedDirectionalLightView& resolved,
    const std::uint32_t slot_index,
    const scene::environment::SkyAtmosphere* atmosphere,
    ResolvedAtmosphereLightState& state) -> void
  {
    state.atmosphere_lights[slot_index]
      = BuildAtmosphereLightModel(resolved, slot_index, atmosphere);
    state.source_nodes[slot_index] = resolved.NodeHandle();
  }

  auto HashResolvedState(const ResolvedAtmosphereLightState& state)
    -> std::uint64_t
  {
    auto seed = std::uint64_t { 0U };
    seed = HashCombineU64(seed, state.active_light_count);

    for (std::size_t index = 0; index < state.atmosphere_lights.size();
      ++index) {
      const auto& light = state.atmosphere_lights[index];
      seed = HashCombineU64(seed, static_cast<std::uint64_t>(light.enabled));
      seed = HashCombineU64(
        seed, static_cast<std::uint64_t>(light.use_per_pixel_transmittance));
      seed = HashCombineU64(seed, light.slot_index);
      seed = HashCombineU64(seed, FloatBits(light.direction_to_light_ws.x));
      seed = HashCombineU64(seed, FloatBits(light.direction_to_light_ws.y));
      seed = HashCombineU64(seed, FloatBits(light.direction_to_light_ws.z));
      seed = HashCombineU64(seed, FloatBits(light.angular_size_radians));
      seed = HashCombineU64(seed, FloatBits(light.illuminance_rgb_lux.x));
      seed = HashCombineU64(seed, FloatBits(light.illuminance_rgb_lux.y));
      seed = HashCombineU64(seed, FloatBits(light.illuminance_rgb_lux.z));
      seed
        = HashCombineU64(seed, FloatBits(light.transmittance_toward_sun_rgb.x));
      seed
        = HashCombineU64(seed, FloatBits(light.transmittance_toward_sun_rgb.y));
      seed
        = HashCombineU64(seed, FloatBits(light.transmittance_toward_sun_rgb.z));
      seed = HashCombineU64(seed, light.direct_light_authority_flags);
      seed = HashCombineU64(seed, FloatBits(light.disk_luminance_scale_rgb.x));
      seed = HashCombineU64(seed, FloatBits(light.disk_luminance_scale_rgb.y));
      seed = HashCombineU64(seed, FloatBits(light.disk_luminance_scale_rgb.z));

      seed = HashCombineU64(
        seed, static_cast<std::uint64_t>(state.source_nodes[index].Index()));
      seed = HashCombineU64(seed, state.source_nodes[index].Generation());
      seed = HashCombineU64(seed,
        static_cast<std::uint64_t>(state.source_nodes[index].GetSceneId()));
    }

    return seed;
  }
} // namespace

auto AtmosphereLightState::Update(const scene::Scene& scene_ref) -> bool
{
  const auto source = Source {
    .scene = scene_ref.GetLifetimeId(),
    .lights = scene_ref.GetLightRevision<scene::DirectionalLight>(),
    .atmosphere
    = scene_ref.GetEnvironmentRevision<scene::environment::SkyAtmosphere>(),
  };
  if (source_ == source) {
    return false;
  }
  source_ = source;

  auto next = ResolvedAtmosphereLightState {};
  const auto environment = scene_ref.GetEnvironment();
  const auto* const atmosphere = environment != nullptr
    ? environment->TryGetSystem<scene::environment::SkyAtmosphere>().get()
    : nullptr;
  const auto lights
    = scene_ref.GetDirectionalLightResolver().ResolveAtmosphereLights();
  static_assert(std::tuple_size_v<decltype(lights)>
    == environment::kAtmosphereLightSlotCount);
  for (std::uint32_t slot_index = 0U; slot_index < lights.size();
    ++slot_index) {
    if (const auto& light = lights.at(slot_index)) {
      AssignLightToSlot(*light, slot_index, atmosphere, next);
    }
  }
  next.active_light_count = 0U;
  for (const auto& light : next.atmosphere_lights) {
    next.active_light_count += light.enabled ? 1U : 0U;
  }

  next.authored_hash = HashResolvedState(next);
  if (next.authored_hash == state_.authored_hash) {
    return false;
  }

  next.revision = state_.revision + 1U;
  state_ = std::move(next);
  return true;
}

auto AtmosphereLightState::Reset() -> void
{
  source_.reset();
  state_ = ResolvedAtmosphereLightState {};
}

} // namespace oxygen::vortex::environment::internal
