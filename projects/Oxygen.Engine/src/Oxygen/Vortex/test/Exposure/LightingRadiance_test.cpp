//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/PostProcess.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Data/ShaderReference.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Scene/Environment/EnvironmentInterfaces.h>
#include <Oxygen/Scene/Environment/SkyLight.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/SceneRenderer/DepthPrePassPolicy.h>
#include <Oxygen/Vortex/Types/Generated.ExposureContracts.h>
#include <Oxygen/Vortex/test/Exposure/Fixtures/ExposureGpuFixture.h>
#include <Oxygen/Vortex/test/Exposure/Fixtures/ExposureLightingFixture.h>
#include <Oxygen/Vortex/test/Fakes/AssetLoader.h>
#include <Oxygen/Vortex/test/Fixtures/TextureBinderPayloads.h>
#include <Oxygen/Vortex/test/Support/FirstSurface.h>

namespace oxygen::vortex::testing::exposure {

using graphics::ResourceStates;

namespace {
  using oxygen::vortex::testing::FirstSurfaceOf;

  struct RoughWhiteResponse {
    double direct;
    double diffuse_environment;
  };

  // Independent roughness=1, NoV=NoL=1 raster model-2 response. The directional
  // moments come from the certified reference, not a production lookup. The
  // reciprocal multi-scattering comparison is not the EX07 raster contract.
  auto EvaluateRoughWhiteResponse(const double f0) -> RoughWhiteResponse
  {
    constexpr double energy = 0.3068528194400547;
    constexpr double bias = 3.3614294725518486e-5;
    const double compensation = 1.0 + (f0 * ((1.0 / energy) - 1.0));
    const double transmission
      = 1.0 - (compensation * ((f0 * energy) + ((1.0 - f0) * bias)));
    return {
      .direct = ((0.25 * f0 * compensation) + transmission) / std::numbers::pi,
      .diffuse_environment = transmission,
    };
  }
} // namespace

NOLINT_TEST_F(
  ExposureLightingGpuTest, DirectLightRadiancePreservesSupportedRange)
{
  auto sun = scene->CreateNode("Directional");
  ASSERT_TRUE(sun.GetLight<scene::DirectionalLight>().Attach({
    .common = {
      .color_rgb = { .25F, .5F, 1.0F },
      .casts_shadows = false,
    },
    .atmosphere_light_slot = oxygen::scene::AtmosphereLightSlot::kPrimary,
  }));
  sun.GetTransform().SetLocalRotation(glm::quat {
    .70710678F,
    .70710678F,
    0,
    0,
  });
  auto point_node = scene->CreateNode("Point");
  ASSERT_TRUE(point_node.GetLight<scene::PointLight>().Attach({
    .common = {
      .color_rgb = { .25F, .5F, 1.0F },
      .casts_shadows = false,
    },
    .range = 100,
  }));
  auto spot_node = scene->CreateNode("Spot");
  ASSERT_TRUE(spot_node.GetLight<scene::SpotLight>().Attach({
    .common = {
      .color_rgb = { .25F, .5F, 1.0F },
      .casts_shadows = false,
    },
    .range = 100,
  }));
  spot_node.GetTransform().SetLocalRotation(glm::quat {
    .70710678F,
    .70710678F,
    0,
    0,
  });
  unsigned cases = 0;
  for (const bool forward : {
         false,
         true,
       }) {
    for (const auto domain : {
           data::MaterialDomain::kOpaque,
           data::MaterialDomain::kMasked,
           data::MaterialDomain::kAlphaBlended,
         }) {
      SetSurface(domain);
      const bool forward_shader
        = forward || domain == data::MaterialDomain::kAlphaBlended;
      const double coverage
        = domain == data::MaterialDomain::kAlphaBlended ? .5 : 1;
      const double pi = std::numbers::pi;
      const double brdf = EvaluateRoughWhiteResponse(0.04).direct;
      // The packed specular half-code interval is input uncertainty, separate
      // from the unchanged floating-point transport tolerance.
      const double brdf_error = forward_shader
        ? 0.0
        : std::max(
            std::abs(
              EvaluateRoughWhiteResponse(0.04 - (0.04 / 255.0)).direct - brdf),
            std::abs(
              EvaluateRoughWhiteResponse(0.04 + (0.04 / 255.0)).direct - brdf));
      for (unsigned kind = 0; kind < 3; ++kind) {
        auto directional_light = sun.GetLightAs<scene::DirectionalLight>();
        auto point_light = point_node.GetLightAs<scene::PointLight>();
        auto spot_light = spot_node.GetLightAs<scene::SpotLight>();
        if (!directional_light.has_value()) {
          FAIL() << "Expected directional_light to contain a value";
        }
        if (!point_light.has_value()) {
          FAIL() << "Expected point_light to contain a value";
        }
        if (!spot_light.has_value()) {
          FAIL() << "Expected spot_light to contain a value";
        }
        ASSERT_TRUE(
          sun.GetLight<scene::DirectionalLight>().SetAffectsWorld(kind == 0));
        ASSERT_TRUE(
          point_node.GetLight<scene::PointLight>().SetAffectsWorld(kind == 1));
        ASSERT_TRUE(
          spot_node.GetLight<scene::SpotLight>().SetAffectsWorld(kind == 2));
        directional_light = sun.GetLightAs<scene::DirectionalLight>();
        point_light = point_node.GetLightAs<scene::PointLight>();
        spot_light = spot_node.GetLightAs<scene::SpotLight>();
        if (!directional_light.has_value()) {
          FAIL() << "Expected directional_light to contain a value";
        }
        // The receiver is one metre from the local source, with 100 m range.
        // Integrate the authored cosine-domain cone independently of the
        // production squared-half-angle representation and resolve lm -> cd.
        double attenuation = std::pow(1 - 1e-8, 2);
        double solid_angle = 4 * pi;
        if (kind == 0) {
          attenuation = 1;
          solid_angle = 1;
        } else if (kind == 2) {
          const double inner_cos = std::cos(
            static_cast<double>(spot_light->get().GetInnerConeAngleRadians()));
          const double outer_cos = std::cos(
            static_cast<double>(spot_light->get().GetOuterConeAngleRadians()));
          solid_angle
            = 2 * pi * ((1 - inner_cos) + ((inner_cos - outer_cos) / 3));
        }
        const double coefficient = brdf * attenuation / solid_angle;
        for (const double radiance : {
               0.0,
               0x1p-24,
               .25,
               131072.0,
               0x1p32 * .999,
               0x1p35,
             }) {
          for (const float ev : {
                 -32.0F,
                 0.0F,
                 32.0F,
               }) {
            SCOPED_TRACE(forward);
            SCOPED_TRACE(static_cast<int>(domain));
            SCOPED_TRACE(kind);
            SCOPED_TRACE(radiance);
            SCOPED_TRACE(ev);
            const auto intensity = static_cast<float>(radiance / coefficient);
            ASSERT_TRUE(sun.GetLight<scene::DirectionalLight>().SetIntensityLux(
              intensity));
            ASSERT_TRUE(
              point_node.GetLight<scene::PointLight>().SetLuminousFluxLm(
                intensity));
            ASSERT_TRUE(
              spot_node.GetLight<scene::SpotLight>().SetLuminousFluxLm(
                intensity));
            ASSERT_NO_FATAL_FAILURE(RenderSurface(forward, ev));
            const auto pixels = ReadFloatTexture(*probe->color);
            ASSERT_EQ(pixels.size(), 1U);
            for (unsigned channel = 0; channel < 3; ++channel) {
              const double expected = intensity * coefficient * coverage
                * std::exp2(static_cast<double>(channel) - 2 - ev);
              EXPECT_NEAR(pixels.at(0).at(channel), expected,
                (std::abs(expected) * (2e-5 + (brdf_error / brdf))) + 0x1p-120);
            }
            EXPECT_FLOAT_EQ(pixels.at(0).at(3), static_cast<float>(coverage));
            const auto status = Read<ExposureCompletedStatus>(
              *probe->exposure->current_state->status_buffer,
              ResourceStates::kCopySource);
            if (radiance > 0x1p32) {
              EXPECT_EQ(status.flags & 18U, 18U);
              EXPECT_NE(status.first_failure_kind & 32U, 0U);
              EXPECT_EQ(status.first_failure_product,
                domain == data::MaterialDomain::kAlphaBlended || forward ? 4U
                                                                         : 2U);
            } else {
              EXPECT_EQ(status.flags & 16U, 0U);
            }
            ++cases;
          }
        }
      }
    }
  }
  RecordProperty("direct_light_endpoint_cases", cases);
}

NOLINT_TEST_F(ExposureLightingGpuTest,
  SourceFailureSurvivesPositiveLightingAndPreservesAutoHistory)
{
  auto carrier = scene->CreateNode("Carrier");
  auto carried = scene->CreateChildNode(carrier, "Cancellation control");
  ASSERT_HAS_VALUE(carried);
  auto& point_node = *carried;
  ASSERT_TRUE(point_node.GetLight<scene::PointLight>().Attach({
    .common = {
      .casts_shadows = false,
    },
    .range = 100,
    .luminous_flux_lm = 100,
  }));
  auto fill_node = scene->CreateNode("Positive fill");
  ASSERT_TRUE(fill_node.GetLight<scene::PointLight>().Attach({
    .common = {
      .casts_shadows = false,
    },
    .range = 100,
  }));
  settings.mode = engine::ExposureMode::kAuto;
  frame_delta_seconds = .1F;
  unsigned cases = 0;
  for (const bool prepass : {
         true,
         false,
       }) {
    for (const bool invalid_light : {
           false,
           true,
         }) {
      for (const bool forward : {
             false,
             true,
           }) {
        for (const auto domain : {
               data::MaterialDomain::kOpaque,
               data::MaterialDomain::kMasked,
               data::MaterialDomain::kAlphaBlended,
             }) {
          SCOPED_TRACE(forward);
          SCOPED_TRACE(static_cast<int>(domain));
          SCOPED_TRACE(invalid_light);
          SCOPED_TRACE(prepass);
          depth_mode = prepass ? DepthPrePassMode::kOpaqueAndMasked
                               : DepthPrePassMode::kDisabled;
          ASSERT_TRUE(
            carrier.GetTransform().SetLocalPosition(glm::vec3 { 0.0F }));
          ASSERT_TRUE(
            point_node.GetTransform().SetLocalPosition(glm::vec3 { 0.0F }));
          ASSERT_TRUE(
            point_node.GetLight<scene::PointLight>().SetLuminousFluxLm(
              invalid_light ? 0.0F : 100.0F));
          ASSERT_TRUE(fill_node.GetLight<scene::PointLight>().SetLuminousFluxLm(
            invalid_light ? 200.0F : 0.0F));
          SetSurface(domain, 1);
          ASSERT_NO_FATAL_FAILURE(RenderSurface(forward, 0));
          const auto before
            = Read<ExposureStateData>(*probe->exposure->current_state->buffer,
              ResourceStates::kShaderResource);
          auto status = Read<ExposureCompletedStatus>(
            *probe->exposure->current_state->status_buffer,
            ResourceStates::kCopySource);
          EXPECT_EQ(status.flags & 16U, 0U);
          EXPECT_EQ(before.flags & 12U, 12U);
          if (invalid_light) {
            const auto previous_exposure = probe->exposure;
            // The scene takes only finite places, but two of them can add up
            // to one that is not. The renderer refuses it.
            constexpr auto kFarthest
              = glm::vec3 { std::numeric_limits<float>::max() };
            ASSERT_TRUE(carrier.GetTransform().SetLocalPosition(kFarthest));
            ASSERT_TRUE(point_node.GetTransform().SetLocalPosition(kFarthest));
            ASSERT_NO_FATAL_FAILURE(
              RenderSurface(forward, 0, 1, ExpectedViewOutcome::kRejected));
            const auto retained = Read<ExposureStateData>(
              *previous_exposure->current_state->buffer,
              ResourceStates::kShaderResource);
            EXPECT_EQ(retained.displayed_scale, before.displayed_scale);
            EXPECT_EQ(retained.latent_scale, before.latent_scale);
            EXPECT_EQ(retained.flags, before.flags);
            ++cases;
            if (domain != data::MaterialDomain::kOpaque) {
              // Scene-light validation is independent of material visibility:
              // masked-out receivers cannot legitimize an invalid source.
              SetSurface(domain, 1.0F, true);
              ASSERT_NO_FATAL_FAILURE(
                RenderSurface(forward, 0, 1, ExpectedViewOutcome::kRejected));
              ++cases;
            }
            continue;
          }
          SetSurface(domain, -1);
          ASSERT_NO_FATAL_FAILURE(RenderSurface(forward, 0));
          const auto pixels = ReadFloatTexture(*probe->color);
          ASSERT_EQ(pixels.size(), 1U);
          for (unsigned c = 0; c < 3; ++c) {
            ASSERT_TRUE(std::isfinite(pixels.at(0).at(c)));
            EXPECT_GT(pixels.at(0).at(c), 0);
          }
          status = Read<ExposureCompletedStatus>(
            *probe->exposure->current_state->status_buffer,
            ResourceStates::kCopySource);
          EXPECT_EQ(status.flags & 18U, 18U);
          EXPECT_EQ(status.first_failure_kind & 32U, 32U);
          EXPECT_EQ(status.first_failure_product,
            forward || domain == data::MaterialDomain::kAlphaBlended ? 4U
              : invalid_light                                        ? 2U
                                                                     : 1U);
          const auto after
            = Read<ExposureStateData>(*probe->exposure->current_state->buffer,
              ResourceStates::kShaderResource);
          EXPECT_EQ(after.displayed_scale, before.displayed_scale);
          EXPECT_EQ(after.latent_scale, before.latent_scale);
          EXPECT_EQ(after.flags & 12U, 0U);
          EXPECT_EQ(after.flags & 32U, 32U);
          ++cases;
          if (domain != data::MaterialDomain::kOpaque) {
            SetSurface(domain, invalid_light ? 1.0F : -1.0F, true);
            ASSERT_NO_FATAL_FAILURE(RenderSurface(forward, 0));
            const auto empty = ReadFloatTexture(*probe->color);
            ASSERT_EQ(empty.size(), 1U);
            EXPECT_EQ(empty.at(0),
              (Pixel {
                0,
                0,
                0,
                0,
              }));
            status = Read<ExposureCompletedStatus>(
              *probe->exposure->current_state->status_buffer,
              ResourceStates::kCopySource);
            EXPECT_EQ(status.flags & 16U, 0U);
            ++cases;
          }
        }
      }
    }
  }
  RecordProperty("source_cancellation_and_rejection_cases", cases);
}

NOLINT_TEST_F(
  ExposureLightingGpuTest, EmissiveFailureRespectsFinishedDepthAndMaskHoles)
{
  auto blocker = scene->CreateNode("Foreground");
  blocker.GetRenderable().SetGeometry(mesh_node.GetRenderable().GetGeometry());
  blocker.GetTransform().SetLocalPosition({
    0,
    0,
    .25F,
  });
  expected_draws = 2;
  settings.mode = engine::ExposureMode::kAuto;
  const auto set_blocker = [&](data::MaterialDomain domain, float emission,
                             bool hole = false) -> void {
    const auto saved = mesh_node;
    mesh_node = blocker;
    SetSurface(domain, emission, hole);
    mesh_node = saved;
  };
  unsigned cases = 0;
  for (const bool prepass : {
         true,
         false,
       }) {
    for (const bool forward : {
           false,
           true,
         }) {
      for (const auto domain : {
             data::MaterialDomain::kOpaque,
             data::MaterialDomain::kMasked,
           }) {
        for (const bool negative_first : {
               true,
               false,
             }) {
          SCOPED_TRACE(prepass);
          SCOPED_TRACE(forward);
          SCOPED_TRACE(static_cast<int>(domain));
          SCOPED_TRACE(negative_first);
          depth_mode = prepass ? DepthPrePassMode::kOpaqueAndMasked
                               : DepthPrePassMode::kDisabled;
          mesh_node.GetTransform().SetLocalPosition({
            0,
            0,
            0,
          });
          SetSurface(domain, negative_first ? -1.0F : 1.0F);
          ASSERT_TRUE(blocker.GetRenderable().SetMaterialOverride(
            FirstSurfaceOf(blocker),
            mesh_node.GetRenderable().ResolveSubmeshMaterial(
              oxygen::data::LodIndex { 0 }, oxygen::data::SubmeshIndex { 0 })));
          ASSERT_NO_FATAL_FAILURE(RenderSurface(forward, 0));
          // Register one material first, then the other, to exercise each
          // actual material-sorted raster order; assert the resulting order.
          if (negative_first) {
            set_blocker(domain, 1);
          } else {
            SetSurface(domain, -1);
          }
          ASSERT_NO_FATAL_FAILURE(RenderSurface(forward, 0));
          ASSERT_EQ(probe->raster_depths.size(), 2U);
          if (probe->raster_depths.at(0) != (negative_first ? 0.0F : .25F)) {
            // Keep the image identical while reversing which scene node owns
            // each surface; verify the renderer's resulting raster order.
            const auto negative
              = mesh_node.GetRenderable().ResolveSubmeshMaterial(
                oxygen::data::LodIndex { 0 }, oxygen::data::SubmeshIndex { 0 });
            const auto positive
              = blocker.GetRenderable().ResolveSubmeshMaterial(
                oxygen::data::LodIndex { 0 }, oxygen::data::SubmeshIndex { 0 });
            ASSERT_TRUE(mesh_node.GetRenderable().SetMaterialOverride(
              FirstSurfaceOf(mesh_node), positive));
            ASSERT_TRUE(blocker.GetRenderable().SetMaterialOverride(
              FirstSurfaceOf(blocker), negative));
            mesh_node.GetTransform().SetLocalPosition({
              0,
              0,
              .25F,
            });
            blocker.GetTransform().SetLocalPosition({
              0,
              0,
              0,
            });
            std::swap(mesh_node, blocker);
            ASSERT_NO_FATAL_FAILURE(RenderSurface(forward, 0));
            ASSERT_EQ(probe->raster_depths.size(), 2U);
          }
          EXPECT_EQ(probe->early_depth_complete, prepass);
          EXPECT_EQ(probe->raster_depths.at(0), negative_first ? 0.0F : .25F);
          const auto pixels = ReadFloatTexture(*probe->color);
          ASSERT_EQ(pixels.size(), 1U);
          EXPECT_GT(pixels.at(0).at(0), 0);
          auto status = Read<ExposureCompletedStatus>(
            *probe->exposure->current_state->status_buffer,
            ResourceStates::kCopySource);
          EXPECT_EQ(status.flags & 16U, 0U);
          const auto meter
            = Read<ExposureStateData>(*probe->exposure->current_state->buffer,
              ResourceStates::kShaderResource);
          EXPECT_EQ(meter.flags & 12U, 12U);
          ++cases;
          mesh_node.GetTransform().SetLocalPosition({
            0,
            0,
            .5F,
          });
          ASSERT_NO_FATAL_FAILURE(RenderSurface(forward, 0));
          ASSERT_EQ(probe->raster_depths.size(), 2U);
          status = Read<ExposureCompletedStatus>(
            *probe->exposure->current_state->status_buffer,
            ResourceStates::kCopySource);
          EXPECT_EQ(status.flags & 18U, 18U);
          EXPECT_EQ(status.first_failure_kind & 32U, 32U);
          EXPECT_EQ(status.first_failure_product, forward ? 4U : 1U);
          ++cases;
          if (domain == data::MaterialDomain::kMasked) {
            mesh_node.GetTransform().SetLocalPosition({
              0,
              0,
              0,
            });
            set_blocker(domain, 1, true);
            ASSERT_NO_FATAL_FAILURE(RenderSurface(forward, 0));
            ASSERT_EQ(probe->raster_depths.size(), 2U);
            status = Read<ExposureCompletedStatus>(
              *probe->exposure->current_state->status_buffer,
              ResourceStates::kCopySource);
            EXPECT_EQ(status.flags & 18U, 18U);
            EXPECT_EQ(status.first_failure_product, forward ? 4U : 1U);
            ++cases;
          }
        }
      }
    }
  }
  RecordProperty("emissive_depth_visibility_cases", cases);
}

NOLINT_TEST_F(ExposureLightingGpuTest, StaticSkyDiffusePreservesSupportedRange)
{
  auto sky = scene->GetSkyLight();
  EXPECT_TRUE(sky.Attach({
    .source = scene::environment::SkyLightSource::kSpecifiedCubemap,
    .diffuse_intensity = 1,
    .specular_intensity = 0,
    .lower_hemisphere_is_solid_color = false,
  }));
  unsigned cases = 0;
  for (const Pixel source_color : {
         Pixel {
           .25F,
           .5F,
           1,
           1,
         },
         Pixel {
           0x1p-24F,
           .25F,
           0x1p30F,
           1,
         },
       }) {
    sky.SetCubemapResource(
      owned_asset_loader_->AddSyntheticTexture(vortex::testing::CubeShape(1U),
        [source_color](std::uint32_t /*layer*/, std::uint32_t /*x*/,
          std::uint32_t /*y*/) -> Pixel { return source_color; }));
    for (const bool forward : {
           false,
           true,
         }) {
      for (const auto domain : {
             data::MaterialDomain::kOpaque,
             data::MaterialDomain::kMasked,
             data::MaterialDomain::kAlphaBlended,
           }) {
        SetSurface(domain);
        const double coverage
          = domain == data::MaterialDomain::kAlphaBlended ? .5 : 1;
        for (const float multiplier : {
               0.0F,
               0x1p-24F,
               1.0F,
               0x1p32F * .999F,
               0x1p35F,
             }) {
          for (const float ev : {
                 -32.0F,
                 0.0F,
                 32.0F,
               }) {
            SCOPED_TRACE(source_color.at(2));
            SCOPED_TRACE(forward);
            SCOPED_TRACE(static_cast<int>(domain));
            SCOPED_TRACE(multiplier);
            SCOPED_TRACE(ev);
            sky.SetIntensityMul(multiplier);
            ASSERT_NO_FATAL_FAILURE(RenderSurface(forward, ev));
            const auto pixels = ReadFloatTexture(*probe->color);
            ASSERT_EQ(pixels.size(), 1U);
            // SH is irradiance/pi; indirect diffuse applies albedo once.
            const double diffuse_response = 1.0;
            const double input_error = 0.0;
            for (unsigned channel = 0; channel < 3; ++channel) {
              const double expected
                = static_cast<double>(source_color.at(channel)) * multiplier
                * coverage * diffuse_response
                * std::exp2(-static_cast<double>(ev));
              EXPECT_NEAR(pixels.at(0).at(channel), expected,
                (std::abs(expected) * (2e-5 + (input_error / diffuse_response)))
                  + 0x1p-120);
            }
            EXPECT_FLOAT_EQ(pixels.at(0).at(3), static_cast<float>(coverage));
            const auto status = Read<ExposureCompletedStatus>(
              *probe->exposure->current_state->status_buffer,
              ResourceStates::kCopySource);
            if (static_cast<double>(source_color.at(2)) * multiplier > 0x1p32) {
              EXPECT_EQ(status.flags & 18U, 18U);
              EXPECT_NE(status.first_failure_kind & 32U, 0U);
              EXPECT_EQ(status.first_failure_product,
                domain == data::MaterialDomain::kAlphaBlended || forward ? 4U
                                                                         : 3U);
            } else {
              EXPECT_EQ(status.flags & 16U, 0U);
            }
            ++cases;
          }
        }
      }
    }
  }
  RecordProperty("static_sky_endpoint_cases", cases);
}

NOLINT_TEST_F(ExposureLightingGpuTest,
  EnabledSkyLightsLitSurfacesButLeavesUnlitMaterialsUnchanged)
{
  auto sky = scene->GetSkyLight();
  EXPECT_TRUE(sky.Attach({ .lower_hemisphere_is_solid_color = false }));
  EXPECT_TRUE(scene->GetFog().Attach({
    .extinction_sigma_t_per_m = 0.01F,
    .height_falloff_per_m = 0.0F,
    .fog_inscattering_luminance = glm::vec3(1000.0F),
    .render_in_main_pass = false,
    .visible_in_real_time_sky_captures = true,
  }));
  const Pixel expected { 0.25F, 0.5F, 0.75F, 1.0F };
  for (const bool forward : { false, true }) {
    for (const bool unlit : { false, true }) {
      auto material = data::pak::render::MaterialAssetDesc {};
      material.flags = data::pak::render::kMaterialFlag_NoTextureSampling
        | data::pak::render::kMaterialFlag_DoubleSided
        | (unlit ? data::pak::render::kMaterialFlag_Unlit : 0U);
      for (unsigned c = 0U; c < 4U; ++c) {
        material.base_color[c] = expected[c];
      }
      material.roughness = data::Unorm16 { 1.0F };
      material.ambient_occlusion = data::Unorm16 { 1.0F };
      material.normal_scale = 1.0F;
      ASSERT_TRUE(
        mesh_node.GetRenderable().SetMaterialOverride(FirstSurfaceOf(mesh_node),
          std::make_shared<data::MaterialAsset>(
            data::AssetKey::FromVirtualPath("/test/IBL/Unlit-"
              + std::to_string(++material_sequence) + ".omat"),
            material, std::vector<data::ShaderReference> {})));
      Pixel baseline {};
      if (unlit) {
        sky.SetEnabled(false);
        ASSERT_NO_FATAL_FAILURE(RenderSurface(forward, 0.0F));
        baseline = ReadFloatTexture(*probe->color).at(0);
        sky.SetEnabled(true);
      }
      ASSERT_NO_FATAL_FAILURE(RenderSurface(forward, 0.0F));
      const auto pixel = ReadFloatTexture(*probe->color).at(0);
      for (unsigned c = 0U; c < 3U; ++c) {
        if (unlit) {
          EXPECT_NEAR(pixel[c], baseline[c], 1.0e-5F);
        } else {
          EXPECT_GT(pixel[c], expected[c] * 2.0F);
        }
      }
    }
  }
}

//! An unlit surface shows its base color and its emission, whatever light falls
//! on it, and in each of the ways to shade it.
NOLINT_TEST_F(
  ExposureLightingGpuTest, UnlitSurfaceShowsBaseColorAndEmissionInAnyLight)
{
  const Pixel base { 0.25F, 0.5F, 0.75F, 1.0F };
  constexpr auto kEmission = 0.5F;
  const auto set_unlit_surface
    = [&](const data::MaterialDomain domain) -> void {
    auto material = data::pak::render::MaterialAssetDesc {};
    material.material_domain = static_cast<std::uint8_t>(domain);
    material.flags = data::pak::render::kMaterialFlag_NoTextureSampling
      | data::pak::render::kMaterialFlag_DoubleSided
      | data::pak::render::kMaterialFlag_Unlit;
    if (domain == data::MaterialDomain::kMasked) {
      material.flags |= data::pak::render::kMaterialFlag_AlphaTest;
    }
    for (unsigned c = 0U; c < 4U; ++c) {
      material.base_color[c] = base[c];
    }
    for (auto& value : material.emissive_factor) {
      value = kEmission;
    }
    material.roughness = data::Unorm16 { 1.0F };
    material.ambient_occlusion = data::Unorm16 { 1.0F };
    material.normal_scale = 1.0F;
    ASSERT_TRUE(
      mesh_node.GetRenderable().SetMaterialOverride(FirstSurfaceOf(mesh_node),
        std::make_shared<data::MaterialAsset>(
          data::AssetKey::FromVirtualPath("/test/Lighting/Unlit-"
            + std::to_string(++material_sequence) + ".omat"),
          material, std::vector<data::ShaderReference> {})));
  };
  auto own_light = std::optional<float> {};
  const auto expect_own_light = [&](const char* light) -> void {
    for (const auto domain :
      { data::MaterialDomain::kOpaque, data::MaterialDomain::kMasked }) {
      for (const bool forward : { false, true }) {
        SCOPED_TRACE(::testing::Message()
          << light << " domain=" << static_cast<int>(domain)
          << " forward=" << forward);
        ASSERT_NO_FATAL_FAILURE(set_unlit_surface(domain));
        ASSERT_NO_FATAL_FAILURE(RenderSurface(forward, 0.0F));
        const auto pixel = ReadFloatTexture(*probe->color).at(0);
        for (unsigned c = 0U; c < 3U; ++c) {
          EXPECT_NEAR(pixel[c] / pixel[2],
            (base[c] + kEmission) / (base[2] + kEmission), 1.0e-4F);
        }
        if (!own_light) {
          own_light = pixel[2];
        }
        EXPECT_NEAR(pixel[2], *own_light, *own_light * 1.0e-4F);
      }
    }
  };
  expect_own_light("no light");
  auto lamp = scene->CreateNode("Lamp");
  ASSERT_TRUE(lamp.GetLight<scene::PointLight>().Attach({
    .range = 10.0F,
    .luminous_flux_lm = 1000.0F,
  }));
  expect_own_light("lamp");
  auto sun = scene->CreateNode("Sun");
  ASSERT_TRUE(sun.GetLight<scene::DirectionalLight>().Attach({
    .intensity_lux = 1000.0F,
  }));
  expect_own_light("lamp and sun");
}

} // namespace oxygen::vortex::testing::exposure
