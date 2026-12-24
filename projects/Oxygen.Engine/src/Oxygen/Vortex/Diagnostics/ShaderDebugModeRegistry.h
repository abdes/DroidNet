//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include <Oxygen/Vortex/Diagnostics/DiagnosticsTypes.h>
#include <Oxygen/Vortex/RenderMode.h>
#include <Oxygen/Vortex/RendererCapability.h>
#include <Oxygen/Vortex/ShaderDebugMode.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex {

enum class ShaderDebugModeFamily : std::uint8_t {
  kNone,
  kLightCulling,
  kIbl,
  kMaterial,
  kDirectLighting,
  kShadow,
  kSceneDepth,
  kMasked,
  kGeometry,
};

[[nodiscard]] constexpr auto to_string(
  const ShaderDebugModeFamily family) noexcept -> std::string_view
{
  switch (family) {
  case ShaderDebugModeFamily::kNone:
    return "none";
  case ShaderDebugModeFamily::kLightCulling:
    return "light-culling";
  case ShaderDebugModeFamily::kIbl:
    return "ibl";
  case ShaderDebugModeFamily::kMaterial:
    return "material";
  case ShaderDebugModeFamily::kDirectLighting:
    return "direct-lighting";
  case ShaderDebugModeFamily::kShadow:
    return "shadow";
  case ShaderDebugModeFamily::kSceneDepth:
    return "scene-depth";
  case ShaderDebugModeFamily::kMasked:
    return "masked";
  case ShaderDebugModeFamily::kGeometry:
    return "geometry";
  }
  return "__unknown__";
}

//! What the colors of a debug view mean.
enum class DebugViewContent : std::uint8_t {
  //! A value or a code: shown as it is, without exposure or tone mapping.
  kData,
  //! Light in scene units: shown with the exposure of the lit view.
  kLight,
};

//! The terms of the lighting that a view adds to its scene color.
struct LightingTerms {
  bool directional { false };
  bool local { false };
  bool sky { false };
};

struct ShaderDebugModeInfo {
  ShaderDebugMode mode { ShaderDebugMode::kDisabled };
  std::string_view canonical_name;
  std::string_view display_name;
  ShaderDebugModeFamily family { ShaderDebugModeFamily::kNone };
  std::string_view shader_define;
  DiagnosticsDebugPath path { DiagnosticsDebugPath::kNone };
  DebugViewContent content { DebugViewContent::kData };
  LightingTerms lighting {};
  CapabilitySet required_capabilities { RendererCapabilityFamily::kNone };
  bool requires_scene_color { false };
  bool requires_scene_depth { false };
  bool requires_gbuffer { false };
  bool requires_lighting_products { false };
  bool requires_shadow_products { false };
  bool supported { true };
  std::string_view unsupported_reason;
};

[[nodiscard]] OXGN_VRTX_API auto EnumerateShaderDebugModes() noexcept
  -> std::span<const ShaderDebugModeInfo>;

//! Null for a value that is no mode.
[[nodiscard]] OXGN_VRTX_API auto FindShaderDebugModeInfo(
  ShaderDebugMode mode) noexcept -> const ShaderDebugModeInfo*;

//! The entry of `mode`, which must be a mode.
[[nodiscard]] OXGN_VRTX_API auto GetShaderDebugModeInfo(ShaderDebugMode mode)
  -> const ShaderDebugModeInfo&;

[[nodiscard]] OXGN_VRTX_API auto FindShaderDebugModeInfo(
  std::string_view canonical_name) noexcept -> const ShaderDebugModeInfo*;

[[nodiscard]] OXGN_VRTX_API auto ResolveShaderDebugMode(
  std::string_view canonical_name) noexcept -> std::optional<ShaderDebugMode>;

//! Whether the view draws its geometry straight to scene color, with no
//! GBuffer, lighting, sky, fog or translucency.
[[nodiscard]] OXGN_VRTX_API auto DrawsGeometryView(
  ShaderDebugMode debug_mode, RenderMode render_mode) -> bool;

//! How a view is exposed.
enum class ViewExposureUse : std::uint8_t {
  //! Meters the scene and adapts, as authored.
  kScene,
  //! Keeps the gain of the lit view. The debug view is never metered, unless
  //! the view has no gain yet.
  kHeld,
  //! Gain one and no tone mapping; leaves the exposure of the view untouched.
  kUnit,
};

[[nodiscard]] OXGN_VRTX_API auto ResolveViewExposureUse(
  ShaderDebugMode debug_mode, RenderMode render_mode) -> ViewExposureUse;

} // namespace oxygen::vortex
