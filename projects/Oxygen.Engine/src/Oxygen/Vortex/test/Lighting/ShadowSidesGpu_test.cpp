//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <d3d12.h>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Core/Types/ByteUnits.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/CommandRecording.h>
#include <Oxygen/Graphics/Common/Framebuffer.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/RenderContext.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/RendererCapability.h>
#include <Oxygen/Vortex/SceneRenderer/SceneTextures.h>
#include <Oxygen/Vortex/Shadows/Internal/ConventionalShadowTargetAllocator.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowRequest.h>
#include <Oxygen/Vortex/Shadows/Internal/SharedShadowMap.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowSidesPass.h>
#include <Oxygen/Vortex/Shadows/ShadowService.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowContentLease.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/test/Exposure/Fixtures/ExposureLightingFixture.h>
#include <Oxygen/Vortex/test/Exposure/Fixtures/ExposureTestGraphics.h>
#include <Oxygen/Vortex/test/Fixtures/RendererPublicationProbe.h>
#include <Oxygen/Vortex/test/Support/FirstSurface.h>

namespace oxygen::vortex::testing {
namespace {

  namespace map = oxygen::vortex::shadows::internal;
  using shadows::ShadowSidesPass;

  constexpr auto kPointLamps = 2U;
  constexpr auto kLamps = kPointLamps + 1U;

  class ShadowSidesGpuTest : public exposure::ExposureLightingGpuTest {
  protected:
    //! A lamp's map as the renderer uses it, and as it should be.
    struct Compared {
      ShadowContentLease used;
      std::shared_ptr<map::ShadowMapOwner> anew;
    };

    struct LayerRange {
      std::uint32_t first { 0U };
      std::uint32_t count { 0U };
    };

    [[nodiscard]] auto AdditionalCapabilities() const -> CapabilitySet override
    {
      return RendererCapabilityFamily::kShadowing;
    }

    //! Two point lamps and a spot lamp over a sheet, with crates between.
    auto SetUp() -> void override
    {
      ExposureLightingGpuTest::SetUp();
      constexpr auto kExtent = 64U;
      view.viewport.width = view.viewport.height = static_cast<float>(kExtent);
      ASSERT_TRUE(camera.GetCamera<scene::PerspectiveCamera>().SetViewport(
        view.viewport));
      framebuffer = Backend().CreateFramebuffer(
        graphics::FramebufferDesc {}.AddColorAttachment(
          CreateRegisteredTexture({
            .width = kExtent,
            .height = kExtent,
            .format = Format::kRGBA32Float,
            .is_render_target = true,
            .initial_state = graphics::ResourceStates::kCommon,
          })));
      const auto common = scene::CommonLightProperties {
        .casts_shadows = true,
        .shadow = { .resolution_hint = scene::ShadowResolutionHint::kLow },
      };
      for (auto index = 0U; index < kPointLamps; ++index) {
        auto& lamp = lamps.at(index);
        lamp = scene->CreateNode("Lamp " + std::to_string(index));
        ASSERT_TRUE(lamp.GetLight<scene::PointLight>().Attach(
          { .common = common, .range = 3.0F, .luminous_flux_lm = 1.0F }));
        ASSERT_TRUE(lamp.GetTransform().SetLocalPosition(
          { static_cast<float>(index) * 0.5F, 0.0F, 0.0F }));
      }
      auto& spot = lamps.back();
      spot = scene->CreateNode("Spot lamp");
      ASSERT_TRUE(spot.GetLight<scene::SpotLight>().Attach(
        { .common = common, .range = 3.0F, .luminous_flux_lm = 1.0F }));
      ASSERT_TRUE(spot.GetTransform().SetLocalRotation(
        glm::quat { 0.70710678F, 0.70710678F, 0, 0 }));

      // The sheet and the crates have different pipelines.
      SetSurface(data::MaterialDomain::kMasked);
      const auto paint = MakeEmissiveMaterial(0.0F);
      for (auto index = 0U; index < crates.size(); ++index) {
        auto& crate = crates.at(index);
        crate = scene->CreateNode("Crate " + std::to_string(index));
        crate.GetRenderable().SetGeometry(
          mesh_node.GetRenderable().GetGeometry());
        ASSERT_TRUE(crate.GetRenderable().SetMaterialOverride(
          FirstSurfaceOf(crate), paint));
        ASSERT_TRUE(crate.GetTransform().SetLocalScale({ 0.1F, 0.1F, 0.1F }));
        ASSERT_TRUE(crate.GetTransform().SetLocalPosition(
          { (static_cast<float>(index) * 0.1F) - 0.15F, 0.1F, -0.7F }));
      }
      expected_draws = 1U + static_cast<unsigned>(crates.size());
    }

    [[nodiscard]] auto Service() -> ShadowService&
    {
      return *RendererPublicationProbe::GetShadowService(
        *RendererPublicationProbe::GetSceneRenderer(*renderer_));
    }

    //! Draws the maps that the view reads once more, all sides of each with all
    //! casters, in rounds that have room for one lamp only.
    auto DrawAnew(const RenderContext& ctx, ShadowSidesPass& pass,
      map::ConventionalShadowTargetAllocator& allocator)
      -> std::vector<Compared>
    {
      const auto& scene_renderer
        = *RendererPublicationProbe::GetSceneRenderer(*renderer_);
      const auto& input
        = RendererPublicationProbe::ShadowViews(scene_renderer).front();
      const auto& lights
        = RendererPublicationProbe::LightSelection(scene_renderer).local_lights;
      auto result = std::vector<Compared> {};
      auto versions = std::vector<std::shared_ptr<map::ShadowMapVersion>> {};
      for (auto index = 0U; index < lights.size(); ++index) {
        const auto& light = lights.at(index);
        auto used
          = Service().RetainLocalContent(input.view_id, light.source_node);
        if (!used) {
          ADD_FAILURE() << "Lamp " << index << " has no map";
          continue;
        }
        auto request = map::LocalShadowRequest {};
        map::PrepareLocalShadowRequest(input, light,
          LightSelectionIndex { index },
          {
            .resolution = used.Texture()->GetDescriptor().width,
            .strength = 1.0F,
          },
          request);
        request.content.reusable = false;
        auto acquired = allocator.AcquireLocalMap(input.view_id, request);
        acquired.Commit();
        versions.push_back(acquired.owner->version);
        result.push_back(
          { .used = std::move(used), .anew = std::move(acquired.owner) });
      }
      pass.OnFrameStart(ctx.frame_sequence, ctx.frame_slot);
      const auto drawn = pass.Record(input, versions);
      EXPECT_TRUE(drawn.has_value());
      if (drawn) {
        EXPECT_EQ(drawn->caster_count, expected_draws);
        EXPECT_EQ(drawn->round_count, versions.size());
      }
      return result;
    }

    //! The depths of the layers, one after the other.
    auto ReadLayers(const graphics::Texture& texture, const LayerRange layers,
      const std::function<void(graphics::CommandRecorder&)>& attach)
      -> std::vector<float>
    {
      const auto& desc = texture.GetDescriptor();
      const auto row_pitch = ((std::uint64_t { desc.width } * sizeof(float))
                               + (D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1U))
        & ~std::uint64_t { D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1U };
      const auto layer_bytes = row_pitch * desc.height;
      const auto readback = CreateRegisteredBuffer({
        .size_bytes = layer_bytes * layers.count,
        .memory = graphics::BufferMemory::kReadBack,
      });
      auto recording = AcquireRecorder("Shadow map readback",
        graphics::QueueRole::kGraphics, graphics::SubmissionPolicy::kExplicit);
      attach(*recording);
      recording->BeginTrackingResourceState(
        *readback, graphics::ResourceStates::kCopyDest);
      recording->RequireResourceState(
        texture, graphics::ResourceStates::kCopySource);
      recording->FlushBarriers();
      for (auto layer = 0U; layer < layers.count; ++layer) {
        recording->CopyTextureToBuffer(*readback, texture,
          {
            .buffer_offset = OffsetBytes { layer * layer_bytes },
            .buffer_row_pitch = SizeBytes { row_pitch },
            .buffer_slice_pitch = SizeBytes { layer_bytes },
            .texture_slice = { .array_slice = layers.first + layer },
          });
      }
      recording->RequireResourceStateFinal(
        texture, graphics::ResourceStates::kShaderResource);
      CHECK_F(recording.SubmitWithReceipt().outcome
        == graphics::SubmissionOutcome::kSubmitted);
      WaitForQueueIdle();

      const auto rows = std::size_t { layers.count } * desc.height;
      auto depths = std::vector<float>(rows * desc.width);
      const auto bytes = std::span {
        static_cast<const std::byte*>(readback->Map()),
        static_cast<std::size_t>(layer_bytes * layers.count),
      };
      for (auto row = std::size_t { 0U }; row < rows; ++row) {
        const auto target
          = std::span { depths }.subspan(row * desc.width, desc.width);
        std::memcpy(target.data(), bytes.subspan(row * row_pitch).data(),
          target.size_bytes());
      }
      readback->UnMap();
      return depths;
    }

    auto ExpectSame(const Compared& lamp) -> void
    {
      auto& registry = Backend().GetResourceRegistry();
      const auto& version = lamp.anew->version;
      const auto& slot = *version->slot;
      const auto sides = slot.backing->cube ? kCubeLocalShadowFaceCount : 1U;
      const auto used = ReadLayers(*lamp.used.Texture(),
        { .first = lamp.used.FirstLayer(), .count = sides },
        [&](graphics::CommandRecorder& recorder) -> void {
          ASSERT_TRUE(lamp.used.AttachReadback(recorder, registry));
        });
      const auto anew = ReadLayers(*slot.backing->texture,
        { .first = slot.offset * sides, .count = sides },
        [&](graphics::CommandRecorder& recorder) -> void {
          map::AttachShadowUse(
            version, map::ShadowUseMode::kReadback, recorder, registry);
        });
      // The empty map has depth 0 everywhere.
      EXPECT_TRUE(std::ranges::any_of(
        anew, [](const float depth) -> bool { return depth > 0.0F; }));
      EXPECT_TRUE(std::ranges::equal(used, anew));
    }

    std::array<scene::SceneNode, kLamps> lamps;
    std::array<scene::SceneNode, 4> crates;
  };

  //! After each frame, whatever changed before it, the maps are those that one
  //! gets by drawing them from nothing.
  NOLINT_TEST_F(ShadowSidesGpuTest, MapsInUseAreAsIfDrawnAnew)
  {
    auto allocator = map::ConventionalShadowTargetAllocator(*renderer_);
    auto pass = ShadowSidesPass(*renderer_, 1U);
    auto resolutions = std::array<std::uint32_t, kLamps> {};
    auto drawn_sides = 0U;
    const auto render_and_compare = [&](const unsigned frames = 1U) -> void {
      auto compared = std::vector<Compared> {};
      probe->inspect
        = [&](const RenderContext& ctx, const SceneTextureExtractRef&,
            const unsigned draws) -> void {
        // The meshes of a new scene are there after some frames.
        if (draws != expected_draws || !compared.empty()) {
          return;
        }
        const auto& state = Service().GetLastRenderState();
        drawn_sides
          = (state.rendered_point_shadow_count * kCubeLocalShadowFaceCount)
          + state.rendered_spot_shadow_count;
        compared = DrawAnew(ctx, pass, allocator);
      };
      ASSERT_NO_FATAL_FAILURE(RenderSurface(false, 0.0F, frames));
      probe->inspect = {};
      ASSERT_EQ(compared.size(), kLamps);
      for (auto index = 0U; index < kLamps; ++index) {
        SCOPED_TRACE("lamp " + std::to_string(index));
        resolutions.at(index)
          = compared.at(index).used.Texture()->GetDescriptor().width;
        ExpectSame(compared.at(index));
      }
    };
    constexpr auto kAllSides = (kPointLamps * kCubeLocalShadowFaceCount) + 1U;

    {
      SCOPED_TRACE("the first picture");
      ASSERT_NO_FATAL_FAILURE(render_and_compare(3U));
      EXPECT_EQ(drawn_sides, kAllSides);
    }
    {
      SCOPED_TRACE("a lamp moves");
      ASSERT_TRUE(
        lamps.front().GetTransform().SetLocalPosition({ -0.3F, 0.2F, 0.1F }));
      ASSERT_NO_FATAL_FAILURE(render_and_compare());
      EXPECT_EQ(drawn_sides, kCubeLocalShadowFaceCount);
    }
    {
      SCOPED_TRACE("a crate moves, but the job is lost");
      ASSERT_TRUE(
        crates.front().GetTransform().SetLocalPosition({ 0.1F, 0.2F, -0.6F }));
      FailureBackend().fail_recorder_name = "ShadowService Sides";
      ASSERT_NO_FATAL_FAILURE(
        RenderSurface(false, 0.0F, 1U, ExpectedViewOutcome::kRejected));
      FailureBackend().fail_recorder_name.clear();
      ASSERT_NO_FATAL_FAILURE(render_and_compare());
      EXPECT_EQ(drawn_sides, kAllSides);
    }
    {
      SCOPED_TRACE("the camera goes away");
      const auto near_resolutions = resolutions;
      ASSERT_TRUE(camera.GetTransform().SetLocalPosition({ 0.0F, 0.0F, 6.0F }));
      ASSERT_NO_FATAL_FAILURE(render_and_compare());
      // Not all maps can get their new resolution in one frame.
      EXPECT_GT(drawn_sides, 0U);
      EXPECT_LT(drawn_sides, kAllSides);
      ASSERT_NO_FATAL_FAILURE(render_and_compare());
      for (auto index = 0U; index < kLamps; ++index) {
        EXPECT_LT(resolutions.at(index), near_resolutions.at(index));
      }
      ASSERT_NO_FATAL_FAILURE(render_and_compare());
      EXPECT_EQ(drawn_sides, 0U);
    }
  }

} // namespace
} // namespace oxygen::vortex::testing
