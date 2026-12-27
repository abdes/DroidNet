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
#include <random>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <d3d12.h>
#include <glm/ext/quaternion_float.hpp>
#include <glm/ext/vector_float3.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Core/Types/ByteUnits.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Graphics/Common/AllocationBudget.h>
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
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/RenderContext.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/RendererCapability.h>
#include <Oxygen/Vortex/SceneRenderer/SceneTextures.h>
#include <Oxygen/Vortex/Shadows/Internal/ConventionalShadowTargetAllocator.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowProjection.h>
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

  constexpr auto kPointLights = 2U;
  constexpr auto kLights = kPointLights + 1U;

  class ShadowSidesGpuTest : public exposure::ExposureLightingGpuTest {
  protected:
    //! A light's map as the renderer uses it, and as it should be.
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

    //! Two point lights and a spot light over a sheet, with crates
    //! between.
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
      for (auto index = 0U; index < kPointLights; ++index) {
        auto& light = light_nodes.at(index);
        light = scene->CreateNode("Light " + std::to_string(index));
        ASSERT_TRUE(light.GetLight<scene::PointLight>().Attach(
          { .common = common, .range = 3.0F, .luminous_flux_lm = 1.0F }));
        ASSERT_TRUE(light.GetTransform().SetLocalPosition(
          { static_cast<float>(index) * 0.5F, 0.0F, 0.0F }));
      }
      auto& spot = light_nodes.back();
      spot = scene->CreateNode("Spot light");
      ASSERT_TRUE(spot.GetLight<scene::SpotLight>().Attach(
        { .common = common, .range = 3.0F, .luminous_flux_lm = 1.0F }));
      ASSERT_TRUE(spot.GetTransform().SetLocalRotation(
        glm::quat { 0.70710678F, 0.70710678F, 0, 0 }));

      // The sheet and the crates have different pipelines.
      SetSurface(data::MaterialDomain::kMasked);
      paint = MakeEmissiveMaterial(0.0F);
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
      anew_maps
        = std::make_unique<map::ConventionalShadowTargetAllocator>(*renderer_);
      anew_pass = std::make_unique<ShadowSidesPass>(*renderer_, 1U);
    }

    [[nodiscard]] auto Service() -> ShadowService&
    {
      return *RendererPublicationProbe::GetShadowService(
        *RendererPublicationProbe::GetSceneRenderer(*renderer_));
    }

    //! Draws the maps that the view reads once more, all sides of each with all
    //! casters, in rounds that have room for one light only.
    auto DrawAnew(const RenderContext& ctx, ShadowSidesPass& pass,
      map::ConventionalShadowTargetAllocator& allocator)
      -> std::vector<Compared>
    {
      const auto& scene_renderer
        = *RendererPublicationProbe::GetSceneRenderer(*renderer_);
      const auto& input
        = RendererPublicationProbe::ShadowViews(scene_renderer).front();
      const auto lights
        = RendererPublicationProbe::GetLocalLights(scene_renderer);
      auto result = std::vector<Compared> {};
      auto work = std::vector<shadows::ShadowMapWork> {};
      for (const auto index : lights.active) {
        const auto& light = lights.At(index);
        auto used
          = Service().RetainLocalContent(input.view_id, light.source_node);
        if (!used) {
          ADD_FAILURE() << "Light " << index.get() << " has no map";
          continue;
        }
        auto acquired
          = allocator.AcquireLocalMap(map::DescribeShadowDepth(light,
                                        used.Texture()->GetDescriptor().width),
            {});
        work.push_back({
          .map = acquired.Version(),
          .outdated = map::AllSides(acquired.Version()->depth.is_cube),
        });
        result.push_back(
          { .used = std::move(used), .anew = acquired.Commit() });
      }
      pass.OnFrameStart(ctx.frame_sequence, ctx.frame_slot);
      const auto job = pass.Record(input, work);
      EXPECT_TRUE(job.has_value());
      if (job) {
        EXPECT_EQ(job->caster_count, expected_draws);
        EXPECT_EQ(job->round_count, work.size());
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

    auto ExpectSame(const Compared& light) -> void
    {
      auto& registry = Backend().GetResourceRegistry();
      const auto& version = light.anew->version;
      const auto& slot = *version->slot;
      const auto sides = slot.backing->cube ? kCubeLocalShadowFaceCount : 1U;
      const auto used = ReadLayers(*light.used.Texture(),
        { .first = light.used.FirstLayer(), .count = sides },
        [&](graphics::CommandRecorder& recorder) -> void {
          ASSERT_TRUE(light.used.AttachReadback(recorder, registry));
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

    //! Renders, and compares the maps that the view read with maps that are
    //! drawn anew.
    auto RenderAndCompare(const unsigned frames = 1U) -> void
    {
      auto compared = std::vector<Compared> {};
      probe->inspect
        = [&](const RenderContext& ctx, const SceneTextureExtractRef&,
            const unsigned draws) -> void {
        // The meshes of a new scene are there after some frames.
        if (draws != expected_draws || !compared.empty()) {
          return;
        }
        drawn = Service().GetLastRenderState();
        compared = DrawAnew(ctx, *anew_pass, *anew_maps);
      };
      ASSERT_NO_FATAL_FAILURE(RenderSurface(false, 0.0F, frames));
      probe->inspect = {};
      ASSERT_EQ(compared.size(), kLights);
      for (auto index = 0U; index < kLights; ++index) {
        SCOPED_TRACE("light " + std::to_string(index));
        resolutions.at(index)
          = compared.at(index).used.Texture()->GetDescriptor().width;
        ExpectSame(compared.at(index));
      }
    }

    //! Something happens to a crate or a light, as in a game.
    auto EditAtRandom(std::mt19937& random) -> void
    {
      const auto pick = [&](const std::size_t count) -> std::size_t {
        return random() % count;
      };
      const auto along = [&] -> float {
        return (static_cast<float>(pick(200U)) * 0.01F) - 1.0F;
      };
      auto& crate = crates.at(pick(crates.size()));
      switch (pick(8U)) {
      case 0U: {
        // Another one falls where it was, and has never moved.
        const auto geometry = crate.GetRenderable().GetGeometry();
        ASSERT_TRUE(scene->DestroyNode(crate));
        crate = scene->CreateNode("Another crate");
        crate.GetRenderable().SetGeometry(geometry);
        ASSERT_TRUE(crate.GetRenderable().SetMaterialOverride(
          FirstSurfaceOf(crate), paint));
        ASSERT_TRUE(crate.GetTransform().SetLocalScale({ 0.1F, 0.1F, 0.1F }));
        ASSERT_TRUE(
          crate.GetTransform().SetLocalPosition({ along(), along(), along() }));
        break;
      }
      case 1U:
        ASSERT_TRUE(crate.GetFlags().SetLocalValue(
          scene::SceneNodeFlags::kCastsShadows, pick(2U) == 0U));
        break;
      case 2U:
        ASSERT_TRUE(light_nodes.at(pick(kLights))
            .GetTransform()
            .SetLocalPosition({ along() * 0.5F, along() * 0.5F, 0.0F }));
        break;
      default:
        ASSERT_TRUE(
          crate.GetTransform().SetLocalPosition({ along(), along(), along() }));
        break;
      }
    }

    auto TearDown() -> void override
    {
      anew_pass.reset();
      anew_maps.reset();
      ExposureLightingGpuTest::TearDown();
    }

    static constexpr auto kAllSides
      = (kPointLights * kCubeLocalShadowFaceCount) + 1U;

    std::array<scene::SceneNode, kLights> light_nodes;
    std::array<scene::SceneNode, 4> crates;
    std::shared_ptr<const data::MaterialAsset> paint; //!< Of the crates.
    std::unique_ptr<map::ConventionalShadowTargetAllocator> anew_maps;
    std::unique_ptr<ShadowSidesPass> anew_pass;
    //! What the last picture needed.
    ShadowService::RenderState drawn;
    std::array<std::uint32_t, kLights> resolutions {};
  };

  //! After each frame, whatever changed before it, the maps are those that one
  //! gets by drawing them from nothing.
  NOLINT_TEST_F(ShadowSidesGpuTest, MapsInUseAreAsIfDrawnAnew)
  {
    {
      SCOPED_TRACE("the first picture");
      ASSERT_NO_FATAL_FAILURE(RenderAndCompare(3U));
      EXPECT_EQ(drawn.local_side_count, kAllSides);
    }
    {
      SCOPED_TRACE("a light moves");
      ASSERT_TRUE(light_nodes.front().GetTransform().SetLocalPosition(
        { -0.3F, 0.2F, 0.1F }));
      ASSERT_NO_FATAL_FAILURE(RenderAndCompare());
      EXPECT_EQ(drawn.local_side_count, kCubeLocalShadowFaceCount);
    }
    {
      SCOPED_TRACE("a crate moves, but the job is lost");
      ASSERT_TRUE(
        crates.front().GetTransform().SetLocalPosition({ 0.1F, 0.2F, -0.6F }));
      FailureBackend().fail_recorder_name = "ShadowService Sides";
      ASSERT_NO_FATAL_FAILURE(
        RenderSurface(false, 0.0F, 1U, ExpectedViewOutcome::kRejected));
      FailureBackend().fail_recorder_name.clear();
      ASSERT_NO_FATAL_FAILURE(RenderAndCompare());
      EXPECT_GT(drawn.copied_local_side_count, 0U);
      EXPECT_LT(drawn.local_side_count, kAllSides);
    }
    {
      SCOPED_TRACE("the camera goes away");
      const auto near_resolutions = resolutions;
      ASSERT_TRUE(camera.GetTransform().SetLocalPosition({ 0.0F, 0.0F, 6.0F }));
      ASSERT_NO_FATAL_FAILURE(RenderAndCompare());
      // Not all maps can get their new resolution in one frame.
      EXPECT_GT(drawn.local_side_count, 0U);
      EXPECT_LT(drawn.local_side_count, kAllSides);
      ASSERT_NO_FATAL_FAILURE(RenderAndCompare());
      for (auto index = 0U; index < kLights; ++index) {
        EXPECT_LT(resolutions.at(index), near_resolutions.at(index));
      }
      ASSERT_NO_FATAL_FAILURE(RenderAndCompare());
      EXPECT_EQ(drawn.local_side_count, 0U);
    }
  }

  //! Whatever happens in a level, and however often.
  class ShadowSidesRandomGpuTest : public ShadowSidesGpuTest {
  protected:
    //! \return How many sides were copied from still maps.
    auto PlayAtRandom(const std::uint32_t seeds) -> std::uint32_t
    {
      constexpr auto kFrames = 60U;
      constexpr auto kMostEdits = 6U;
      auto copied = 0U;
      for (auto seed = 0U; seed < seeds; ++seed) {
        SCOPED_TRACE("seed " + std::to_string(seed));
        // The same in each run.
        // NOLINTNEXTLINE(bugprone-random-generator-seed)
        auto random = std::mt19937 { seed };
        for (auto frame_index = 0U; frame_index < kFrames; ++frame_index) {
          SCOPED_TRACE("frame " + std::to_string(frame_index));
          for (auto edits = random() % kMostEdits; edits > 0U; --edits) {
            EditAtRandom(random);
          }
          RenderAndCompare();
          if (HasFailure()) {
            return copied;
          }
          copied += drawn.copied_local_side_count;
        }
      }
      return copied;
    }
  };

  NOLINT_TEST_F(ShadowSidesRandomGpuTest, MapsAreAsIfDrawnAnewAfterAnyEdits)
  {
    ASSERT_NO_FATAL_FAILURE(RenderAndCompare(3U));
    EXPECT_GT(PlayAtRandom(16U), 0U);
  }

  //! There is only room for the maps that the view reads.
  NOLINT_TEST_F(ShadowSidesRandomGpuTest, MapsAreTheSameWithoutRoomForStillMaps)
  {
    ASSERT_NO_FATAL_FAILURE(RenderAndCompare(3U));
    // An eighth has to stay free after a still map was made.
    const auto allocated
      = renderer_->GetLightingAllocationBudget()->Snapshot().allocated.get();
    constexpr auto kBytesPerMebibyte = 1024ULL * 1024ULL;
    ASSERT_EQ(fixture_console
                .Execute("vtx.lighting.memory_limit_mib "
                  + std::to_string(allocated * 8U / 7U / kBytesPerMebibyte))
                .status,
      commands::ExecutionStatus::kOk);
    EXPECT_EQ(PlayAtRandom(4U), 0U);
  }

} // namespace
} // namespace oxygen::vortex::testing
