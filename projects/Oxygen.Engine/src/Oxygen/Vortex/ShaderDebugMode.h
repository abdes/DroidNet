//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <string_view>

namespace oxygen::vortex {

//! The debug views of the renderer. Values are stable, and the values of
//! removed modes stay unused. `ShaderDebugModeRegistry` describes each mode.
enum class ShaderDebugMode : std::uint8_t {
  kDisabled = 0,
  kLightCullingHeatMap = 1,
  kDepthSlice = 2,
  kClusterIndex = 3,
  kIblSpecular = 4,
  kIblRawSky = 5,
  kIblIrradiance = 6,
  kBaseColor = 7,
  kWorldNormals = 10,
  kRoughness = 11,
  kMetalness = 12,
  kIblFaceIndex = 13,
  kIblNoBrdfLut = 14,
  kIblOnly = 16,
  kDirectPlusIbl = 17,
  kDirectLighting = 18,
  kDirectLightGates = 19,
  kDirectBrdfCore = 20,
  kDirectionalShadowMask = 21,
  kSceneDepthRaw = 22,
  kSceneDepthLinear = 23,
  kMaskedAlphaCoverage = 25,
  kTextureCoordinates = 26,
  kTangentFrameCheck = 27,
};

constexpr auto to_string(const ShaderDebugMode mode) noexcept
  -> std::string_view
{
  switch (mode) {
    // clang-format off
      case ShaderDebugMode::kDisabled: return "Disabled";
      case ShaderDebugMode::kLightCullingHeatMap: return "LightCullingHeatMap";
      case ShaderDebugMode::kDepthSlice: return "DepthSlice";
      case ShaderDebugMode::kClusterIndex: return "ClusterIndex";
      case ShaderDebugMode::kIblSpecular: return "IblSpecular";
      case ShaderDebugMode::kIblRawSky: return "IblRawSky";
      case ShaderDebugMode::kIblIrradiance: return "IblIrradiance";
      case ShaderDebugMode::kBaseColor: return "BaseColor";
      case ShaderDebugMode::kWorldNormals: return "WorldNormals";
      case ShaderDebugMode::kRoughness: return "Roughness";
      case ShaderDebugMode::kMetalness: return "Metalness";
      case ShaderDebugMode::kIblFaceIndex: return "IblFaceIndex";
      case ShaderDebugMode::kIblNoBrdfLut: return "IblNoBrdfLut";
      case ShaderDebugMode::kIblOnly: return "IblOnly";
      case ShaderDebugMode::kDirectPlusIbl: return "DirectPlusIbl";
      case ShaderDebugMode::kDirectLighting: return "DirectLighting";
      case ShaderDebugMode::kDirectLightGates: return "DirectLightGates";
      case ShaderDebugMode::kDirectBrdfCore: return "DirectBrdfCore";
      case ShaderDebugMode::kDirectionalShadowMask: return "DirectionalShadowMask";
      case ShaderDebugMode::kSceneDepthRaw: return "SceneDepthRaw";
      case ShaderDebugMode::kSceneDepthLinear: return "SceneDepthLinear";
      case ShaderDebugMode::kMaskedAlphaCoverage: return "MaskedAlphaCoverage";
      case ShaderDebugMode::kTextureCoordinates: return "TextureCoordinates";
      case ShaderDebugMode::kTangentFrameCheck: return "TangentFrameCheck";
    // clang-format on
  }
  return "__Unknown__";
}

} // namespace oxygen::vortex
