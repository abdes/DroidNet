//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/scalar_constants.hpp>
#include <glm/geometric.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Config/RendererConfig.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Core/Bindless/Generated.RootSignature.D3D12.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/ByteUnits.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewHelpers.h>
#include <Oxygen/Graphics/Common/CommandRecording.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Graphics/Common/ResourceRegistry.h>
#include <Oxygen/Graphics/Common/Submission.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TestPathFinder.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/RendererCapability.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/Shadows/Internal/CascadeShadowSetup.h>
#include <Oxygen/Vortex/Shadows/Internal/ConventionalShadowTargetAllocator.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowProjection.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowQuality.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowEligibility.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowReferenceBuilder.h>
#include <Oxygen/Vortex/Shadows/Internal/SharedShadowMap.h>
#include <Oxygen/Vortex/Shadows/Passes/ContactShadowCasterDepthPass.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowDepthPass.h>
#include <Oxygen/Vortex/Shadows/ShadowService.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Shadows/Types/LocalShadowSettings.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowFrameData.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowReceiverView.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowUseError.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightFlags.h>
#include <Oxygen/Vortex/Types/LightingFrameBindings.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fixtures/CasterScene.h>
#include <Oxygen/Vortex/test/Fixtures/MeshRasterStateTest.h>
#include <Oxygen/Vortex/test/Fixtures/TestLights.h>

namespace oxygen::vortex::internal {
auto RendererTagFactory::Get() noexcept -> RendererTag
{
  return RendererTag {};
}
} // namespace oxygen::vortex::internal

namespace {

using oxygen::Graphics;
using oxygen::kInvalidShaderVisibleIndex;
using oxygen::RendererConfig;
using oxygen::vortex::CubeLocalShadowRecord;
using oxygen::vortex::DrawRun;
using oxygen::vortex::FrameDirectionalCsmSplitMode;
using oxygen::vortex::FrameDirectionalLightSelection;
using oxygen::vortex::FrameLightSelection;
using oxygen::vortex::kDirectionalLightShadowFlagCastsShadows;
using oxygen::vortex::kInvalidShadowRecordIndex;
using oxygen::vortex::kLocalLightFlagCastsShadows;
using oxygen::vortex::kShadowCoverageNoInfluence;
using oxygen::vortex::kShadowCoverageNoRequest;
using oxygen::vortex::LightingPreparationError;
using oxygen::vortex::LightSelectionIndex;
using oxygen::vortex::LocalLight;
using oxygen::vortex::LocalLightIndex;
using oxygen::vortex::LocalLightKind;
using oxygen::vortex::PassMask;
using oxygen::vortex::Renderer;
using oxygen::vortex::RendererCapabilityFamily;
using oxygen::vortex::ShadowArrayLayer;
using oxygen::vortex::ShadowCascadeBinding;
using oxygen::vortex::ShadowFrameBindings;
using oxygen::vortex::ShadowFrameData;
using oxygen::vortex::ShadowRecordIndex;
using oxygen::vortex::ShadowService;
using oxygen::vortex::shadows::internal::CascadeShadowSetup;
using oxygen::vortex::shadows::internal::ConventionalShadowTargetAllocator;
using oxygen::vortex::shadows::internal::PreparePointProjection;
using oxygen::vortex::shadows::internal::PrepareSpotProjection;
using oxygen::vortex::testing::CasterFrame;
using oxygen::vortex::testing::CasterScene;
using oxygen::vortex::testing::FakeGraphics;
using oxygen::vortex::testing::TestLights;

auto DestroyRenderer(Renderer* renderer) -> void
{
  if (renderer != nullptr) {
    renderer->OnShutdown();
    std::default_delete<Renderer> {}(renderer);
  }
}

auto MakeRenderer(const std::shared_ptr<FakeGraphics>& graphics)
  -> std::shared_ptr<Renderer>
{
  auto config = RendererConfig {};
  config.upload_queue_key
    = graphics->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics).get();
  constexpr auto kCapabilities = RendererCapabilityFamily::kScenePreparation
    | RendererCapabilityFamily::kDeferredShading
    | RendererCapabilityFamily::kLightingData;
  return {
    new Renderer(
      std::weak_ptr<Graphics>(graphics), std::move(config), kCapabilities),
    DestroyRenderer,
  };
}

auto MakeRun(const std::uint32_t count, const PassMask state = {}) -> DrawRun
{
  return {
    .list = oxygen::ShaderVisibleIndex { 1U },
    .count = count,
    .state = state,
  };
}

//! As the bins of a scene with all pipelines give them.
auto MakeRunOfEachPipeline(const std::uint32_t draws_of_each)
  -> std::vector<DrawRun>
{
  using oxygen::vortex::sceneprep::DrawBin;
  auto runs = std::vector<DrawRun> {};
  for (auto i = 0U; i < static_cast<unsigned>(DrawBin::kTransparent); ++i) {
    runs.push_back(MakeRun(draws_of_each,
      oxygen::vortex::sceneprep::StateOf(static_cast<DrawBin>(i))));
  }
  return runs;
}

//! Whether each of the runs is drawn with one command, and those with holes
//! after the others.
auto ExpectEachPipelineOnceAndHolesLast(
  const FakeGraphics& graphics, const std::span<const DrawRun> runs) -> void
{
  const auto& draws = graphics.indirect_log_.draws;
  ASSERT_EQ(draws.size(), runs.size());
  EXPECT_EQ(graphics.graphics_pipeline_log_.binds.size(), runs.size());
  auto has_holes = std::vector<bool> {};
  for (const auto& draw : draws) {
    EXPECT_EQ(draw.execution_desc.command_count.get(), runs.front().count);
    has_holes.push_back(
      std::string_view { draw.pipeline_name }.contains("Masked"));
  }
  EXPECT_EQ(std::ranges::count(has_holes, true),
    static_cast<std::ptrdiff_t>(runs.size() / 2U));
  EXPECT_TRUE(std::ranges::is_sorted(has_holes));
}

auto MakePerspectiveResolvedView(const float near_plane = 0.1F)
  -> oxygen::ResolvedView
{
  auto params = oxygen::ResolvedView::Params {};
  params.view_config.viewport = oxygen::ViewPort {
    .top_left_x = 0.0F,
    .top_left_y = 0.0F,
    .width = 128.0F,
    .height = 128.0F,
    .min_depth = 0.0F,
    .max_depth = 1.0F,
  };
  params.view_config.reverse_z = true;
  params.view_matrix = glm::mat4(1.0F);
  params.near_plane = near_plane;
  params.far_plane = 100.0F;
  params.proj_matrix = oxygen::MakeReversedZPerspectiveProjectionRH_ZO(
    glm::pi<float>() / 3.0F, 1.0F, params.near_plane, params.far_plane);
  return oxygen::ResolvedView(params);
}

NOLINT_TEST(
  ShadowServiceSurfaceTest, ShadowFrameBindingsStartWithNoPublishedArrays)
{
  const auto bindings = ShadowFrameBindings {};
  EXPECT_EQ(bindings.directional_records_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.projected_local_records_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.cube_local_records_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.cascade_records_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.view_status_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.contact_depth_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.directional_record_count, 0U);
  EXPECT_EQ(bindings.projected_local_record_count, 0U);
  EXPECT_EQ(bindings.cube_local_record_count, 0U);
  EXPECT_EQ(bindings.cascade_record_count, 0U);
  EXPECT_EQ(bindings.contact_enabled, 0U);
  EXPECT_EQ(bindings.sampling_flags, 0U);
}

NOLINT_TEST(
  ShadowServiceSurfaceTest, ShadowFrameDataOwnsIndependentRecordArrays)
{
  auto data = ShadowFrameData {};
  data.cascades.resize(2U);
  EXPECT_EQ(data.cascades.size(), 2U);
  EXPECT_TRUE(data.directional_records.empty());
  EXPECT_EQ(data.spot_maps.count, 0U);
  EXPECT_EQ(data.point_maps.count, 0U);
  EXPECT_EQ(data.bindings.cascade_records_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(data.bindings.cascade_record_count, 0U);
}

NOLINT_TEST(ShadowServiceSurfaceTest, PointProjectionHasTheRangeAndTheBias)
{
  const auto point = PreparePointProjection(
    {
      .kind = LocalLightKind::kPoint,
      .position = { 0.0F, 3.0F, 2.0F },
      .range = 10.0F,
      .shadow_bias = 0.5F,
      .shadow_normal_bias = 0.04F,
    },
    1024U);

  EXPECT_FLOAT_EQ(point.far_plane_m, 10.0F);
  EXPECT_GT(point.depth_bias, 0.0F);
  EXPECT_FLOAT_EQ(point.normal_bias_m, 0.04F);
}

NOLINT_TEST(ShadowServiceSurfaceTest,
  OrdinarySpotsUseProjectedCoverageAndHemispheresRetainCubes)
{
  const auto lights = std::array {
    LocalLight {
      .source_node = {},
      .kind = oxygen::vortex::LocalLightKind::kSpot,
      .range = 3.0F,
      .luminous_flux_lm = 100.0F,
      .source_radius = 0.5F,
      .flags = kLocalLightFlagCastsShadows,
    },
    LocalLight {
      .source_node = {},
      .kind = oxygen::vortex::LocalLightKind::kSpot,
      .range = 4.0F,
      .luminous_flux_lm = 100.0F,
      .outer_cone_half_angle_radians = std::numbers::pi_v<float> / 2.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
    LocalLight {
      .source_node = {},
      .kind = oxygen::vortex::LocalLightKind::kPoint,
      .range = 5.0F,
      .luminous_flux_lm = 100.0F,
      .source_radius = 0.25F,
      .flags = kLocalLightFlagCastsShadows,
    },
    LocalLight {
      .source_node = {},
      .kind = oxygen::vortex::LocalLightKind::kSpot,
      .range = 6.0F,
      .luminous_flux_lm = 100.0F,
      .outer_cone_half_angle_radians = 0.4F,
      .flags = kLocalLightFlagCastsShadows,
    },
    LocalLight {
      .source_node = {},
      .kind = oxygen::vortex::LocalLightKind::kPoint,
      .range = 0.0F,
      .source_radius = 1.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
  };
  using oxygen::vortex::shadows::internal::HasLocalShadowInfluence;
  using oxygen::vortex::shadows::internal::UsesCubeLocalShadow;
  EXPECT_FALSE(UsesCubeLocalShadow(lights.at(0)));
  EXPECT_TRUE(UsesCubeLocalShadow(lights.at(1)));
  EXPECT_TRUE(UsesCubeLocalShadow(lights.at(2)));
  EXPECT_FALSE(UsesCubeLocalShadow(lights.at(3)));
  EXPECT_FALSE(HasLocalShadowInfluence(lights.at(4)));
  for (const auto& light : { lights.at(1), lights.at(2) }) {
    const auto record = PreparePointProjection(light, 1024U);
    EXPECT_FLOAT_EQ(record.far_plane_m, light.range);
    // Every axial support endpoint is inside the corresponding cube face.
    for (std::size_t face = 0; face < 6U; ++face) {
      const auto directions = std::array {
        glm::vec3 { 1, 0, 0 },
        glm::vec3 { -1, 0, 0 },
        glm::vec3 { 0, 1, 0 },
        glm::vec3 { 0, -1, 0 },
        glm::vec3 { 0, 0, 1 },
        glm::vec3 { 0, 0, -1 },
      };
      const auto point
        = glm::vec4 { -directions.at(face) * (0.999F * record.far_plane_m),
            1.0F };
      const auto clip = record.face_light_view_projection.at(face) * point;
      EXPECT_GT(clip.w, 0.0F);
      EXPECT_LE(std::abs(clip.x), clip.w);
      EXPECT_LE(std::abs(clip.y), clip.w);
      EXPECT_GE(clip.z, 0.0F);
      EXPECT_LE(clip.z, clip.w);
    }
  }
}

NOLINT_TEST(ShadowServiceSurfaceTest,
  CubeProjectionMatchesNativeAddressingAndMetricBiasAcrossRanges)
{
  for (const float range : { 0.05F, 3.0F, 4096.0F }) {
    const auto record = PreparePointProjection(
      {
        .kind = LocalLightKind::kPoint,
        .range = range,
        .shadow_bias = 0.5F,
      },
      1024U);
    // Hardware cube convention expressed independently as sample directions
    // for a fixed asymmetric (s,t) on each face. t points down in the image.
    constexpr float s = 0.31F;
    constexpr float t = -0.47F;
    const auto directions = std::array {
      glm::vec3 { 1, -t, -s },
      glm::vec3 { -1, -t, s },
      glm::vec3 { s, 1, t },
      glm::vec3 { s, -1, -t },
      glm::vec3 { s, -t, 1 },
      glm::vec3 { -s, -t, -1 },
    };
    for (unsigned face = 0; face < 6U; ++face) {
      for (const float axial : { record.near_plane_m, range * 0.25F, range }) {
        const auto clip = record.face_light_view_projection.at(face)
          * glm::vec4(-directions.at(face) * axial, 1);
        ASSERT_GT(clip.w, 0.0F);
        EXPECT_NEAR(clip.x / clip.w, s, 1.0e-6F);
        EXPECT_NEAR(-clip.y / clip.w, t, 1.0e-6F);
        const auto expected = record.near_plane_m * (range - axial)
          / (axial * (range - record.near_plane_m));
        EXPECT_NEAR(clip.z / clip.w, expected, 1.0e-6F);
      }
    }
    // Resolution 1024 and authored bias 0.5 halve UE's normalized 0.02
    // coefficient. The result stays invariant under a change of world units.
    EXPECT_NEAR(record.depth_bias / record.near_plane_m, 0.01F, 1.0e-7F);
  }
}

NOLINT_TEST(ShadowServiceSurfaceTest,
  FrameLightSelectionCarriesSharedDirectionalAuthorityForShadowService)
{
  auto selection = FrameLightSelection {};
  selection.selection_epoch = 19U;
  selection.directional_lights = { FrameDirectionalLightSelection{ .source_node = {},
    .direction = glm::vec3 { 0.0F, -1.0F, 0.0F, },
    .color = glm::vec3 { 1.0F, 0.95F, 0.8F, },
    .illuminance_lux = 1400.0F,
    .shadow_flags = kDirectionalLightShadowFlagCastsShadows,
    .cascade_count = 4U,
    .cascade_split_mode = FrameDirectionalCsmSplitMode::kManualDistances,
    .max_shadow_distance = 128.0F,
    .cascade_distances = { 16.0F, 32.0F, 64.0F, 128.0F },
    .transition_fraction = 0.2F,
    .distance_fadeout_fraction = 0.15F,
    .shadow_bias = 0.001F,
    .shadow_normal_bias = 0.03F,
  }, };

  if (selection.directional_lights.empty()) {

    FAIL() << "Expected a selected directional light";
  }
  EXPECT_EQ(selection.directional_lights.front().cascade_count, 4U);
  EXPECT_NE(selection.directional_lights.front().shadow_flags
      & kDirectionalLightShadowFlagCastsShadows,
    0U);
  EXPECT_EQ(selection.directional_lights.front().cascade_split_mode,
    FrameDirectionalCsmSplitMode::kManualDistances);
  EXPECT_FLOAT_EQ(
    selection.directional_lights.front().cascade_distances.at(3), 128.0F);
}

NOLINT_TEST(
  ShadowServiceSurfaceTest, ShadowServiceIsANonPlaceholderSubsystemSurface)
{
  EXPECT_TRUE((std::is_class_v<ShadowService>));
  EXPECT_TRUE((std::is_destructible_v<ShadowService>));
  EXPECT_TRUE((std::is_standard_layout_v<ShadowCascadeBinding>));
}

class ShadowServiceBehaviorTest : public ::testing::Test {
protected:
  void SetUp() override
  {
    graphics_ = std::make_shared<FakeGraphics>();
    graphics_->CreateCommandQueues(*MakeQueueStrategy());
    renderer_ = MakeRenderer(graphics_);
  }

  [[nodiscard]] virtual auto MakeQueueStrategy() const
    -> std::unique_ptr<oxygen::graphics::QueuesStrategy>
  {
    return std::make_unique<oxygen::graphics::SingleQueueStrategy>();
  }

  //! Has the next frame begin, for the service and for what it sends.
  auto StartFrame(ShadowService& service, const std::uint64_t number) const
    -> void
  {
    const auto sequence = oxygen::frame::SequenceNumber { number };
    const auto slot = oxygen::frame::Slot { static_cast<std::uint32_t>(
      number % oxygen::frame::kFramesInFlight.get()) };
    graphics_->PollCompletedUses();
    graphics_->GetDeferredReclaimer().OnBeginFrame(slot);
    renderer_->GetStagingProvider().NotifyFrameStart(
      oxygen::vortex::internal::RendererTagFactory::Get(), sequence, slot);
    service.OnFrameStart(sequence, slot);
  }

  //! Draws the map of a point light. Nothing is in it.
  auto ProduceMap(ConventionalShadowTargetAllocator& allocator,
    const uint32_t resolution,
    std::shared_ptr<oxygen::vortex::shadows::internal::ShadowMapOwner> last
    = {}) -> std::shared_ptr<oxygen::vortex::shadows::internal::ShadowMapOwner>
  {
    using oxygen::vortex::shadows::internal::AttachShadowUse;
    using oxygen::vortex::shadows::internal::ShadowUseMode;
    auto acquired = allocator.AcquireLocalMap(
      oxygen::vortex::shadows::internal::DescribeShadowDepth(
        { .range = 5.0F }, resolution),
      std::move(last));
    auto recording = graphics_->AcquireCommandRecorder(
      graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Allocator writer", oxygen::graphics::SubmissionPolicy::kExplicit);
    AttachShadowUse(acquired.Version(), ShadowUseMode::kWrite, *recording,
      graphics_->GetResourceRegistry());
    recording->RequireResourceStateFinal(
      *acquired.Version()->slot->backing->texture,
      oxygen::graphics::ResourceStates::kShaderResource);
    if (!recording.Submit()) {
      throw std::runtime_error("Test writer rejected");
    }
    return acquired.Commit();
  }

  std::shared_ptr<FakeGraphics> graphics_;
  std::shared_ptr<Renderer> renderer_;
};

NOLINT_TEST_F(
  ShadowServiceBehaviorTest, ShadowServiceStartsWithEmptyPublicationAndNoVsm)
{
  auto service = ShadowService(*renderer_);

  EXPECT_FALSE(service.HasVsm());
  EXPECT_EQ(service.InspectShadowData(oxygen::ViewId {
              11U,
            }),
    nullptr);
}

NOLINT_TEST_F(ShadowServiceBehaviorTest,
  PublishesSeparateRecordArraysWithMatchingGenerations)
{
  auto service = ShadowService(*renderer_);
  const auto sequence = oxygen::frame::SequenceNumber { 0x100000003ULL };
  StartFrame(service, sequence.get());
  auto resolved_view = MakePerspectiveResolvedView();
  auto selection = TestLights {};
  selection.selection_epoch = 0x300000007ULL;
  selection.directional_lights = { FrameDirectionalLightSelection {} };
  selection.directional_lights.front().shadow_flags
    = kDirectionalLightShadowFlagCastsShadows;
  selection.directional_lights.front().cascade_count = 2U;
  selection.directional_lights.front().illuminance_lux = 100.0F;
  selection.local_lights = {
    LocalLight {
      .source_node = {},
      .kind = oxygen::vortex::LocalLightKind::kSpot,
      .range = 12.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
    LocalLight {
      .source_node = {},
      .kind = oxygen::vortex::LocalLightKind::kPoint,
      .range = 10.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
  };
  selection.local_lights.at(0).source_node
    = oxygen::scene::NodeHandle { 1U, 1U };
  selection.local_lights.at(1).source_node
    = oxygen::scene::NodeHandle { 2U, 1U };
  const auto lighting = oxygen::vortex::LightingFrameBindings {
    .build_status_srv = oxygen::ShaderVisibleIndex { 19U },
    .view_generation = { 11U, 4U },
  };
  const auto views = std::array {
    oxygen::vortex::PreparedViewShadowInput {
      .view_id = oxygen::ViewId { 17U },
      .lighting_bindings = oxygen::observer_ptr { &lighting },
      .prepared_scene = {},
      .resolved_view = oxygen::observer_ptr { &resolved_view },
      .draw_frame_slot = oxygen::ShaderVisibleIndex { 41U },
      .composition_view = {},
    },
  };
  CasterScene {}.Render(service, selection, views);
  const auto data = service.InspectShadowData(views.front().view_id);
  ASSERT_NE(data, nullptr);
  EXPECT_TRUE(service.ResolveShadowFrameSlot(views.front().view_id).IsValid());
  EXPECT_TRUE(data->bindings.directional_records_srv.IsValid());
  EXPECT_TRUE(data->bindings.cascade_records_srv.IsValid());
  EXPECT_TRUE(data->bindings.projected_local_records_srv.IsValid());
  EXPECT_TRUE(data->bindings.cube_local_records_srv.IsValid());
  EXPECT_EQ(data->bindings.directional_record_count, 1U);
  EXPECT_EQ(data->bindings.cascade_record_count, 2U);
  // The record of a local light is at the index of the local light.
  EXPECT_EQ(data->bindings.projected_local_record_count, 2U);
  EXPECT_EQ(data->bindings.cube_local_record_count, 2U);
  EXPECT_EQ(data->bindings.scene_generation.front(),
    static_cast<std::uint32_t>(selection.scene_generation));
  EXPECT_EQ(data->bindings.selection_revision,
    (std::array<std::uint32_t, 2> { 7U, 3U }));
  EXPECT_EQ(
    data->bindings.frame_sequence, (std::array<std::uint32_t, 2> { 3U, 1U }));
  EXPECT_EQ(data->bindings.view_generation, lighting.view_generation);
  EXPECT_EQ(data->bindings.view_status_srv, lighting.build_status_srv);
  const auto local_shadows = service.InspectLocalShadows(views.front().view_id);
  ASSERT_EQ(local_shadows.spots.size(), 1U);
  ASSERT_EQ(local_shadows.points.size(), 1U);
  EXPECT_EQ(local_shadows.spots.front().light_index, LocalLightIndex { 0U });
  EXPECT_EQ(local_shadows.points.front().light_index, LocalLightIndex { 1U });
  EXPECT_EQ(data->directional_records.front().first_cascade,
    oxygen::vortex::ShadowCascadeIndex { 0U });
}

NOLINT_TEST_F(ShadowServiceBehaviorTest,
  DirectionalFamiliesKeepDistinctSurfacesAndFilteredSelectionIndices)
{
  auto service = ShadowService(*renderer_);
  service.OnFrameStart(
    oxygen::frame::SequenceNumber { 1U }, oxygen::frame::Slot { 0U });
  auto resolved_view = MakePerspectiveResolvedView();
  auto selection = TestLights {};
  selection.directional_lights = {
    FrameDirectionalLightSelection {},
    FrameDirectionalLightSelection {
      .source_node = {},
      .direction = { 0.0F, -1.0F, -1.0F },
      .illuminance_lux = 100.0F,
      .atmosphere_light_slot = 1U,
      .shadow_flags = kDirectionalLightShadowFlagCastsShadows,
      .cascade_count = 2U,
      .shadow_resolution_hint = oxygen::scene::ShadowResolutionHint::kLow,
    },
    FrameDirectionalLightSelection {
      .source_node = {},
      .direction = { 1.0F, 0.0F, -1.0F },
      .illuminance_lux = 100.0F,
      .atmosphere_light_slot = 0U,
      .shadow_flags = kDirectionalLightShadowFlagCastsShadows,
      .cascade_count = 3U,
      .shadow_resolution_hint = oxygen::scene::ShadowResolutionHint::kMedium,
    },
  };
  auto input = oxygen::vortex::PreparedViewShadowInput {};
  input.view_id = oxygen::ViewId { 17U };
  input.resolved_view = oxygen::observer_ptr { &resolved_view };
  const auto views = std::array { input };
  service.RenderShadowDepths({
    .frame_light_set = &selection,
    .local_lights = selection.Local(),
    .active_views = views,
  });
  const auto data = service.InspectShadowData(input.view_id);
  ASSERT_NE(data, nullptr);
  ASSERT_EQ(data->directional_records.size(), 2U);
  EXPECT_EQ(data->directional_records.at(0).selection_index,
    oxygen::vortex::LightSelectionIndex { 1U });
  EXPECT_EQ(data->directional_records.at(1).selection_index,
    oxygen::vortex::LightSelectionIndex { 2U });
  EXPECT_EQ(data->directional_records.at(0).first_cascade,
    oxygen::vortex::ShadowCascadeIndex { 0U });
  EXPECT_EQ(data->directional_records.at(1).first_cascade,
    oxygen::vortex::ShadowCascadeIndex { 2U });
  ASSERT_EQ(data->cascades.size(), 5U);
  EXPECT_NE(data->cascades.at(0).surface_srv, data->cascades.at(2).surface_srv);
  const auto surfaces = service.InspectDirectionalShadowSurfaces(input.view_id);
  ASSERT_EQ(surfaces.size(), 2U);
  EXPECT_NE(surfaces.front(), surfaces.back());
  EXPECT_EQ(surfaces.front()->GetDescriptor().array_size, 2U);
  EXPECT_EQ(surfaces.back()->GetDescriptor().array_size, 3U);
  EXPECT_NE(surfaces.front()->GetDescriptor().width,
    surfaces.back()->GetDescriptor().width);
  EXPECT_EQ(service.GetLastRenderState().rendered_cascade_count, 5U);
}

NOLINT_TEST_F(
  ShadowServiceBehaviorTest, FailedRecordAllocationDoesNotPublishHeader)
{
  graphics_->SetFailMap(true);
  auto service = ShadowService(*renderer_);
  service.OnFrameStart(
    oxygen::frame::SequenceNumber { 1U }, oxygen::frame::Slot { 0U });
  auto resolved_view = MakePerspectiveResolvedView();
  auto selection = TestLights {};
  selection.directional_lights = { FrameDirectionalLightSelection {} };
  selection.directional_lights.front().shadow_flags
    = kDirectionalLightShadowFlagCastsShadows;
  selection.directional_lights.front().cascade_count = 2U;
  const auto views = std::array {
    oxygen::vortex::PreparedViewShadowInput {
      .view_id = oxygen::ViewId { 17U },
      .prepared_scene = {},
      .resolved_view = oxygen::observer_ptr { &resolved_view },
      .draw_frame_slot = oxygen::ShaderVisibleIndex { 41U },
      .composition_view = {},
    },
  };
  service.RenderShadowDepths({
    .frame_light_set = &selection,
    .local_lights = selection.Local(),
    .active_views = views,
  });
  EXPECT_EQ(service.InspectShadowData(views.front().view_id), nullptr);
  EXPECT_EQ(service.ResolveShadowFrameSlot(views.front().view_id),
    kInvalidShaderVisibleIndex);
  EXPECT_EQ(service.GetLastRenderState().published_view_count, 0U);
}

NOLINT_TEST_F(ShadowServiceBehaviorTest,
  ShadowDepthBindsSidednessAndHandednessForEveryDrawAndSlice)
{
  using oxygen::vortex::shadows::ShadowDepthPass;
  auto pass = ShadowDepthPass(*renderer_);
  pass.OnFrameStart(
    oxygen::frame::SequenceNumber {
      1U,
    },
    oxygen::frame::Slot {
      0U,
    });
  auto texture_desc = oxygen::graphics::TextureDesc {};
  texture_desc.width = 64U;
  texture_desc.height = 64U;
  texture_desc.array_size = 2U;
  texture_desc.format = oxygen::Format::kDepth32Stencil8;
  texture_desc.texture_type = oxygen::TextureType::kTexture2DArray;
  texture_desc.debug_name = "RasterState.ShadowDepth";
  texture_desc.is_shader_resource = true;
  texture_desc.is_render_target = true;
  texture_desc.is_typeless = true;
  const auto texture = graphics_->CreateTexture(texture_desc);
  graphics_->GetResourceRegistry().Register(texture);
  const auto slices = std::array {
    ShadowDepthPass::DepthSlice {
      .target_slice = 0U,
      .light_source = {},
    },
    ShadowDepthPass::DepthSlice {
      .target_slice = 1U,
      .light_source = {},
    },
  };
  for (const auto kind : {
         oxygen::vortex::PassMaskBit::kOpaque,
         oxygen::vortex::PassMaskBit::kMasked,
       }) {
    const auto casters
      = CasterFrame { oxygen::vortex::testing::MakeRasterStateRuns(kind) };
    auto input = oxygen::vortex::PreparedViewShadowInput {};
    input.view_id = oxygen::ViewId {
      1U,
    };
    input.prepared_scene = oxygen::observer_ptr { &casters.Get() };
    input.draw_frame_slot = oxygen::ShaderVisibleIndex { 41U };
    graphics_->draw_log_.draws.clear();
    graphics_->indirect_log_.draws.clear();
    const auto result = pass.RecordSlices(input, texture, slices);
    ASSERT_EQ(result.rendered_cascade_count, 2U);
    ASSERT_EQ(result.submitted_draw_count, 10U);
    // Each slice issues one indirect draw per raster-state run.
    EXPECT_TRUE(graphics_->draw_log_.draws.empty());
    const auto indirect = std::span(graphics_->indirect_log_.draws);
    ASSERT_EQ(indirect.size() % slices.size(), 0U);
    const auto per_slice = indirect.size() / slices.size();
    for (std::size_t slice = 0U; slice < slices.size(); ++slice) {
      oxygen::vortex::testing::ExpectRasterStateIndirectDraws(
        indirect.subspan(slice * per_slice, per_slice), "Vortex.ShadowDepth.");
    }
  }
}

//! However many casters a scene has, the CPU gives a command for each pipeline.
NOLINT_TEST_F(
  ShadowServiceBehaviorTest, EachShadowPassDrawsEachPipelineOnceAndHolesLast)
{
  using oxygen::vortex::shadows::ShadowDepthPass;
  constexpr auto kDrawsOfEach = 100U;
  const auto casters = CasterFrame { MakeRunOfEachPipeline(kDrawsOfEach) };
  const auto runs = casters.Get().opaque_runs;
  ASSERT_EQ(runs.size(), 8U);
  const auto resolved_view = MakePerspectiveResolvedView();
  auto input = oxygen::vortex::PreparedViewShadowInput {};
  input.view_id = oxygen::ViewId { 1U };
  input.prepared_scene = oxygen::observer_ptr { &casters.Get() };
  input.resolved_view = oxygen::observer_ptr { &resolved_view };
  input.draw_frame_slot = oxygen::ShaderVisibleIndex { 41U };
  const auto forget = [&] -> void {
    graphics_->indirect_log_.draws.clear();
    graphics_->graphics_pipeline_log_.binds.clear();
  };

  {
    SCOPED_TRACE("cascade");
    auto pass = ShadowDepthPass(*renderer_);
    pass.OnFrameStart(
      oxygen::frame::SequenceNumber { 1U }, oxygen::frame::Slot { 0U });
    const auto texture = graphics_->CreateTexture({
      .width = 64U,
      .height = 64U,
      .format = oxygen::Format::kDepth32,
      .debug_name = "EachPipelineOnce.ShadowDepth",
      .is_shader_resource = true,
      .is_render_target = true,
      .is_typeless = true,
    });
    graphics_->GetResourceRegistry().Register(texture);
    const auto slices = std::array {
      ShadowDepthPass::DepthSlice { .target_slice = 0U, .light_source = {} },
    };
    forget();
    EXPECT_NE(
      pass.RecordSlices(input, texture, slices).submitted_draw_count, 0U);
    ExpectEachPipelineOnceAndHolesLast(*graphics_, runs);
  }
  {
    SCOPED_TRACE("contact shadows");
    auto pass
      = oxygen::vortex::shadows::ContactShadowCasterDepthPass(*renderer_);
    pass.OnFrameStart(
      oxygen::frame::SequenceNumber { 1U }, oxygen::frame::Slot { 0U });
    auto bindings = ShadowFrameBindings {};
    forget();
    EXPECT_NE(pass.Record(input, bindings), nullptr);
    ExpectEachPipelineOnceAndHolesLast(*graphics_, runs);
  }
}

namespace {

  auto CountCameraViewConstantBinds(
    const oxygen::vortex::testing::RootConstantBufferViewLog& log)
    -> std::size_t
  {
    using oxygen::bindless::generated::d3d12::RootParam;
    return static_cast<std::size_t>(std::ranges::count(log.binds,
      static_cast<std::uint32_t>(RootParam::kViewConstants),
      &oxygen::vortex::testing::RootConstantBufferViewLog::Event::
        root_parameter_index));
  }

} // namespace

//! Shadow depth reads its casters from its own pass constants; it records and
//! draws with no camera view constants and never binds them.
NOLINT_TEST_F(
  ShadowServiceBehaviorTest, ShadowDepthDrawsWithoutCameraViewConstants)
{
  using oxygen::vortex::shadows::ShadowDepthPass;
  auto pass = ShadowDepthPass(*renderer_);
  pass.OnFrameStart(
    oxygen::frame::SequenceNumber { 1U }, oxygen::frame::Slot { 0U });
  auto texture_desc = oxygen::graphics::TextureDesc {};
  texture_desc.width = 64U;
  texture_desc.height = 64U;
  texture_desc.format = oxygen::Format::kDepth32;
  texture_desc.debug_name = "NoViewConstants.ShadowDepth";
  texture_desc.is_shader_resource = true;
  texture_desc.is_render_target = true;
  texture_desc.is_typeless = true;
  const auto texture = graphics_->CreateTexture(texture_desc);
  graphics_->GetResourceRegistry().Register(texture);
  const auto casters
    = CasterFrame { oxygen::vortex::testing::MakeRasterStateRuns(
      oxygen::vortex::PassMaskBit::kMasked) };
  auto input = oxygen::vortex::PreparedViewShadowInput {};
  input.view_id = oxygen::ViewId { 1U };
  input.prepared_scene = oxygen::observer_ptr { &casters.Get() };
  input.draw_frame_slot = oxygen::ShaderVisibleIndex { 41U };
  const auto slices = std::array {
    ShadowDepthPass::DepthSlice { .target_slice = 0U, .light_source = {} },
  };

  const auto result = pass.RecordSlices(input, texture, slices);

  EXPECT_EQ(result.submitted_draw_count, 5U);
  EXPECT_FALSE(graphics_->indirect_log_.draws.empty());
  EXPECT_EQ(CountCameraViewConstantBinds(graphics_->root_cbv_log_), 0U);
}

//! Shadow depth reads draws, transforms, materials and world-position offsets
//! through the view's draw publication; without it, it draws nothing.
//! Each scene that is opened makes a view, and leaves with it.
NOLINT_TEST_F(ShadowServiceBehaviorTest, ViewThatIsGoneLeavesNothingBehind)
{
  auto service = ShadowService(*renderer_);
  service.OnFrameStart(
    oxygen::frame::SequenceNumber { 1U }, oxygen::frame::Slot { 0U });
  const auto resolved_view = MakePerspectiveResolvedView();
  auto selection = TestLights {};
  selection.directional_lights = {
    FrameDirectionalLightSelection {
      .source_node = {},
      .direction = { 0.0F, -1.0F, -1.0F },
      .illuminance_lux = 100.0F,
      .shadow_flags = kDirectionalLightShadowFlagCastsShadows,
      .cascade_count = 2U,
    },
  };
  constexpr auto kExtent = 64U;
  auto depth_desc = oxygen::graphics::TextureDesc {};
  depth_desc.width = kExtent;
  depth_desc.height = kExtent;
  depth_desc.format = oxygen::Format::kDepth32;
  depth_desc.debug_name = "ViewThatIsGone.SceneDepth";
  depth_desc.is_shader_resource = true;
  const auto scene_depth = graphics_->CreateTexture(depth_desc);
  graphics_->GetResourceRegistry().Register(scene_depth);
  const auto frame = oxygen::vortex::PreparedSceneFrame {};
  auto view = oxygen::vortex::PreparedViewShadowInput {};
  view.view_id = oxygen::ViewId { 17U };
  view.resolved_view = oxygen::observer_ptr { &resolved_view };
  view.prepared_scene = oxygen::observer_ptr { &frame };
  const auto views = std::array { view };
  auto recorder = graphics_->AcquireCommandRecorder(
    graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
    "ViewThatIsGone");
  service.RenderShadowDepths({
    .frame_light_set = &selection,
    .local_lights = selection.Local(),
    .active_views = views,
    .view_recorder = oxygen::observer_ptr { &*recorder },
    .receivers = oxygen::vortex::shadows::ShadowReceiverView {
      .view_id = view.view_id,
      .scene_depth = oxygen::observer_ptr<const oxygen::graphics::Texture> {
        scene_depth.get(),
      },
      .scene_depth_srv = oxygen::ShaderVisibleIndex { 5U },
      .viewport = { 0.0F, 0.0F, kExtent, kExtent },
      .near_plane = 0.1F,
    },
  });
  ASSERT_TRUE(service.InspectReceiverFit(view.view_id).has_value());

  service.RemoveViewState(view.view_id);

  EXPECT_FALSE(service.InspectReceiverFit(view.view_id).has_value());
}

NOLINT_TEST_F(ShadowServiceBehaviorTest, ShadowDepthNeedsTheViewDrawPublication)
{
  using oxygen::vortex::shadows::ShadowDepthPass;
  auto pass = ShadowDepthPass(*renderer_);
  pass.OnFrameStart(
    oxygen::frame::SequenceNumber { 1U }, oxygen::frame::Slot { 0U });
  auto texture_desc = oxygen::graphics::TextureDesc {};
  texture_desc.width = 64U;
  texture_desc.height = 64U;
  texture_desc.format = oxygen::Format::kDepth32;
  texture_desc.debug_name = "NoDrawPublication.ShadowDepth";
  texture_desc.is_shader_resource = true;
  texture_desc.is_render_target = true;
  texture_desc.is_typeless = true;
  const auto texture = graphics_->CreateTexture(texture_desc);
  graphics_->GetResourceRegistry().Register(texture);
  const auto casters
    = CasterFrame { oxygen::vortex::testing::MakeRasterStateRuns(
      oxygen::vortex::PassMaskBit::kOpaque) };
  auto input = oxygen::vortex::PreparedViewShadowInput {};
  input.view_id = oxygen::ViewId { 1U };
  input.prepared_scene = oxygen::observer_ptr { &casters.Get() };
  const auto slices = std::array {
    ShadowDepthPass::DepthSlice { .target_slice = 0U, .light_source = {} },
  };

  const auto result = pass.RecordSlices(input, texture, slices);

  EXPECT_EQ(result.submitted_draw_count, 0U);
  EXPECT_TRUE(graphics_->indirect_log_.draws.empty());
}

//! Contact-shadow caster depth draws the view's casters through its own inputs
//! record and never binds the camera view constants, which may change after it
//! records.
NOLINT_TEST_F(
  ShadowServiceBehaviorTest, ContactCasterDepthReadsOnlyItsPassInputs)
{
  auto pass = oxygen::vortex::shadows::ContactShadowCasterDepthPass(*renderer_);
  pass.OnFrameStart(
    oxygen::frame::SequenceNumber { 1U }, oxygen::frame::Slot { 0U });
  auto resolved_view = MakePerspectiveResolvedView();
  const auto casters
    = CasterFrame { oxygen::vortex::testing::MakeRasterStateRuns(
      oxygen::vortex::PassMaskBit::kMasked) };
  auto input = oxygen::vortex::PreparedViewShadowInput {};
  input.view_id = oxygen::ViewId { 7U };
  input.prepared_scene = oxygen::observer_ptr { &casters.Get() };
  input.resolved_view = oxygen::observer_ptr { &resolved_view };
  input.draw_frame_slot = oxygen::ShaderVisibleIndex { 41U };
  auto bindings = ShadowFrameBindings {};

  const auto texture = pass.Record(input, bindings);

  ASSERT_NE(texture, nullptr);
  EXPECT_EQ(bindings.contact_enabled, 1U);
  oxygen::vortex::testing::ExpectRasterStateIndirectDraws(
    graphics_->indirect_log_.draws, "Vortex.ContactShadowCasterDepth.");
  EXPECT_EQ(CountCameraViewConstantBinds(graphics_->root_cbv_log_), 0U);
}

//! Without the view's draw publication the caster depth has nothing to read,
//! so it records nothing and leaves contact shadows disabled.
NOLINT_TEST_F(
  ShadowServiceBehaviorTest, ContactCasterDepthNeedsTheViewDrawPublication)
{
  auto pass = oxygen::vortex::shadows::ContactShadowCasterDepthPass(*renderer_);
  pass.OnFrameStart(
    oxygen::frame::SequenceNumber { 1U }, oxygen::frame::Slot { 0U });
  auto resolved_view = MakePerspectiveResolvedView();
  const auto casters
    = CasterFrame { oxygen::vortex::testing::MakeRasterStateRuns(
      oxygen::vortex::PassMaskBit::kOpaque) };
  auto input = oxygen::vortex::PreparedViewShadowInput {};
  input.view_id = oxygen::ViewId { 7U };
  input.prepared_scene = oxygen::observer_ptr { &casters.Get() };
  input.resolved_view = oxygen::observer_ptr { &resolved_view };
  auto bindings = ShadowFrameBindings {};

  const auto texture = pass.Record(input, bindings);

  EXPECT_EQ(texture, nullptr);
  EXPECT_EQ(bindings.contact_enabled, 0U);
  EXPECT_TRUE(graphics_->indirect_log_.draws.empty());
}

NOLINT_TEST(ShadowServiceSurfaceTest, SpotProjectionHasTheRangeAndTheBias)
{
  const auto spot = PrepareSpotProjection(
    {
      .kind = LocalLightKind::kSpot,
      .position = { 0.0F, 4.0F, 3.0F },
      .range = 12.0F,
      .direction = { 0.0F, -1.0F, -0.5F },
      .outer_cone_half_angle_radians = std::acos(0.75F),
      .shadow_bias = 0.5F,
      .shadow_normal_bias = 0.03F,
    },
    1024U);

  EXPECT_FLOAT_EQ(spot.far_plane_m, 12.0F);
  EXPECT_GT(spot.depth_bias, 0.0F);
  EXPECT_FLOAT_EQ(spot.normal_bias_m, 0.03F);
}

NOLINT_TEST(ShadowServiceSurfaceTest,
  SpotShadowLinearDepthLeavesValidationCastersInsideDepthRangeAfterBias)
{
  const auto direction = glm::normalize(glm::vec3 {
    0.506013870F,
    0.574625850F,
    -0.643237948F,
  });
  const auto spot = PrepareSpotProjection(
    {
      .kind = LocalLightKind::kSpot,
      .position = { -2.8F, -3.2F, 4.2F },
      .range = 9.0F,
      .direction = direction,
      .outer_cone_half_angle_radians = 0.68F,
      .shadow_bias = 0.1F,
      .shadow_normal_bias = 0.02F,
    },
    2048U);
  const auto caster_center = glm::vec3 {
    0.0F,
    0.0F,
    0.5F,
  };
  const auto axial_distance
    = glm::dot(caster_center - spot.shadow_origin_ws, direction);
  const auto projected
    = spot.light_view_projection * glm::vec4(caster_center, 1.0F);
  EXPECT_NEAR(projected.w, axial_distance, 1.0e-5F);
  const auto unbiased_linear_depth = 1.0F - (axial_distance / spot.far_plane_m);
  const auto max_depth_bias = spot.depth_bias * 4.0F;

  EXPECT_GT(unbiased_linear_depth - max_depth_bias, 0.25F);
}

NOLINT_TEST(ShadowServiceSurfaceTest,
  DirectionalCascadeCoverageExtendsNonLastSplitsForTransitionOverlap)
{
  auto resolved_view = MakePerspectiveResolvedView();
  auto view_input = oxygen::vortex::PreparedViewShadowInput {};
  view_input.view_id = oxygen::ViewId {
    3U,
  };
  view_input.resolved_view = oxygen::observer_ptr<const oxygen::ResolvedView> {
    &resolved_view,
  };
  const auto allocation
    = ConventionalShadowTargetAllocator::DirectionalAllocation {
        .surface = {}, .surface_srv = oxygen::ShaderVisibleIndex { 7U, },
        .resolution = glm::uvec2 { 2048U, 2048U, },
        .cascade_count = 3U,
      };
  const auto directional_light = FrameDirectionalLightSelection { .source_node = {},
    .direction = glm::vec3 { 0.0F, -1.0F, -1.0F, },
    .shadow_flags = kDirectionalLightShadowFlagCastsShadows,
    .cascade_count = 3U,
    .cascade_split_mode = FrameDirectionalCsmSplitMode::kManualDistances,
    .max_shadow_distance = 40.0F,
    .cascade_distances = { 10.0F, 20.0F, 40.0F, 40.0F },
    .transition_fraction = 0.25F,
    .distance_fadeout_fraction = 0.1F,
  };

  const auto frame_data = CascadeShadowSetup {}.BuildDirectionalFrameData(
    view_input, directional_light, allocation);

  ASSERT_EQ(frame_data.cascades.size(), 3U);
  EXPECT_FLOAT_EQ(frame_data.cascades.at(0).split_near, 0.1F);
  EXPECT_NEAR(frame_data.cascades.at(0).split_far, 12.475F, 0.0001F);
  EXPECT_FLOAT_EQ(frame_data.cascades.at(1).split_near, 10.0F);
  EXPECT_NEAR(frame_data.cascades.at(1).split_far, 22.5F, 0.0001F);
  EXPECT_FLOAT_EQ(frame_data.cascades.at(2).split_near, 20.0F);
  EXPECT_FLOAT_EQ(frame_data.cascades.at(2).split_far, 40.0F);
  EXPECT_NEAR(frame_data.cascades.at(0).transition_width, 2.475F, 0.0001F);
  EXPECT_NEAR(frame_data.cascades.at(1).transition_width, 2.5F, 0.0001F);
  EXPECT_FLOAT_EQ(frame_data.cascades.at(2).transition_width, 0.0F);
}

NOLINT_TEST(ShadowServiceSurfaceTest, SunWithoutItsCascadesIsMissingItsShadow)
{
  using oxygen::vortex::shadows::internal::BuildDirectionalShadowReferences;
  auto selection = FrameLightSelection {};
  selection.directional_lights = {
    FrameDirectionalLightSelection {
      .illuminance_lux = 100.0F,
      .shadow_flags = kDirectionalLightShadowFlagCastsShadows,
    },
    // It lights nothing, so nobody misses its shadow.
    FrameDirectionalLightSelection {
      .shadow_flags = kDirectionalLightShadowFlagCastsShadows,
    },
  };
  auto data = ShadowFrameData {};
  const auto missing = BuildDirectionalShadowReferences(selection, data);
  ASSERT_FALSE(missing);
  EXPECT_EQ(missing.error().error, LightingPreparationError::kMissingShadow);
  EXPECT_EQ(missing.error().selection_index, LightSelectionIndex { 0U });
  EXPECT_TRUE(data.directional_shadow_references.empty());

  data.directional_records = {
    {
      .selection_index = LightSelectionIndex { 0U },
      .first_cascade = oxygen::vortex::ShadowCascadeIndex { 0U },
      .cascade_count = 1U,
    },
  };
  EXPECT_FALSE(BuildDirectionalShadowReferences(selection, data));
  data.cascades = {
    {
      .surface_srv = oxygen::ShaderVisibleIndex { 7U },
      .array_layer = ShadowArrayLayer { 0U },
    },
  };
  ASSERT_TRUE(BuildDirectionalShadowReferences(selection, data));
  ASSERT_EQ(data.directional_shadow_references.size(), 2U);
  EXPECT_EQ(data.directional_shadow_references.front().record_index,
    ShadowRecordIndex { 0U });
  EXPECT_EQ(data.directional_shadow_references.back().coverage_state,
    kShadowCoverageNoInfluence);
}

NOLINT_TEST_F(
  ShadowServiceBehaviorTest, FifthPointMapPublishesCompleteSelection)
{
  auto service = ShadowService(*renderer_);
  StartFrame(service, 1U);
  auto resolved_view = MakePerspectiveResolvedView();
  auto selection = TestLights {};
  selection.local_lights.resize(5U,
    LocalLight {
      .source_node = {},
      .range = 10.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    });
  for (unsigned i = 0U; i < selection.local_lights.size(); ++i) {
    selection.local_lights.at(i).source_node
      = oxygen::scene::NodeHandle { i + 1U, 1U };
  }
  auto input = oxygen::vortex::PreparedViewShadowInput {};
  input.view_id = oxygen::ViewId { 17U };
  input.resolved_view = oxygen::observer_ptr { &resolved_view };
  const auto views = std::array { input };
  CasterScene {}.Render(service, selection, views);
  const auto data = service.InspectShadowData(input.view_id);
  ASSERT_NE(data, nullptr);
  EXPECT_EQ(data->point_maps.count, 5U);
  EXPECT_EQ(data->local_reference_count, 5U);
  EXPECT_TRUE(service.ResolveShadowFrameSlot(input.view_id).IsValid());
  EXPECT_EQ(service.GetLastRenderState().published_view_count, 1U);
}

NOLINT_TEST_F(
  ShadowServiceBehaviorTest, LocalLightsWithoutInfluenceOnAViewHaveNoMapInIt)
{
  auto service = ShadowService(*renderer_);
  const auto view = MakePerspectiveResolvedView();
  auto selection = TestLights {};
  selection.local_lights = {
    LocalLight {
      .position = { 100.0F, 0.0F, -2.0F },
      .range = 1.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
    LocalLight {
      .range = 10.0F,
      .color = glm::vec3 { 0.0F },
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
    LocalLight { .range = 10.0F, .luminous_flux_lm = 100.0F },
  };
  auto input = oxygen::vortex::PreparedViewShadowInput {};
  input.view_id = oxygen::ViewId { 17U };
  input.resolved_view = oxygen::observer_ptr { &view };
  const auto views = std::array { input };
  auto scene = CasterScene {};
  StartFrame(service, 1U);
  scene.Render(service, selection, views);
  const auto coverages = [&] -> std::vector<std::uint32_t> {
    auto found = std::vector<std::uint32_t> {};
    for (const auto& local_light :
      service.InspectLocalShadows(input.view_id).references) {
      EXPECT_EQ(local_light.record_index == kInvalidShadowRecordIndex,
        local_light.coverage_state != oxygen::vortex::kShadowCoverageComplete);
      found.push_back(local_light.coverage_state);
    }
    return found;
  };
  EXPECT_EQ(coverages(),
    (std::vector { kShadowCoverageNoInfluence, kShadowCoverageNoRequest,
      kShadowCoverageNoRequest }));

  // The source is behind the eye, but its influence reaches visible receivers.
  auto& light = selection.local_lights.front();
  light.position = { 0.0F, 0.0F, 1.0F };
  light.range = 3.0F;
  StartFrame(service, 2U);
  scene.Render(service, selection, views);
  EXPECT_EQ(coverages().front(), oxygen::vortex::kShadowCoverageComplete);
}

NOLINT_TEST_F(
  ShadowServiceBehaviorTest, AnotherLocalLightLeavesTheMapsAsTheyAre)
{
  auto service = ShadowService(*renderer_);
  const auto view = MakePerspectiveResolvedView();
  auto selection = TestLights {};
  selection.local_lights = {
    LocalLight {
      .source_node = {},
      .range = 10.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
      .shadow_resolution_hint = oxygen::scene::ShadowResolutionHint::kLow,
    },
    LocalLight {
      .source_node = {},
      .range = 10.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
      .shadow_resolution_hint = oxygen::scene::ShadowResolutionHint::kHigh,
    },
  };
  auto input = oxygen::vortex::PreparedViewShadowInput {};
  input.view_id = oxygen::ViewId { 22U };
  input.resolved_view = oxygen::observer_ptr { &view };
  const auto inputs = std::array { input };
  auto scene = CasterScene {};
  StartFrame(service, 1U);
  scene.Render(service, selection, inputs);
  const auto surfaces = service.InspectPointShadowSurfaces(input.view_id);
  ASSERT_EQ(surfaces.size(), 2U);
  EXPECT_EQ(surfaces.front()->GetDescriptor().width, 512U);
  EXPECT_EQ(surfaces.back()->GetDescriptor().width, 2048U);
  EXPECT_EQ(surfaces.front()->GetDescriptor().format, oxygen::Format::kDepth32);
  const auto first = service.InspectLocalShadows(input.view_id).points;

  selection.local_lights.push_back(selection.local_lights.front());
  StartFrame(service, 2U);
  scene.Render(service, selection, inputs);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 1U);
  const auto second = service.InspectLocalShadows(input.view_id).points;
  ASSERT_EQ(second.size(), 3U);
  for (const auto local_light : { 0U, 1U }) {
    EXPECT_EQ(
      second.at(local_light).surface_srv, first.at(local_light).surface_srv);
    EXPECT_EQ(second.at(local_light).first_array_layer,
      first.at(local_light).first_array_layer);
    EXPECT_EQ(
      second.at(local_light).light_index, LocalLightIndex { local_light });
  }
}

NOLINT_TEST(ShadowQualityTest, BucketsHysteresisAndFadeFollowProjectedSize)
{
  using oxygen::vortex::shadows::internal::SelectLocalShadowQuality;
  EXPECT_EQ(SelectLocalShadowQuality(31.0F, 1024U).resolution, 0U);
  EXPECT_FLOAT_EQ(SelectLocalShadowQuality(32.0F, 1024U).strength, 0.0F);
  EXPECT_FLOAT_EQ(SelectLocalShadowQuality(48.0F, 1024U).strength, 0.5F);
  EXPECT_FLOAT_EQ(SelectLocalShadowQuality(64.0F, 1024U).strength, 1.0F);
  EXPECT_EQ(SelectLocalShadowQuality(900.0F, 1024U).resolution, 512U);
  EXPECT_EQ(SelectLocalShadowQuality(900.0F, 1024U, 1024U).resolution, 1024U);
  EXPECT_EQ(SelectLocalShadowQuality(767.0F, 1024U, 1024U).resolution, 512U);
  EXPECT_EQ(SelectLocalShadowQuality(10000.0F, 512U, 1024U).resolution, 512U);
}

NOLINT_TEST_F(
  ShadowServiceBehaviorTest, NewChunkDoesNotReplaceExistingPointArray)
{
  auto allocator = ConventionalShadowTargetAllocator(*renderer_);
  allocator.OnFrameStart(
    oxygen::frame::SequenceNumber { 1 }, oxygen::frame::Slot { 0 });
  const auto first = ProduceMap(allocator, 1024U);
  const auto second = ProduceMap(allocator, 1024U);
  const auto third = ProduceMap(allocator, 1024U);
  EXPECT_EQ(first->version->slot->backing, second->version->slot->backing);
  EXPECT_NE(first->version->slot->backing, third->version->slot->backing);
  EXPECT_EQ(
    first->version->slot->backing->texture->GetDescriptor().array_size, 12U);
  EXPECT_EQ(
    third->version->slot->backing->texture->GetDescriptor().array_size, 12U);
  // A map that nobody needs any more gives its place.
  const auto layer = first->version->slot->offset;
  const auto anew = ProduceMap(allocator, 1024U, first);
  EXPECT_EQ(anew->version->slot, first->version->slot);
  EXPECT_EQ(anew->version->slot->offset, layer);
}

NOLINT_TEST_F(ShadowServiceBehaviorTest,
  NexusSlotsRetireBeforeActualGpuCompletionAndRecycleAfterIt)
{
  auto allocator = ConventionalShadowTargetAllocator(*renderer_);
  // The fake graphics creates fake queues.
  auto* queue = static_cast<oxygen::vortex::testing::FakeCommandQueue*>(
    graphics_->GetCommandQueue(oxygen::graphics::QueueRole::kGraphics).get());
  queue->SetAutoComplete(false);
  allocator.OnFrameStart(
    oxygen::frame::SequenceNumber { 1 }, oxygen::frame::Slot { 0 });
  auto first = ProduceMap(allocator, 512U);
  auto survivor = ProduceMap(allocator, 512U);
  const auto first_handle = first->version->slot->handle;
  const auto first_offset = first->version->slot->offset;
  if (!first->version->producer.has_value()) {
    FAIL() << "Expected the first map's producer receipt";
  }
  const auto receipt = *first->version->producer;
  const auto pool = first->version->slot->pool.lock();
  const auto backing = first->version->slot->backing;
  first.reset();
  EXPECT_FALSE(pool->reuse.IsHandleCurrent(first_handle));
  EXPECT_EQ(pool->reuse.GetTelemetrySnapshot().pending_count, 1U);
  const auto fresh = ProduceMap(allocator, 512U);
  EXPECT_NE(fresh->version->slot->handle.index, first_handle.index);
  queue->CompletePrivateThrough(receipt.Value());
  graphics_->PollCompletedUses();
  EXPECT_EQ(pool->reuse.GetTelemetrySnapshot().pending_count, 0U);
  const auto recycled = ProduceMap(allocator, 512U);
  EXPECT_EQ(recycled->version->slot->handle.index, first_handle.index);
  EXPECT_NE(
    recycled->version->slot->handle.generation, first_handle.generation);
  EXPECT_EQ(recycled->version->slot->offset, first_offset);
  EXPECT_EQ(recycled->version->slot->backing, backing);
  EXPECT_TRUE(survivor->version->accepting);
  graphics_->Flush();
}

NOLINT_TEST(ShadowQualityTest, OrthographicAxisMotionPreservesResolutionAndFade)
{
  auto params = oxygen::ResolvedView::Params {};
  params.view_config.viewport.width = params.view_config.viewport.height
    = 128.0F;
  params.proj_matrix = oxygen::MakeReversedZOrthographicProjectionRH_ZO(
    -2.0F, 2.0F, -2.0F, 2.0F, -100.0F, 100.0F);
  params.near_plane = -100.0F;
  params.far_plane = 100.0F;
  auto light = LocalLight {};
  light.range = 1.0F;
  params.camera_position = glm::vec3 { 0.0F };
  const auto inside = oxygen::ResolvedView(params);
  params.camera_position = glm::vec3 { 0.0F, 0.0F, 20.0F };
  params.view_matrix
    = glm::translate(glm::mat4 { 1.0F }, glm::vec3 { 0.0F, 0.0F, -20.0F });
  const auto outside = oxygen::ResolvedView(params);
  const auto a = oxygen::vortex::shadows::internal::EvaluateLocalShadowQuality(
    light, &inside, 1024U);
  const auto b = oxygen::vortex::shadows::internal::EvaluateLocalShadowQuality(
    light, &outside, 1024U);
  EXPECT_EQ(a.resolution, b.resolution);
  EXPECT_FLOAT_EQ(a.strength, b.strength);
  EXPECT_GT(a.strength, 0.0F);
  EXPECT_LT(a.strength, 1.0F);
  EXPECT_LT(a.resolution, 1024U);
}

NOLINT_TEST_F(ShadowServiceBehaviorTest,
  EmptyLocalSelectionRetiresOwnersWhileDirectionalViewStaysActive)
{
  auto service = ShadowService(*renderer_);
  auto view = MakePerspectiveResolvedView();
  auto selection = TestLights {};
  selection.directional_lights = {
    FrameDirectionalLightSelection {
      .source_node = {},
      .illuminance_lux = 100.0F,
      .shadow_flags = kDirectionalLightShadowFlagCastsShadows,
      .cascade_count = 1U,
      .shadow_resolution_hint = oxygen::scene::ShadowResolutionHint::kLow,
    },
  };
  selection.local_lights = {
    LocalLight {
      .source_node = oxygen::scene::NodeHandle { 1U, 1U },
      .range = 5.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
    LocalLight {
      .source_node = oxygen::scene::NodeHandle { 2U, 1U },
      .kind = LocalLightKind::kSpot,
      .range = 5.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
  };
  const auto views = std::array {
    oxygen::vortex::PreparedViewShadowInput {
      .view_id = oxygen::ViewId { 92U },
      .prepared_scene = {},
      .resolved_view = oxygen::observer_ptr { &view },
      .draw_frame_slot = oxygen::ShaderVisibleIndex { 41U },
      .composition_view = {},
    },
  };
  auto scene = CasterScene {};
  const auto render = [&](unsigned number) -> void {
    StartFrame(service, number);
    scene.Render(service, selection, views);
    EXPECT_NE(service.InspectShadowData(views.at(0).view_id), nullptr);
  };
  render(1U);
  ASSERT_EQ(service.InspectPointShadowSurfaces(views.at(0).view_id).size(), 1U);
  ASSERT_EQ(service.InspectSpotShadowSurfaces(views.at(0).view_id).size(), 1U);
  const auto point = std::weak_ptr(
    service.InspectPointShadowSurfaces(views.at(0).view_id).front());
  const auto spot = std::weak_ptr(
    service.InspectSpotShadowSurfaces(views.at(0).view_id).front());
  const auto sun = std::weak_ptr(
    service.InspectDirectionalShadowSurfaces(views.at(0).view_id).front());
  selection.local_lights.clear();
  render(2U);
  EXPECT_FALSE(point.expired());
  EXPECT_FALSE(spot.expired());
  for (unsigned frame = 3U; frame <= 9U; ++frame) {
    render(frame);
  }
  EXPECT_TRUE(point.expired());
  EXPECT_TRUE(spot.expired());
  EXPECT_FALSE(sun.expired());
  EXPECT_EQ(service.GetLastRenderState().rendered_cascade_count, 1U);
}

NOLINT_TEST_F(ShadowServiceBehaviorTest,
  ResolutionChangesRedrawWarmedPointAndSpotCachesThenReuse)
{
  auto service = ShadowService(*renderer_);
  auto view = MakePerspectiveResolvedView();
  auto scene = oxygen::vortex::PreparedSceneFrame {};
  auto selection = TestLights {};
  selection.local_lights = {
    LocalLight {
      .source_node = oxygen::scene::NodeHandle { 1U, 1U },
      .range = 5.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
    LocalLight {
      .source_node = oxygen::scene::NodeHandle { 2U, 1U },
      .kind = LocalLightKind::kSpot,
      .range = 5.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
  };
  selection.local_lights.at(1).direction = { 0.0F, 0.0F, -1.0F };
  const auto runs = std::array { MakeRun(1U) };
  scene.opaque_runs = runs;
  auto casters = CasterScene {};
  casters.Add({ 0.0F, 0.0F, -1.0F, 0.1F });
  const auto views = std::array {
    oxygen::vortex::PreparedViewShadowInput {
      .view_id = oxygen::ViewId { 93U },
      .prepared_scene = oxygen::observer_ptr { &scene },
      .resolved_view = oxygen::observer_ptr { &view },
      .draw_frame_slot = oxygen::ShaderVisibleIndex { 41U },
      .composition_view = {},
    },
  };
  auto frame = 0U;
  for (auto hint : {
         oxygen::scene::ShadowResolutionHint::kMedium,
         oxygen::scene::ShadowResolutionHint::kLow,
         oxygen::scene::ShadowResolutionHint::kMedium,
       }) {
    for (auto& light : selection.local_lights) {
      light.shadow_resolution_hint = hint;
    }
    for (unsigned repeat = 0U; repeat < 2U; ++repeat) {
      StartFrame(service, ++frame);
      casters.Render(service, selection, views);
      const auto local_shadows
        = service.InspectLocalShadows(views.at(0).view_id);
      ASSERT_EQ(local_shadows.points.size(), 1U);
      ASSERT_EQ(local_shadows.spots.size(), 1U);
      const auto resolution
        = hint == oxygen::scene::ShadowResolutionHint::kLow ? 512U : 1024U;
      EXPECT_FLOAT_EQ(
        local_shadows.points.front().inverse_resolution.x, 1.0F / resolution);
      EXPECT_FLOAT_EQ(
        local_shadows.spots.front().inverse_resolution.x, 1.0F / resolution);
      EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count,
        repeat == 0U ? 1U : 0U);
      EXPECT_EQ(service.GetLastRenderState().rendered_spot_shadow_count,
        repeat == 0U ? 1U : 0U);
      EXPECT_EQ(
        service.GetLastRenderState().submitted_draw_count > 0U, repeat == 0U);
    }
  }
}

class ShadowTestQueues final : public oxygen::graphics::QueuesStrategy {
public:
  [[nodiscard]] auto Clone() const
    -> std::unique_ptr<oxygen::graphics::QueuesStrategy> override
  {
    return std::make_unique<ShadowTestQueues>();
  }
  [[nodiscard]] auto KeyFor(oxygen::graphics::QueueRole role) const
    -> oxygen::graphics::QueueKey override
  {
    return oxygen::graphics::QueueKey {
      role == oxygen::graphics::QueueRole::kCompute ? "shadow-compute"
                                                    : "universal"
    };
  }
  [[nodiscard]] auto Specifications() const
    -> std::vector<oxygen::graphics::QueueSpecification> override
  {
    using oxygen::graphics::QueueAllocationPreference;
    using oxygen::graphics::QueueRole;
    using oxygen::graphics::QueueSharingPreference;
    return {
      {
        .key = KeyFor(QueueRole::kGraphics),
        .role = QueueRole::kGraphics,
        .allocation_preference = QueueAllocationPreference::kDedicated,
        .sharing_preference = QueueSharingPreference::kShared,
      },
      {
        .key = KeyFor(QueueRole::kCompute),
        .role = QueueRole::kCompute,
        .allocation_preference = QueueAllocationPreference::kDedicated,
        .sharing_preference = QueueSharingPreference::kShared,
      },
    };
  }
};

class ShadowSharingTest : public ShadowServiceBehaviorTest {
protected:
  oxygen::commands::CommandRegistry commands_;
  oxygen::console::Console console_ {
    oxygen::observer_ptr { &commands_ },
    oxygen::testing::MakeTestPathFinder(),
  };

  [[nodiscard]] auto MakeQueueStrategy() const
    -> std::unique_ptr<oxygen::graphics::QueuesStrategy> override
  {
    return std::make_unique<ShadowTestQueues>();
  }
  void SetUp() override
  {
    ShadowServiceBehaviorTest::SetUp();
    selection.selection_epoch = 1;
    selection.local_lights = {
      LocalLight {
        .source_node = oxygen::scene::NodeHandle { 9, 1 },
        .range = 5,
        .luminous_flux_lm = 100,
        .flags = kLocalLightFlagCastsShadows,
        .shadow_resolution_hint = oxygen::scene::ShadowResolutionHint::kLow,
      },
    };
    for (size_t i = 0; i < scenes.size(); ++i) {
      scenes.at(i).preparation_revision = i + 1;
      scenes.at(i).opaque_runs = one_run;
      inputs.at(i) = {
        .view_id = oxygen::ViewId { static_cast<uint32_t>(101 + i) },
        .prepared_scene = oxygen::observer_ptr { &scenes.at(i) },
        .resolved_view = oxygen::observer_ptr { &view },
        .draw_frame_slot = oxygen::ShaderVisibleIndex { 41U },
        .composition_view = {},
      };
    }
    crate = harbour.Add({ 0.0F, 0.0F, -1.0F, 0.1F });
    service = std::make_unique<ShadowService>(*renderer_);
  }
  //! Prepares all views once in each frame, and draws those that are active.
  void Render(uint64_t number,
    std::span<const oxygen::vortex::PreparedViewShadowInput> active = {})
  {
    if (number != frame) {
      StartFrame(*service, number);
      frame = number;
      harbour.Prepare(*service, selection, inputs);
    }
    service->RenderShadowDepths({
      .frame_light_set = &selection,
      .local_lights = selection.Local(),
      .active_views = active.empty() ? std::span(inputs) : active,
    });
  }
  //! How often a map was drawn when the views were rendered last.
  [[nodiscard]] auto DrawnMaps() const -> std::uint32_t
  {
    return service->GetLastRenderState().rendered_point_shadow_count
      + service->GetLastRenderState().rendered_spot_shadow_count;
  }
  [[nodiscard]] auto Record(size_t view_index) const -> CubeLocalShadowRecord
  {
    const auto local_shadows
      = service->InspectLocalShadows(inputs.at(view_index).view_id);
    if (local_shadows.points.empty()) {
      throw std::runtime_error("Missing test publication");
    }
    return local_shadows.points.front();
  }
  //! Makes `count` local lights of the first one, all at its place.
  void MultiplyLocalLight(const uint32_t count)
  {
    const auto prototype = selection.local_lights.front();
    selection.local_lights.assign(count, prototype);
    for (uint32_t i = 0; i < count; ++i) {
      selection.local_lights.at(i).source_node
        = oxygen::scene::NodeHandle { 20 + i, 1 };
    }
  }
  //! Looks at the local lights from `distance` above them.
  void LookFrom(const float distance)
  {
    auto params = oxygen::ResolvedView::Params {};
    params.view_config.viewport = view.Viewport();
    params.view_config.reverse_z = true;
    params.proj_matrix = view.StableProjectionMatrix();
    params.view_matrix
      = glm::translate(glm::mat4 { 1.0F }, glm::vec3 { 0.0F, 0.0F, -distance });
    params.camera_position = glm::vec3 { 0.0F, 0.0F, distance };
    params.near_plane = 0.1F;
    params.far_plane = 100.0F;
    view = oxygen::ResolvedView(params);
  }
  //! How many local lights have a map of `resolution` in the view.
  [[nodiscard]] auto CountResolution(
    const oxygen::ViewId view_id, const float resolution) const -> size_t
  {
    const auto local_shadows = service->InspectLocalShadows(view_id);
    return static_cast<size_t>(std::ranges::count_if(
      local_shadows.points, [&](const CubeLocalShadowRecord& record) -> bool {
        return record.inverse_resolution.x == 1.0F / resolution;
      }));
  }
  //! The crate looks different, and so does its shadow.
  void RepaintCrate()
  {
    harbour.Repaint(crate);
    for (auto& scene : scenes) {
      scene.preparation_revision += scenes.size();
    }
  }
  oxygen::ResolvedView view = MakePerspectiveResolvedView();
  std::array<DrawRun, 1> one_run { MakeRun(1U) };
  CasterScene harbour;
  oxygen::vortex::ShapeIndex crate {}; //!< Beside the local light.
  std::array<oxygen::vortex::PreparedSceneFrame, 2> scenes;
  std::array<oxygen::vortex::PreparedViewShadowInput, 2> inputs;
  TestLights selection;
  uint64_t frame { 0 };
  std::unique_ptr<ShadowService> service;
};

NOLINT_TEST_F(
  ShadowSharingTest, CompatibleViewsRenderOnceAndWarmHitsSubmitNothing)
{
  Render(1);
  EXPECT_EQ(service->GetLastRenderState().rendered_point_shadow_count, 1U);
  EXPECT_EQ(Record(0).surface_srv, Record(1).surface_srv);
  EXPECT_EQ(Record(0).first_array_layer, Record(1).first_array_layer);
  // The fake graphics creates fake queues.
  auto* queue = static_cast<oxygen::vortex::testing::FakeCommandQueue*>(
    graphics_->GetCommandQueue(oxygen::graphics::QueueRole::kGraphics).get());
  const auto submissions = queue->submitted_batches;
  Render(2);
  EXPECT_EQ(service->GetLastRenderState().rendered_point_shadow_count, 0U);
  EXPECT_EQ(queue->submitted_batches, submissions);
}
NOLINT_TEST_F(
  ShadowSharingTest, FullFamilyPreparationAllowsOneInPlaceDynamicUpdate)
{
  Render(1);
  const auto original = Record(0);
  RepaintCrate();
  Render(2, std::span(inputs).first(1));
  EXPECT_EQ(service->GetLastRenderState().rendered_point_shadow_count, 1U);
  EXPECT_EQ(Record(0).surface_srv, original.surface_srv);
  EXPECT_EQ(Record(0).first_array_layer, original.first_array_layer);
  Render(2, std::span(inputs).subspan(1));
  EXPECT_EQ(service->GetLastRenderState().rendered_point_shadow_count, 0U);
  EXPECT_EQ(Record(0).surface_srv, Record(1).surface_srv);
  EXPECT_EQ(Record(0).first_array_layer, Record(1).first_array_layer);
  EXPECT_NE(service->InspectReadSet(inputs.at(0).view_id), nullptr);
}
NOLINT_TEST_F(ShadowSharingTest,
  RetainedContentForcesCopyOnWriteAndSurvivesPublicationExpiry)
{
  Render(1);
  auto retained = service->RetainLocalContent(
    inputs.at(0).view_id, selection.local_lights.at(0).source_node);
  ASSERT_TRUE(retained);
  const auto original_layer = retained.FirstLayer();
  const auto original_texture = retained.Texture();
  RepaintCrate();
  Render(2);
  const auto current = service->RetainLocalContent(
    inputs.at(0).view_id, selection.local_lights.at(0).source_node);
  ASSERT_TRUE(current);
  EXPECT_TRUE(current.Texture() != original_texture
    || current.FirstLayer() != original_layer);
  EXPECT_EQ(retained.FirstLayer(), original_layer);
  auto recording = graphics_->AcquireCommandRecorder(
    graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
    "Retained old content", oxygen::graphics::SubmissionPolicy::kExplicit);
  EXPECT_TRUE(retained.Attach(*recording, graphics_->GetResourceRegistry()));
  EXPECT_TRUE(recording.Submit());
}
NOLINT_TEST_F(
  ShadowSharingTest, UnsubmittedReaderPreventsWritingAnyLayerOfItsBacking)
{
  Render(1);
  const auto old_texture
    = service->InspectPointShadowSurfaces(inputs.at(0).view_id).front();
  auto recording = graphics_->AcquireCommandRecorder(
    graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
    "Delayed reader", oxygen::graphics::SubmissionPolicy::kExplicit);
  service->AttachLocalReads(inputs.at(0).view_id,
    oxygen::frame::SequenceNumber { 1 }, scenes.at(0).preparation_revision,
    *recording);
  RepaintCrate();
  Render(2);
  EXPECT_NE(service->InspectPointShadowSurfaces(inputs.at(0).view_id).front(),
    old_texture);
  EXPECT_FALSE(recording.Submit()); // frame publication expired;
                                    // retained-content captures use a lease
  graphics_->Flush();
}
NOLINT_TEST_F(ShadowSharingTest, ExpiredFrameReadSetRejectsNewAttachment)
{
  Render(1);
  const auto expired = service->InspectReadSet(inputs.at(0).view_id);
  ASSERT_NE(expired, nullptr);
  Render(2);
  auto recording = graphics_->AcquireCommandRecorder(
    graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
    "Expired frame", oxygen::graphics::SubmissionPolicy::kExplicit);
  EXPECT_EQ(expired
              ->Attach(oxygen::frame::SequenceNumber { 1 },
                scenes.at(0).preparation_revision, *recording,
                graphics_->GetResourceRegistry())
              .error(),
    oxygen::vortex::ShadowUseError::kClosed);
  recording.Discard();
}
NOLINT_TEST_F(ShadowSharingTest, DifferentLodsRemainSeparateWhileEqualLodsShare)
{
  harbour.ShowLod(inputs.at(1).view_id, crate, 1U);
  Render(1);
  EXPECT_EQ(DrawnMaps(), 2U);
  EXPECT_TRUE(Record(0).surface_srv != Record(1).surface_srv
    || Record(0).first_array_layer != Record(1).first_array_layer);
  harbour.ShowLod(inputs.at(1).view_id, crate, 0U);
  Render(2);
  EXPECT_EQ(DrawnMaps(), 0U);
  EXPECT_EQ(Record(0).surface_srv, Record(1).surface_srv);
  EXPECT_EQ(Record(0).first_array_layer, Record(1).first_array_layer);
}
NOLINT_TEST_F(
  ShadowSharingTest, FailedFirstWriterDoesNotPublishAndSecondViewCanRetry)
{
  graphics_->SetFailSubmission(true);
  Render(1, std::span(inputs).first(1));
  EXPECT_EQ(service->InspectShadowData(inputs.at(0).view_id), nullptr);
  graphics_->SetFailSubmission(false);
  Render(1, std::span(inputs).subspan(1));
  EXPECT_NE(service->InspectShadowData(inputs.at(1).view_id), nullptr);
  EXPECT_EQ(service->GetLastRenderState().rendered_point_shadow_count, 1U);
}
//! The commands of the CPU depend on the textures and the pipelines, not on the
//! local lights or the casters.
NOLINT_TEST_F(ShadowSharingTest, ManyLocalLightsAreDrawnWithTheCommandsOfFew)
{
  const auto runs = MakeRunOfEachPipeline(100U);
  scenes.front().opaque_runs = runs;
  const auto one_view = std::span { inputs }.first(1);
  // The fake graphics creates fake queues.
  auto* queue = static_cast<oxygen::vortex::testing::FakeCommandQueue*>(
    graphics_->GetCommandQueue(oxygen::graphics::QueueRole::kGraphics).get());
  LookFrom(15.0F);
  auto number = uint64_t { 0 };
  for (const auto local_lights : { 8U, 144U }) {
    SCOPED_TRACE(local_lights);
    MultiplyLocalLight(local_lights);
    Render(++number, one_view);
    const auto find_surfaces = [&] -> auto {
      return std::ranges::to<std::vector>(
        service->InspectPointShadowSurfaces(one_view.front().view_id));
    };
    const auto surfaces = find_surfaces();
    for (auto repeat = 0U; repeat < 3U; ++repeat) {
      RepaintCrate();
      const auto submissions = queue->submitted_batches;
      graphics_->indirect_log_.draws.clear();
      Render(++number, one_view);
      EXPECT_EQ(service->GetLastRenderState().rendered_point_shadow_count,
        local_lights);
      EXPECT_EQ(queue->submitted_batches, submissions + 1U);
      EXPECT_EQ(
        graphics_->indirect_log_.draws.size(), surfaces.size() * runs.size());
      EXPECT_EQ(find_surfaces(), surfaces);
    }
  }
}
NOLINT_TEST_F(ShadowSharingTest, FewSidesAreDrawnWhenOnlyTheCameraMoves)
{
  constexpr auto kLights = 100U;
  constexpr auto kLightsPerFrame = 2U; // twelve sides
  constexpr auto kFramesToRefine = kLights / kLightsPerFrame;
  MultiplyLocalLight(kLights);
  LookFrom(15.0F);
  Render(1);
  EXPECT_EQ(CountResolution(inputs.at(0).view_id, 64.0F), kLights);
  EXPECT_EQ(CountResolution(inputs.at(1).view_id, 64.0F), kLights);
  LookFrom(9.0F);
  for (auto i = 1U; i <= kFramesToRefine; ++i) {
    SCOPED_TRACE(i);
    Render(1 + i);
    EXPECT_EQ(service->GetLastRenderState().rendered_point_shadow_count,
      kLightsPerFrame);
    // Those who wait keep a map that is right.
    EXPECT_EQ(
      CountResolution(inputs.at(0).view_id, 128.0F), i * kLightsPerFrame);
    EXPECT_EQ(CountResolution(inputs.at(0).view_id, 64.0F),
      kLights - (i * kLightsPerFrame));
  }
  // The other view gets the same maps, and nothing is drawn for it.
  Render(2 + kFramesToRefine);
  EXPECT_EQ(service->GetLastRenderState().rendered_point_shadow_count, 0U);
  EXPECT_EQ(CountResolution(inputs.at(1).view_id, 128.0F), kLights);
}
NOLINT_TEST_F(ShadowSharingTest, LostJobLeavesNoMapAndTheNextFrameDrawsAll)
{
  constexpr auto kLights = 20U;
  MultiplyLocalLight(kLights);
  LookFrom(15.0F);
  Render(1);
  RepaintCrate();
  graphics_->SetFailSubmission(true);
  Render(2);
  EXPECT_EQ(service->InspectShadowData(inputs.at(0).view_id), nullptr);
  EXPECT_EQ(service->InspectShadowData(inputs.at(1).view_id), nullptr);
  graphics_->SetFailSubmission(false);
  Render(3);
  EXPECT_EQ(service->GetLastRenderState().rendered_point_shadow_count, kLights);
  EXPECT_EQ(CountResolution(inputs.at(0).view_id, 64.0F), kLights);
}
NOLINT_TEST_F(ShadowSharingTest, ConsoleSetsLocalShadowsWhileTheyAreDrawn)
{
  renderer_->RegisterConsoleBindings(oxygen::observer_ptr { &console_ });
  const auto run = [&](const std::string_view line) -> void {
    EXPECT_EQ(
      console_.Execute(line).status, oxygen::commands::ExecutionStatus::kOk);
  };
  const auto view_id = inputs.at(0).view_id;
  LookFrom(9.0F);
  Render(1);
  EXPECT_EQ(CountResolution(view_id, 128.0F), 1U);
  run("vtx.local_shadows.max_resolution 100");
  Render(2);
  EXPECT_EQ(CountResolution(view_id, 64.0F), 1U) << "a lower limit counts now";

  const auto move_crate = [&](const float along) -> void {
    harbour.MoveTo(crate, { along, 0.0F, -1.0F, 0.1F });
  };
  move_crate(0.1F);
  Render(3);
  EXPECT_GT(service->GetLastRenderState().copied_local_side_count, 0U);
  run("vtx.local_shadows.still_maps false");
  move_crate(0.0F);
  Render(4);
  EXPECT_GT(service->GetLastRenderState().local_side_count, 0U);
  EXPECT_EQ(service->GetLastRenderState().copied_local_side_count, 0U);

  run("vtx.local_shadows.refined_sides_per_frame 18");
  EXPECT_EQ(renderer_->GetLocalShadowSettings().refined_sides_per_frame, 18U);
  run("vtx.lighting.memory_limit_mib 256");
  EXPECT_EQ(renderer_->GetLightingMemoryLimit(),
    oxygen::SizeBytes { 256ULL * 1024U * 1024U });
  renderer_->RegisterConsoleBindings({});
}
NOLINT_TEST_F(ShadowSharingTest,
  ExclusiveReadbackBlocksReadersUntilSubmissionThenOrdersThem)
{
  Render(1);
  auto retained = service->RetainLocalContent(
    inputs.at(0).view_id, selection.local_lights.at(0).source_node);
  ASSERT_TRUE(retained);
  const auto key
    = graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics);
  auto copy = graphics_->AcquireCommandRecorder(
    key, "Exclusive copy", oxygen::graphics::SubmissionPolicy::kExplicit);
  ASSERT_TRUE(retained.AttachReadback(*copy, graphics_->GetResourceRegistry()));
  auto blocked = graphics_->AcquireCommandRecorder(
    key, "Premature reader", oxygen::graphics::SubmissionPolicy::kExplicit);
  EXPECT_EQ(retained.Attach(*blocked, graphics_->GetResourceRegistry()).error(),
    oxygen::vortex::ShadowUseError::kNotReady);
  blocked.Discard();
  const auto result = copy.SubmitWithReceipt();
  if (!result.receipt.has_value()) {
    FAIL() << "Expected a submission receipt";
  }
  auto reader = graphics_->AcquireCommandRecorder(
    key, "Ordered reader", oxygen::graphics::SubmissionPolicy::kExplicit);
  ASSERT_TRUE(retained.Attach(*reader, graphics_->GetResourceRegistry()));
  const auto dependencies
    = reader->GetCommandListForInspection()->Uses().Dependencies();
  ASSERT_EQ(dependencies.size(), 1U);
  EXPECT_EQ(dependencies.front(), *result.receipt);
  EXPECT_TRUE(reader.Submit());
}

NOLINT_TEST_F(
  ShadowSharingTest, WriterOrdersSubmittedCrossQueueReaderBeforeInPlaceUpdate)
{
  Render(1);
  const auto original = Record(0);
  auto lease = service->RetainLocalContent(
    inputs.at(0).view_id, selection.local_lights.at(0).source_node);
  // The fake graphics creates fake queues.
  auto* compute = static_cast<oxygen::vortex::testing::FakeCommandQueue*>(
    graphics_->GetCommandQueue(oxygen::graphics::QueueRole::kCompute).get());
  // The fake graphics creates fake queues.
  auto* graphics = static_cast<oxygen::vortex::testing::FakeCommandQueue*>(
    graphics_->GetCommandQueue(oxygen::graphics::QueueRole::kGraphics).get());
  compute->SetAutoComplete(false);
  auto reader = graphics_->AcquireCommandRecorder(
    graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kCompute),
    "Cross-queue reader", oxygen::graphics::SubmissionPolicy::kExplicit);
  ASSERT_TRUE(lease.Attach(*reader, graphics_->GetResourceRegistry()));
  const auto result = reader.SubmitWithReceipt();
  if (!result.receipt.has_value()) {
    FAIL() << "Expected a submission receipt";
  }
  lease = {};
  graphics->waited_dependencies.clear();
  RepaintCrate();
  Render(2);
  EXPECT_EQ(Record(0).surface_srv, original.surface_srv);
  EXPECT_EQ(Record(0).first_array_layer, original.first_array_layer);
  EXPECT_NE(std::ranges::find(graphics->waited_dependencies, *result.receipt),
    graphics->waited_dependencies.end());
  EXPECT_EQ(compute->QueryCompletion(*result.receipt),
    oxygen::graphics::CompletionStatus::kPending);
  compute->CompletePrivateThrough(result.receipt->Value());
  graphics_->PollCompletedUses();
}
NOLINT_TEST_F(ShadowSharingTest,
  PartiallyOverlappingViewsAllocateTheUnionWithViewLocalReferences)
{
  std::array<oxygen::ResolvedView, 2> resolved { view, view };
  for (size_t i = 0; i < resolved.size(); ++i) {
    oxygen::ResolvedView::Params params;
    params.view_config.viewport.width = params.view_config.viewport.height
      = 128;
    params.proj_matrix = oxygen::MakeReversedZOrthographicProjectionRH_ZO(
      -1, 1, -1, 1, 0.1F, 100);
    const auto x = i == 0 ? -1.0F : 1.0F;
    params.view_matrix
      = glm::translate(glm::mat4 { 1.0F }, glm::vec3 { -x, 0.0F, 0.0F });
    params.camera_position = glm::vec3(x, 0, 0);
    params.near_plane = 0.1F;
    params.far_plane = 100;
    resolved.at(i) = oxygen::ResolvedView(params);
    inputs.at(i).resolved_view = oxygen::observer_ptr { &resolved.at(i) };
  }
  const auto prototype = selection.local_lights.front();
  selection.local_lights.assign(3, prototype);
  for (uint32_t i = 0; i < 3; ++i) {
    auto& light = selection.local_lights.at(i);
    light.source_node = oxygen::scene::NodeHandle { 20 + i, 1 };
    light.position = glm::vec3(-2.0F + (2.0F * static_cast<float>(i)), 0, -3);
    light.range = 0.75F;
  }
  Render(1);
  EXPECT_EQ(service->GetLastRenderState().rendered_point_shadow_count, 3U);
  const auto a = service->InspectLocalShadows(inputs.at(0).view_id);
  const auto b = service->InspectLocalShadows(inputs.at(1).view_id);
  ASSERT_EQ(a.points.size(), 2U);
  ASSERT_EQ(b.points.size(), 2U);
  const auto find_shared
    = [](const auto& local_shadows) -> const CubeLocalShadowRecord& {
    return *std::ranges::find(local_shadows.points, LocalLightIndex { 1 },
      &CubeLocalShadowRecord::light_index);
  };
  EXPECT_EQ(find_shared(a).surface_srv, find_shared(b).surface_srv);
  EXPECT_EQ(find_shared(a).first_array_layer, find_shared(b).first_array_layer);
  EXPECT_EQ(a.references.at(2).coverage_state,
    oxygen::vortex::kShadowCoverageNoInfluence);
  EXPECT_EQ(b.references.at(0).coverage_state,
    oxygen::vortex::kShadowCoverageNoInfluence);
}

NOLINT_TEST_F(
  ShadowSharingTest, FrameEndRejectsAlreadyAttachedButUnsubmittedFrameBindings)
{
  Render(1);
  auto recording = graphics_->AcquireCommandRecorder(
    graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
    "Late frame-ring reader", oxygen::graphics::SubmissionPolicy::kExplicit);
  service->AttachLocalReads(inputs.at(0).view_id,
    oxygen::frame::SequenceNumber { 1 }, scenes.at(0).preparation_revision,
    *recording);
  service->CloseFramePublications();
  EXPECT_FALSE(recording.Submit());
  EXPECT_FALSE(graphics_->GetBackendLifetime()->IsFaulted());
}

} // namespace
