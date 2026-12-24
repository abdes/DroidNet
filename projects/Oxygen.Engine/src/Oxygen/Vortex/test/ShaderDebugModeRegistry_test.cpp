//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <set>
#include <string>
#include <string_view>

#include <Oxygen/Graphics/Direct3D12/Shaders/EngineShaderCatalog.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Diagnostics/DiagnosticsTypes.h>
#include <Oxygen/Vortex/Diagnostics/ShaderDebugModeRegistry.h>
#include <Oxygen/Vortex/RenderMode.h>
#include <Oxygen/Vortex/ShaderDebugMode.h>

namespace {

using oxygen::vortex::DebugViewContent;
using oxygen::vortex::DiagnosticsDebugPath;
using oxygen::vortex::DrawsGeometryView;
using oxygen::vortex::EnumerateShaderDebugModes;
using oxygen::vortex::FindShaderDebugModeInfo;
using oxygen::vortex::GetShaderDebugModeInfo;
using oxygen::vortex::RenderMode;
using oxygen::vortex::ResolveShaderDebugMode;
using oxygen::vortex::ResolveViewExposureUse;
using oxygen::vortex::ShaderDebugMode;
using oxygen::vortex::ShaderDebugModeFamily;
using oxygen::vortex::ViewExposureUse;

namespace d3d12 = oxygen::graphics::d3d12;

constexpr auto kAllShaderDebugModes = std::array {
  ShaderDebugMode::kDisabled,
  ShaderDebugMode::kLightCullingHeatMap,
  ShaderDebugMode::kDepthSlice,
  ShaderDebugMode::kClusterIndex,
  ShaderDebugMode::kIblSpecular,
  ShaderDebugMode::kIblRawSky,
  ShaderDebugMode::kIblIrradiance,
  ShaderDebugMode::kBaseColor,
  ShaderDebugMode::kWorldNormals,
  ShaderDebugMode::kRoughness,
  ShaderDebugMode::kMetalness,
  ShaderDebugMode::kIblFaceIndex,
  ShaderDebugMode::kIblNoBrdfLut,
  ShaderDebugMode::kIblOnly,
  ShaderDebugMode::kDirectPlusIbl,
  ShaderDebugMode::kDirectLighting,
  ShaderDebugMode::kDirectLightGates,
  ShaderDebugMode::kDirectBrdfCore,
  ShaderDebugMode::kDirectionalShadowMask,
  ShaderDebugMode::kSceneDepthRaw,
  ShaderDebugMode::kSceneDepthLinear,
  ShaderDebugMode::kMaskedAlphaCoverage,
  ShaderDebugMode::kTextureCoordinates,
  ShaderDebugMode::kTangentFrameCheck,
};

[[nodiscard]] auto CatalogContainsDefine(std::string_view define) -> bool
{
  for (const auto& shader : d3d12::kEngineShaders) {
    for (std::size_t i = 0; i < shader.define_count; ++i) {
      if (shader.defines.at(i) == define) {
        return true;
      }
    }
  }
  return false;
}

struct ShaderSelection {
  std::string_view define;
  std::string_view path;
};

[[nodiscard]] auto CatalogContainsDefineForPath(const ShaderSelection selection)
  -> bool
{
  for (const auto& shader : d3d12::kEngineShaders) {
    if (shader.path != selection.path) {
      continue;
    }
    for (std::size_t i = 0; i < shader.define_count; ++i) {
      if (shader.defines.at(i) == selection.define) {
        return true;
      }
    }
  }
  return false;
}

NOLINT_TEST(ShaderDebugModeRegistryTest, HasOneEntryForEveryEnumValue)
{
  const auto entries = EnumerateShaderDebugModes();
  EXPECT_EQ(entries.size(), kAllShaderDebugModes.size());

  for (const auto mode : kAllShaderDebugModes) {
    const auto* info = FindShaderDebugModeInfo(mode);
    ASSERT_NE(info, nullptr) << static_cast<int>(mode);
    EXPECT_EQ(info->mode, mode);
    EXPECT_FALSE(info->canonical_name.empty());
    EXPECT_FALSE(info->display_name.empty());
  }
}

NOLINT_TEST(ShaderDebugModeRegistryTest, CanonicalNamesAreUniqueAndResolvable)
{
  auto names = std::set<std::string> {};
  for (const auto& info : EnumerateShaderDebugModes()) {
    EXPECT_TRUE(names.insert(std::string(info.canonical_name)).second)
      << info.canonical_name;

    const auto resolved = ResolveShaderDebugMode(info.canonical_name);
    ASSERT_HAS_VALUE(resolved) << info.canonical_name;
    EXPECT_EQ(*resolved, info.mode);
    EXPECT_EQ(FindShaderDebugModeInfo(info.canonical_name), &info);
  }

  EXPECT_FALSE(ResolveShaderDebugMode("not-a-debug-mode").has_value());
}

NOLINT_TEST(ShaderDebugModeRegistryTest, SupportedShaderDefinesExistInCatalog)
{
  for (const auto& info : EnumerateShaderDebugModes()) {
    if (!info.supported || info.shader_define.empty()) {
      continue;
    }

    EXPECT_TRUE(CatalogContainsDefine(info.shader_define))
      << info.canonical_name << " define=" << info.shader_define;
  }
}

NOLINT_TEST(ShaderDebugModeRegistryTest, DebugPathMatchesCatalogShaderFamily)
{
  for (const auto& info : EnumerateShaderDebugModes()) {
    if (!info.supported || info.shader_define.empty()) {
      continue;
    }

    switch (info.path) {
    case DiagnosticsDebugPath::kDeferredFullscreen:
      EXPECT_TRUE(CatalogContainsDefineForPath({
        .define = info.shader_define,
        .path = "Vortex/Stages/BasePass/BasePassDebugView.hlsl",
      }))
        << info.canonical_name << " define=" << info.shader_define;
      break;
    case DiagnosticsDebugPath::kNone:
    case DiagnosticsDebugPath::kExternalToolOnly:
      ADD_FAILURE() << info.canonical_name
                    << " has a shader define but no catalog-backed debug path";
      break;
    case DiagnosticsDebugPath::kGeometryView:
      EXPECT_TRUE(CatalogContainsDefineForPath({
        .define = info.shader_define,
        .path = "Vortex/Stages/BasePass/BasePassGeometryView.hlsl",
      }))
        << info.canonical_name << " define=" << info.shader_define;
      break;
    case DiagnosticsDebugPath::kServicePass:
      EXPECT_TRUE(CatalogContainsDefineForPath({
        .define = info.shader_define,
        .path = "Vortex/Services/Lighting/DeferredLightDirectional.hlsl",
      }))
        << info.canonical_name << " define=" << info.shader_define;
      break;
    }
  }
}

NOLINT_TEST(ShaderDebugModeRegistryTest, CanonicalToolNamesStayStable)
{
  const auto expect_name
    = [](const ShaderDebugMode mode, const std::string_view expected) -> void {
    const auto* info = FindShaderDebugModeInfo(mode);
    ASSERT_NE(info, nullptr);
    EXPECT_EQ(info->canonical_name, expected);
  };
  expect_name(
    ShaderDebugMode::kDirectionalShadowMask, "directional-shadow-mask");
  expect_name(ShaderDebugMode::kSceneDepthLinear, "scene-depth-linear");
  expect_name(ShaderDebugMode::kBaseColor, "base-color");
}

//! A supported mode has a pass that draws it, and that pass knows it.
NOLINT_TEST(ShaderDebugModeRegistryTest, EverySupportedModeIsDrawn)
{
  for (const auto& info : EnumerateShaderDebugModes()) {
    if (info.mode == ShaderDebugMode::kDisabled || !info.supported) {
      continue;
    }
    SCOPED_TRACE(info.canonical_name);
    const auto adds_light
      = info.lighting.directional || info.lighting.local || info.lighting.sky;
    switch (info.path) {
    case DiagnosticsDebugPath::kDeferredFullscreen:
    case DiagnosticsDebugPath::kGeometryView:
      EXPECT_FALSE(info.shader_define.empty());
      EXPECT_FALSE(adds_light);
      break;
    case DiagnosticsDebugPath::kServicePass:
      EXPECT_TRUE(adds_light);
      break;
    case DiagnosticsDebugPath::kNone:
    case DiagnosticsDebugPath::kExternalToolOnly:
      ADD_FAILURE() << "supported, but nothing draws it";
      break;
    }
  }
}

NOLINT_TEST(ShaderDebugModeRegistryTest, LightingModesNameTheirTerms)
{
  const auto terms = [](const ShaderDebugMode mode) -> std::array<bool, 3> {
    const auto& lighting = GetShaderDebugModeInfo(mode).lighting;
    return { lighting.directional, lighting.local, lighting.sky };
  };
  using Terms = std::array<bool, 3>;
  EXPECT_EQ(terms(ShaderDebugMode::kDisabled), (Terms { true, true, true }));
  EXPECT_EQ(
    terms(ShaderDebugMode::kDirectLighting), (Terms { true, true, false }));
  EXPECT_EQ(terms(ShaderDebugMode::kIblOnly), (Terms { false, false, true }));
  EXPECT_EQ(
    terms(ShaderDebugMode::kDirectPlusIbl), (Terms { true, true, true }));
  EXPECT_EQ(
    terms(ShaderDebugMode::kDirectBrdfCore), (Terms { true, false, false }));
}

NOLINT_TEST(ShaderDebugModeRegistryTest, OnlyLightIsExposed)
{
  for (const auto& info : EnumerateShaderDebugModes()) {
    SCOPED_TRACE(info.canonical_name);
    const auto solid = ResolveViewExposureUse(info.mode, RenderMode::kSolid);
    if (info.mode == ShaderDebugMode::kDisabled) {
      EXPECT_EQ(solid, ViewExposureUse::kScene);
    } else {
      EXPECT_EQ(solid,
        info.content == DebugViewContent::kLight ? ViewExposureUse::kHeld
                                                 : ViewExposureUse::kUnit);
    }
    // Wires are no light, whatever the mode.
    EXPECT_EQ(ResolveViewExposureUse(info.mode, RenderMode::kWireframe),
      ViewExposureUse::kUnit);
  }
  EXPECT_EQ(ResolveViewExposureUse(
              ShaderDebugMode::kDisabled, RenderMode::kOverlayWireframe),
    ViewExposureUse::kScene);
  for (const auto mode : {
         ShaderDebugMode::kDirectLighting,
         ShaderDebugMode::kIblOnly,
         ShaderDebugMode::kDirectPlusIbl,
         ShaderDebugMode::kIblRawSky,
         ShaderDebugMode::kIblIrradiance,
         ShaderDebugMode::kIblNoBrdfLut,
         ShaderDebugMode::kIblSpecular,
       }) {
    EXPECT_EQ(GetShaderDebugModeInfo(mode).content, DebugViewContent::kLight)
      << to_string(mode);
  }
}

NOLINT_TEST(ShaderDebugModeRegistryTest, WireframeAndGeometryModesDrawGeometry)
{
  EXPECT_TRUE(
    DrawsGeometryView(ShaderDebugMode::kDisabled, RenderMode::kWireframe));
  EXPECT_TRUE(DrawsGeometryView(
    ShaderDebugMode::kTextureCoordinates, RenderMode::kSolid));
  EXPECT_FALSE(
    DrawsGeometryView(ShaderDebugMode::kDisabled, RenderMode::kSolid));
  EXPECT_FALSE(DrawsGeometryView(
    ShaderDebugMode::kBaseColor, RenderMode::kOverlayWireframe));
}

NOLINT_TEST(ShaderDebugModeRegistryTest, FamilyStringsAreStableForUiGroups)
{
  EXPECT_EQ(oxygen::vortex::to_string(ShaderDebugModeFamily::kLightCulling),
    "light-culling");
  EXPECT_EQ(oxygen::vortex::to_string(ShaderDebugModeFamily::kDirectLighting),
    "direct-lighting");
  EXPECT_EQ(oxygen::vortex::to_string(ShaderDebugModeFamily::kSceneDepth),
    "scene-depth");
  EXPECT_EQ(
    oxygen::vortex::to_string(ShaderDebugModeFamily::kGeometry), "geometry");
}

} // namespace
