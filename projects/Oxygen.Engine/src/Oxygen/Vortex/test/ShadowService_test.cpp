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
#include <Oxygen/Config/RendererConfig.h>
#include <Oxygen/Core/Bindless/Generated.RootSignature.D3D12.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Core/Types/ViewHelpers.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Graphics/Common/CommandRecording.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Graphics/Common/ResourceRegistry.h>
#include <Oxygen/Graphics/Common/Submission.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/RendererCapability.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/Shadows/Internal/CascadeShadowSetup.h>
#include <Oxygen/Vortex/Shadows/Internal/ConventionalShadowTargetAllocator.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowProjection.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowQuality.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowRequest.h>
#include <Oxygen/Vortex/Shadows/Internal/PointShadowSetup.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowEligibility.h>
#include <Oxygen/Vortex/Shadows/Internal/ShadowReferenceBuilder.h>
#include <Oxygen/Vortex/Shadows/Internal/SharedShadowMap.h>
#include <Oxygen/Vortex/Shadows/Internal/SpotShadowSetup.h>
#include <Oxygen/Vortex/Shadows/Passes/ContactShadowCasterDepthPass.h>
#include <Oxygen/Vortex/Shadows/Passes/ShadowDepthPass.h>
#include <Oxygen/Vortex/Shadows/ShadowService.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowFrameData.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowReceiverView.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowUseError.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightingFrameBindings.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/MaterialRevision.h>
#include <Oxygen/Vortex/Types/MeshRevision.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/Types/ShadowCaster.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fixtures/MeshRasterStateTest.h>

namespace {

using oxygen::Graphics;
using oxygen::kInvalidShaderVisibleIndex;
using oxygen::RendererConfig;
using oxygen::vortex::CubeLocalShadowRecord;
using oxygen::vortex::DrawRun;
using oxygen::vortex::FrameDirectionalCsmSplitMode;
using oxygen::vortex::FrameDirectionalLightSelection;
using oxygen::vortex::FrameLightSelection;
using oxygen::vortex::FrameLocalLightSelection;
using oxygen::vortex::kDirectionalLightShadowFlagCastsShadows;
using oxygen::vortex::kInvalidShadowRecordIndex;
using oxygen::vortex::kLocalLightFlagCastsShadows;
using oxygen::vortex::kShadowCoverageNoInfluence;
using oxygen::vortex::kShadowCoverageNoRequest;
using oxygen::vortex::kShadowProjectionLocalCube;
using oxygen::vortex::kShadowProjectionLocalProjected2D;
using oxygen::vortex::LightingPreparationError;
using oxygen::vortex::LightSelectionIndex;
using oxygen::vortex::LocalLightKind;
using oxygen::vortex::MaterialRevision;
using oxygen::vortex::MeshRevision;
using oxygen::vortex::PassMask;
using oxygen::vortex::ProjectedLocalShadowRecord;
using oxygen::vortex::Renderer;
using oxygen::vortex::RendererCapabilityFamily;
using oxygen::vortex::ShadowArrayLayer;
using oxygen::vortex::ShadowCascadeBinding;
using oxygen::vortex::ShadowCaster;
using oxygen::vortex::ShadowFrameBindings;
using oxygen::vortex::ShadowFrameData;
using oxygen::vortex::ShadowRecordIndex;
using oxygen::vortex::ShadowService;
using oxygen::vortex::shadows::internal::CascadeShadowSetup;
using oxygen::vortex::shadows::internal::ConventionalShadowTargetAllocator;
using oxygen::vortex::shadows::internal::PointShadowSetup;
using oxygen::vortex::shadows::internal::SpotShadowSetup;
using oxygen::vortex::testing::CasterFrame;
using oxygen::vortex::testing::FakeGraphics;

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
  EXPECT_TRUE(data.projected_local_records.empty());
  EXPECT_TRUE(data.cube_local_records.empty());
  EXPECT_EQ(data.bindings.cascade_records_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(data.bindings.cascade_record_count, 0U);
}

auto AllLightIndices(std::span<const FrameLocalLightSelection> lights)
  -> std::vector<ConventionalShadowTargetAllocator::LocalSelection>
{
  auto indices
    = std::vector<ConventionalShadowTargetAllocator::LocalSelection> {};
  auto offsets = std::array<std::uint32_t, 2> {};
  for (const auto& [position, light] : std::views::enumerate(lights)) {
    if (oxygen::vortex::shadows::internal::HasLocalShadowInfluence(light)) {
      const auto cube
        = oxygen::vortex::shadows::internal::UsesCubeLocalShadow(light);
      const auto index = static_cast<std::uint32_t>(position);
      indices.push_back({ .selection_index = LightSelectionIndex { index },
        .slot = {
          .handle = {},
          .offset = offsets.at(cube ? 1U : 0U)++,
        }, });
    }
  }
  return indices;
}

NOLINT_TEST(ShadowServiceSurfaceTest,
  PointShadowSetupPublishesOnlyShadowCastingPointLightsInSelectionOrder)
{
  auto resolved_view = MakePerspectiveResolvedView();
  auto view_input = oxygen::vortex::PreparedViewShadowInput {};
  view_input.view_id = oxygen::ViewId {
    6U,
  };
  view_input.resolved_view = oxygen::observer_ptr<const oxygen::ResolvedView> {
    &resolved_view,
  };
  const auto allocation = ConventionalShadowTargetAllocator::PointAllocation {
    .surface = {}, .surface_srv = oxygen::ShaderVisibleIndex { 13U, },
    .resolution = glm::uvec2 { 1024U, 1024U, },
    .shadow_count = 2U,
  };
  const auto local_lights = std::array {
    FrameLocalLightSelection {
      .source_node = {}, .kind = oxygen::vortex::LocalLightKind::kSpot,
      .flags = kLocalLightFlagCastsShadows,
    },
    FrameLocalLightSelection {
      .source_node = {}, .kind = oxygen::vortex::LocalLightKind::kPoint,
      .position = glm::vec3 { 0.0F, 3.0F, 2.0F, },
      .range = 10.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
      .shadow_bias = 0.5F,
      .shadow_normal_bias = 0.04F,
    },
    FrameLocalLightSelection {
      .source_node = {}, .kind = oxygen::vortex::LocalLightKind::kPoint,
      .position = glm::vec3 { 2.0F, 0.0F, 3.0F, },
      .range = 8.0F,
      .flags = 0U,
    },
  };

  const auto bindings = PointShadowSetup {}.BuildPointRecords(view_input,
    std::span(local_lights), AllLightIndices(local_lights), allocation);

  EXPECT_EQ(bindings.size(), 1U);
  EXPECT_FLOAT_EQ(bindings.at(0).far_plane_m, 10.0F);
  EXPECT_EQ(
    bindings.at(0).first_array_layer, oxygen::vortex::ShadowArrayLayer { 0U });
  EXPECT_EQ(
    bindings.at(0).selection_index, oxygen::vortex::LightSelectionIndex { 1U });
  EXPECT_EQ(bindings.at(0).surface_srv, allocation.surface_srv);
  EXPECT_GT(bindings.at(0).depth_bias, 0.0F);
  EXPECT_FLOAT_EQ(bindings.at(0).normal_bias_m, 0.04F);
}

NOLINT_TEST(ShadowServiceSurfaceTest,
  OrdinarySpotsUseProjectedCoverageAndHemispheresRetainCubes)
{
  auto resolved_view = MakePerspectiveResolvedView();
  auto view_input = oxygen::vortex::PreparedViewShadowInput {};
  view_input.resolved_view
    = oxygen::observer_ptr<const oxygen::ResolvedView> { &resolved_view };
  const auto lights = std::array {
    FrameLocalLightSelection {
      .source_node = {},
      .kind = oxygen::vortex::LocalLightKind::kSpot,
      .range = 3.0F,
      .luminous_flux_lm = 100.0F,
      .source_radius = 0.5F,
      .flags = kLocalLightFlagCastsShadows,
    },
    FrameLocalLightSelection {
      .source_node = {},
      .kind = oxygen::vortex::LocalLightKind::kSpot,
      .range = 4.0F,
      .luminous_flux_lm = 100.0F,
      .outer_cone_half_angle_radians = std::numbers::pi_v<float> / 2.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
    FrameLocalLightSelection {
      .source_node = {},
      .kind = oxygen::vortex::LocalLightKind::kPoint,
      .range = 5.0F,
      .luminous_flux_lm = 100.0F,
      .source_radius = 0.25F,
      .flags = kLocalLightFlagCastsShadows,
    },
    FrameLocalLightSelection {
      .source_node = {},
      .kind = oxygen::vortex::LocalLightKind::kSpot,
      .range = 6.0F,
      .luminous_flux_lm = 100.0F,
      .outer_cone_half_angle_radians = 0.4F,
      .flags = kLocalLightFlagCastsShadows,
    },
    FrameLocalLightSelection {
      .source_node = {},
      .kind = oxygen::vortex::LocalLightKind::kPoint,
      .range = 0.0F,
      .source_radius = 1.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
  };
  const auto cube = PointShadowSetup {}.BuildPointRecords(view_input, lights,
    AllLightIndices(lights),
    {
      .surface = nullptr,
      .surface_srv = oxygen::ShaderVisibleIndex { 13U },
      .resolution = { 1024U, 1024U },
      .shadow_count = 2U,
    });
  const auto projected = SpotShadowSetup {}.BuildSpotRecords(view_input, lights,
    AllLightIndices(lights),
    {
      .surface = nullptr,
      .surface_srv = oxygen::ShaderVisibleIndex { 14U },
      .resolution = { 1024U, 1024U },
      .shadow_count = 2U,
    });
  ASSERT_EQ(cube.size(), 2U);
  ASSERT_EQ(projected.size(), 2U);
  EXPECT_EQ(projected.at(0).selection_index,
    oxygen::vortex::LightSelectionIndex { 0U });
  EXPECT_EQ(projected.at(1).selection_index,
    oxygen::vortex::LightSelectionIndex { 3U });
  for (std::size_t index = 0; index < cube.size(); ++index) {
    const auto& record = cube.at(index);
    EXPECT_EQ(record.selection_index.get(), index + 1U);
    EXPECT_EQ(record.first_array_layer.get(), index * 6U);
    EXPECT_FLOAT_EQ(record.far_plane_m, lights.at(index + 1U).range);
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
  // Keep the shortest test light's sphere inside the view's near plane.
  auto resolved_view = MakePerspectiveResolvedView(0.001F);
  oxygen::vortex::PreparedViewShadowInput input {};
  input.resolved_view
    = oxygen::observer_ptr<const oxygen::ResolvedView> { &resolved_view };
  for (const float range : { 0.05F, 3.0F, 4096.0F }) {
    const auto lights = std::array {
      FrameLocalLightSelection {
        .source_node = {},
        .kind = LocalLightKind::kPoint,
        .position = { 0, 0, 0 },
        .range = range,
        .luminous_flux_lm = 100.0F,
        .flags = kLocalLightFlagCastsShadows,
        .shadow_bias = 0.5F,
      },
    };
    const auto records = PointShadowSetup {}.BuildPointRecords(input, lights,
      AllLightIndices(lights),
      {
        .surface = {},
        .surface_srv = oxygen::ShaderVisibleIndex { 13U },
        .resolution = { 1024U, 1024U },
        .shadow_count = 1U,
      });
    ASSERT_EQ(records.size(), 1U);
    const auto& record = records.front();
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
  EXPECT_TRUE(selection.local_lights.empty());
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

  auto ProduceMap(ConventionalShadowTargetAllocator& allocator,
    oxygen::ViewId view, oxygen::scene::NodeHandle source, uint32_t resolution)
    -> std::shared_ptr<oxygen::vortex::shadows::internal::ShadowMapOwner>
  {
    using oxygen::vortex::shadows::internal::AttachShadowUse;
    using oxygen::vortex::shadows::internal::LocalShadowRequest;
    using oxygen::vortex::shadows::internal::PrepareLocalShadowRequest;
    using oxygen::vortex::shadows::internal::ShadowUseMode;
    auto light = FrameLocalLightSelection {
      .source_node = source,
      .range = 5,
      .luminous_flux_lm = 100,
      .flags = kLocalLightFlagCastsShadows,
    };
    oxygen::vortex::PreparedViewShadowInput input {
      .view_id = view,
      .scene_generation = 1,
      .shadow_caster_dependencies = {},
      .shadow_dependencies_available = true,
      .prepared_scene = {},
      .resolved_view = {},
      .draw_frame_slot = oxygen::ShaderVisibleIndex { 41U },
      .composition_view = {},
    };
    LocalShadowRequest request;
    PrepareLocalShadowRequest(input, light, LightSelectionIndex { 0 },
      { .resolution = resolution, .strength = 1.0F }, request);
    auto acquired = allocator.AcquireLocalMap(view, request);
    if (!acquired.reused) {
      auto recording = graphics_->AcquireCommandRecorder(
        graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
        "Allocator writer", oxygen::graphics::SubmissionPolicy::kExplicit);
      AttachShadowUse(acquired.owner->version, ShadowUseMode::kWrite,
        *recording, graphics_->GetResourceRegistry());
      recording->RequireResourceStateFinal(
        *acquired.owner->version->slot->backing->texture,
        oxygen::graphics::ResourceStates::kShaderResource);
      if (!recording.Submit()) {
        throw std::runtime_error("Test writer rejected");
      }
    }
    acquired.Commit();
    return acquired.owner;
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
  service.OnFrameStart(sequence, oxygen::frame::Slot { 0U });
  auto resolved_view = MakePerspectiveResolvedView();
  auto selection = FrameLightSelection {};
  selection.scene_generation = 0x200000005ULL;
  selection.selection_epoch = 0x300000007ULL;
  selection.directional_lights = { FrameDirectionalLightSelection {} };
  selection.directional_lights.front().shadow_flags
    = kDirectionalLightShadowFlagCastsShadows;
  selection.directional_lights.front().cascade_count = 2U;
  selection.directional_lights.front().illuminance_lux = 100.0F;
  selection.local_lights = {
    FrameLocalLightSelection {
      .source_node = {},
      .kind = oxygen::vortex::LocalLightKind::kSpot,
      .range = 12.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
    FrameLocalLightSelection {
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
      .shadow_caster_dependencies = {},
      .lighting_bindings = oxygen::observer_ptr { &lighting },
      .prepared_scene = {},
      .resolved_view = oxygen::observer_ptr { &resolved_view },
      .draw_frame_slot = oxygen::ShaderVisibleIndex { 41U },
      .composition_view = {},
    },
  };
  service.RenderShadowDepths({
    .frame_light_set = &selection,
    .active_views = views,
    .preparation_views = {},
  });
  const auto data = service.InspectShadowData(views.front().view_id);
  ASSERT_NE(data, nullptr);
  EXPECT_TRUE(service.ResolveShadowFrameSlot(views.front().view_id).IsValid());
  EXPECT_TRUE(data->bindings.directional_records_srv.IsValid());
  EXPECT_TRUE(data->bindings.cascade_records_srv.IsValid());
  EXPECT_TRUE(data->bindings.projected_local_records_srv.IsValid());
  EXPECT_TRUE(data->bindings.cube_local_records_srv.IsValid());
  EXPECT_EQ(data->bindings.directional_record_count, 1U);
  EXPECT_EQ(data->bindings.cascade_record_count, 2U);
  EXPECT_EQ(data->bindings.projected_local_record_count, 1U);
  EXPECT_EQ(data->bindings.cube_local_record_count, 1U);
  EXPECT_EQ(
    data->bindings.scene_generation, (std::array<std::uint32_t, 2> { 5U, 2U }));
  EXPECT_EQ(data->bindings.selection_revision,
    (std::array<std::uint32_t, 2> { 7U, 3U }));
  EXPECT_EQ(
    data->bindings.frame_sequence, (std::array<std::uint32_t, 2> { 3U, 1U }));
  EXPECT_EQ(data->bindings.view_generation, lighting.view_generation);
  EXPECT_EQ(data->bindings.view_status_srv, lighting.build_status_srv);
  EXPECT_EQ(data->projected_local_records.front().selection_index,
    oxygen::vortex::LightSelectionIndex { 0U });
  EXPECT_EQ(data->cube_local_records.front().selection_index,
    oxygen::vortex::LightSelectionIndex { 1U });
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
  auto selection = FrameLightSelection {};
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
    .active_views = views,
    .preparation_views = {},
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
  auto selection = FrameLightSelection {};
  selection.directional_lights = { FrameDirectionalLightSelection {} };
  selection.directional_lights.front().shadow_flags
    = kDirectionalLightShadowFlagCastsShadows;
  selection.directional_lights.front().cascade_count = 2U;
  const auto views = std::array {
    oxygen::vortex::PreparedViewShadowInput {
      .view_id = oxygen::ViewId { 17U },
      .shadow_caster_dependencies = {},
      .prepared_scene = {},
      .resolved_view = oxygen::observer_ptr { &resolved_view },
      .draw_frame_slot = oxygen::ShaderVisibleIndex { 41U },
      .composition_view = {},
    },
  };
  service.RenderShadowDepths({
    .frame_light_set = &selection,
    .active_views = views,
    .preparation_views = {},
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
  auto selection = FrameLightSelection {};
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
    .active_views = views,
    .preparation_views = {},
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

NOLINT_TEST(ShadowServiceSurfaceTest,
  SpotShadowSetupPublishesOnlyShadowCastingSpotLightsInSelectionOrder)
{
  auto resolved_view = MakePerspectiveResolvedView();
  auto view_input = oxygen::vortex::PreparedViewShadowInput {};
  view_input.view_id = oxygen::ViewId {
    4U,
  };
  view_input.resolved_view = oxygen::observer_ptr<const oxygen::ResolvedView> {
    &resolved_view,
  };
  const auto allocation = ConventionalShadowTargetAllocator::SpotAllocation {
    .surface = {}, .surface_srv = oxygen::ShaderVisibleIndex { 9U, },
    .resolution = glm::uvec2 { 1024U, 1024U, },
    .shadow_count = 2U,
  };
  const auto local_lights = std::array {
    FrameLocalLightSelection {
      .source_node = {}, .kind = oxygen::vortex::LocalLightKind::kPoint,
      .flags = kLocalLightFlagCastsShadows,
    },
    FrameLocalLightSelection {
      .source_node = {}, .kind = oxygen::vortex::LocalLightKind::kSpot,
      .position = glm::vec3 { 0.0F, 4.0F, 3.0F, },
      .range = 12.0F,
      .luminous_flux_lm = 100.0F,
      .direction = glm::vec3 { 0.0F, -1.0F, -0.5F, },
      .outer_cone_half_angle_radians = std::acos(0.75F),
      .flags = kLocalLightFlagCastsShadows,
      .shadow_bias = 0.5F,
      .shadow_normal_bias = 0.03F,
    },
    FrameLocalLightSelection {
      .source_node = {}, .kind = oxygen::vortex::LocalLightKind::kSpot,
      .position = glm::vec3 { 2.0F, 0.0F, 5.0F, },
      .range = 8.0F,
      .direction = glm::vec3 { -1.0F, 0.0F, -0.25F, },
      .outer_cone_half_angle_radians = std::acos(0.6F),
      .flags = 0U,
    },
  };

  const auto bindings = SpotShadowSetup {}.BuildSpotRecords(view_input,
    std::span(local_lights), AllLightIndices(local_lights), allocation);

  EXPECT_EQ(bindings.size(), 1U);
  EXPECT_EQ(
    bindings.at(0).selection_index, oxygen::vortex::LightSelectionIndex { 1U });
  EXPECT_EQ(
    bindings.at(0).array_layer, oxygen::vortex::ShadowArrayLayer { 0U });
  EXPECT_EQ(bindings.at(0).surface_srv, allocation.surface_srv);
  EXPECT_FLOAT_EQ(bindings.at(0).far_plane_m, 12.0F);
  EXPECT_GT(bindings.at(0).depth_bias, 0.0F);
  EXPECT_FLOAT_EQ(bindings.at(0).normal_bias_m, 0.03F);
}

NOLINT_TEST(ShadowServiceSurfaceTest,
  SpotShadowLinearDepthLeavesValidationCastersInsideDepthRangeAfterBias)
{
  auto resolved_view = MakePerspectiveResolvedView();
  auto view_input = oxygen::vortex::PreparedViewShadowInput {};
  view_input.view_id = oxygen::ViewId {
    5U,
  };
  view_input.resolved_view = oxygen::observer_ptr<const oxygen::ResolvedView> {
    &resolved_view,
  };
  const auto allocation = ConventionalShadowTargetAllocator::SpotAllocation {
    .surface = {}, .surface_srv = oxygen::ShaderVisibleIndex { 11U, },
    .resolution = glm::uvec2 { 2048U, 2048U, },
    .shadow_count = 1U,
  };
  const auto direction = glm::normalize(glm::vec3 {
    0.506013870F,
    0.574625850F,
    -0.643237948F,
  });
  const auto local_lights = std::array {
    FrameLocalLightSelection {
      .source_node = {}, .kind = oxygen::vortex::LocalLightKind::kSpot,
      .position = glm::vec3 { -2.8F, -3.2F, 4.2F, },
      .range = 9.0F,
      .luminous_flux_lm = 100.0F,
      .direction = direction,
      .outer_cone_half_angle_radians = 0.68F,
      .flags = kLocalLightFlagCastsShadows,
      .shadow_bias = 0.1F,
      .shadow_normal_bias = 0.02F,
    },
  };

  const auto bindings = SpotShadowSetup {}.BuildSpotRecords(view_input,
    std::span(local_lights), AllLightIndices(local_lights), allocation);

  ASSERT_EQ(bindings.size(), 1U);
  const auto& spot = bindings.at(0);
  const auto caster_center = glm::vec3 {
    0.0F,
    0.0F,
    0.5F,
  };
  const auto axial_distance = glm::dot(caster_center - spot.shadow_origin_ws,
    glm::normalize(local_lights.at(0).direction));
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

NOLINT_TEST(
  ShadowServiceSurfaceTest, ReferencesFollowRecordsRatherThanLightKindCounters)
{
  auto selection = FrameLightSelection {};
  selection.local_lights = {
    FrameLocalLightSelection {
      .source_node = {},
      .kind = LocalLightKind::kSpot,
      .range = 10.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
    FrameLocalLightSelection {},
    FrameLocalLightSelection {
      .source_node = {},
      .kind = LocalLightKind::kPoint,
      .range = 10.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
    FrameLocalLightSelection {
      .source_node = {},
      .kind = LocalLightKind::kSpot,
      .range = 10.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
  };
  auto data = ShadowFrameData {};
  // A spot uses a cube; cube record order deliberately differs from selection.
  data.cube_local_records = {
    CubeLocalShadowRecord {
      .surface_srv = oxygen::ShaderVisibleIndex { 19U },
      .first_array_layer = ShadowArrayLayer { 0U },
      .selection_index = LightSelectionIndex { 2U },
    },
    CubeLocalShadowRecord {
      .surface_srv = oxygen::ShaderVisibleIndex { 23U },
      .first_array_layer = ShadowArrayLayer { 0U },
      .selection_index = LightSelectionIndex { 0U },
    },
  };
  data.projected_local_records = {
    ProjectedLocalShadowRecord {
      .surface_srv = oxygen::ShaderVisibleIndex { 29U },
      .array_layer = ShadowArrayLayer { 0U },
      .selection_index = LightSelectionIndex { 3U },
    },
  };
  ASSERT_TRUE(
    oxygen::vortex::shadows::internal::BuildShadowReferences(selection, data));
  ASSERT_EQ(data.local_shadow_references.size(), 4U);
  EXPECT_EQ(data.local_shadow_references.at(0).projection_kind,
    kShadowProjectionLocalCube);
  EXPECT_EQ(
    data.local_shadow_references.at(0).record_index, ShadowRecordIndex { 1U });
  EXPECT_EQ(data.local_shadow_references.at(1).coverage_state,
    kShadowCoverageNoRequest);
  EXPECT_EQ(data.local_shadow_references.at(1).selection_index,
    LightSelectionIndex { 1U });
  EXPECT_EQ(
    data.local_shadow_references.at(1).record_index, kInvalidShadowRecordIndex);
  EXPECT_EQ(
    data.local_shadow_references.at(2).record_index, ShadowRecordIndex { 0U });
  EXPECT_EQ(data.local_shadow_references.at(3).projection_kind,
    kShadowProjectionLocalProjected2D);
  EXPECT_EQ(
    data.local_shadow_references.at(3).record_index, ShadowRecordIndex { 0U });

  data.local_shadow_references.clear();
  data.projected_local_records.front().selection_index
    = LightSelectionIndex { 0U };
  const auto duplicate
    = oxygen::vortex::shadows::internal::BuildShadowReferences(selection, data);
  ASSERT_FALSE(duplicate);
  EXPECT_EQ(duplicate.error().selection_index, LightSelectionIndex { 0U });
  EXPECT_TRUE(data.local_shadow_references.empty());
}

NOLINT_TEST(
  ShadowServiceSurfaceTest, MissingRequiredShadowFailsButZeroInfluenceDoesNot)
{
  auto selection = FrameLightSelection {};
  selection.local_lights = {
    FrameLocalLightSelection {
      .source_node = {},
      .range = 10.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
  };
  auto data = ShadowFrameData {};
  const auto missing
    = oxygen::vortex::shadows::internal::BuildShadowReferences(selection, data);
  ASSERT_FALSE(missing);
  EXPECT_EQ(missing.error().error, LightingPreparationError::kMissingShadow);
  EXPECT_EQ(missing.error().selection_index, LightSelectionIndex { 0U });
  EXPECT_TRUE(data.local_shadow_references.empty());
  selection.local_lights.front().range = 0.0F;
  ASSERT_TRUE(
    oxygen::vortex::shadows::internal::BuildShadowReferences(selection, data));
  EXPECT_EQ(data.local_shadow_references.front().coverage_state,
    kShadowCoverageNoInfluence);
  EXPECT_EQ(data.local_shadow_references.front().record_index,
    kInvalidShadowRecordIndex);
  selection.local_lights.front().range = 10.0F;
  selection.local_lights.front().luminous_flux_lm = 0.0F;
  ASSERT_TRUE(
    oxygen::vortex::shadows::internal::BuildShadowReferences(selection, data));
  EXPECT_EQ(data.local_shadow_references.front().coverage_state,
    kShadowCoverageNoInfluence);
}

NOLINT_TEST_F(
  ShadowServiceBehaviorTest, FifthPointMapPublishesCompleteSelection)
{
  auto service = ShadowService(*renderer_);
  service.OnFrameStart(
    oxygen::frame::SequenceNumber { 1U }, oxygen::frame::Slot { 0U });
  auto resolved_view = MakePerspectiveResolvedView();
  auto selection = FrameLightSelection {};
  selection.local_lights.resize(5U,
    FrameLocalLightSelection {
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
  service.RenderShadowDepths({
    .frame_light_set = &selection,
    .active_views = views,
    .preparation_views = {},
  });
  const auto data = service.InspectShadowData(input.view_id);
  ASSERT_NE(data, nullptr);
  EXPECT_EQ(data->cube_local_records.size(), 5U);
  EXPECT_EQ(data->local_shadow_references.size(), 5U);
  EXPECT_TRUE(service.ResolveShadowFrameSlot(input.view_id).IsValid());
  EXPECT_EQ(service.GetLastRenderState().published_view_count, 1U);
}

NOLINT_TEST(ShadowServiceSurfaceTest, EligibilityAndReferencesAgreeForView)
{
  auto view = MakePerspectiveResolvedView();
  auto selection = FrameLightSelection {};
  selection.local_lights = {
    FrameLocalLightSelection {
      .source_node = {},
      .position = { 100.0F, 0.0F, -2.0F },
      .range = 1.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
    FrameLocalLightSelection {
      .source_node = {},
      .range = 10.0F,
      .color = glm::vec3 { 0.0F },
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
    FrameLocalLightSelection {
      .source_node = {},
      .range = 10.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
  };
  auto data = ShadowFrameData {};
  ASSERT_TRUE(oxygen::vortex::shadows::internal::BuildShadowReferences(
    selection, data, &view));
  for (std::size_t i = 0; i < selection.local_lights.size(); ++i) {
    EXPECT_FALSE(oxygen::vortex::shadows::internal::HasLocalShadowInfluence(
      selection.local_lights.at(i), &view));
    EXPECT_EQ(data.local_shadow_references.at(i).coverage_state,
      kShadowCoverageNoInfluence);
  }
  // The source is behind the eye, but its influence reaches visible receivers.
  auto& light = selection.local_lights.front();
  light.position = { 0.0F, 0.0F, 1.0F };
  light.range = 3.0F;
  EXPECT_TRUE(
    oxygen::vortex::shadows::internal::HasLocalShadowInfluence(light, &view));
}

NOLINT_TEST_F(ShadowServiceBehaviorTest,
  LocalMapsPreserveResolutionAndSourceIdentityAcrossSelectionOrder)
{
  auto service = ShadowService(*renderer_);
  auto view = MakePerspectiveResolvedView();
  auto selection = FrameLightSelection {};
  selection.scene_generation = 12U;
  selection.local_lights = {
    FrameLocalLightSelection {
      .source_node = oxygen::scene::NodeHandle { 8U, 1U },
      .range = 10.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
      .shadow_resolution_hint = oxygen::scene::ShadowResolutionHint::kLow,
    },
    FrameLocalLightSelection {
      .source_node = oxygen::scene::NodeHandle { 3U, 1U },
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
  service.OnFrameStart(
    oxygen::frame::SequenceNumber { 1U }, oxygen::frame::Slot { 0U });
  service.RenderShadowDepths({
    .frame_light_set = &selection,
    .active_views = inputs,
    .preparation_views = {},
  });
  auto surfaces = service.InspectPointShadowSurfaces(input.view_id);
  ASSERT_EQ(surfaces.size(), 2U);
  EXPECT_EQ(surfaces.front()->GetDescriptor().width, 512U);
  EXPECT_EQ(surfaces.back()->GetDescriptor().width, 2048U);
  EXPECT_EQ(surfaces.front()->GetDescriptor().format, oxygen::Format::kDepth32);
  EXPECT_EQ(surfaces.back()->GetDescriptor().format, oxygen::Format::kDepth32);
  const auto first
    = service.InspectShadowData(input.view_id)->cube_local_records;
  std::swap(selection.local_lights.at(0), selection.local_lights.at(1));
  service.OnFrameStart(
    oxygen::frame::SequenceNumber { 2U }, oxygen::frame::Slot { 1U });
  service.RenderShadowDepths({
    .frame_light_set = &selection,
    .active_views = inputs,
    .preparation_views = {},
  });
  const auto& second
    = service.InspectShadowData(input.view_id)->cube_local_records;
  ASSERT_EQ(second.size(), 2U);
  EXPECT_EQ(second.at(0).surface_srv, first.at(1).surface_srv);
  EXPECT_EQ(second.at(1).surface_srv, first.at(0).surface_srv);
  EXPECT_EQ(second.at(0).selection_index, LightSelectionIndex { 0U });
  EXPECT_EQ(second.at(1).selection_index, LightSelectionIndex { 1U });
}

NOLINT_TEST_F(
  ShadowServiceBehaviorTest, CacheDetectsEnteringCasterWithoutReuseSubmission)
{
  auto service = ShadowService(*renderer_);
  auto view = MakePerspectiveResolvedView();
  auto selection = FrameLightSelection {};
  selection.scene_generation = 19U;
  selection.local_lights = {
    FrameLocalLightSelection {
      .source_node = oxygen::scene::NodeHandle { 3U, 1U },
      .range = 5.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
  };
  selection.local_lights.push_back(selection.local_lights.front());
  selection.local_lights.back().source_node
    = oxygen::scene::NodeHandle { 4U, 1U };
  selection.local_lights.back().position.x = 5.0F;
  auto casters = std::vector {
    ShadowCaster {
      .record = {
        .node = oxygen::scene::NodeHandle { 7U, 1U },
        .state = { oxygen::vortex::PassMaskBit::kMasked },
      },
      .sphere = { -4.0F, 0.0F, -20.0F, 0.25F },
    },
  };
  auto& caster = casters.at(0).record;
  const auto move_to = [&](const float z) -> void {
    casters.at(0).sphere.z = z;
    caster.place = oxygen::scene::PlaceRevision { caster.place.get() + 1U };
  };
  const auto runs = std::array { MakeRun(1U, caster.state) };
  auto frame = oxygen::vortex::PreparedSceneFrame {};
  frame.opaque_runs = runs;
  const auto inputs = std::array {
    oxygen::vortex::PreparedViewShadowInput {
      .view_id = oxygen::ViewId { 24U },
      .shadow_caster_dependencies = {},
      .prepared_scene = oxygen::observer_ptr { &frame },
      .resolved_view = oxygen::observer_ptr { &view },
      .draw_frame_slot = oxygen::ShaderVisibleIndex { 41U },
      .composition_view = {},
    },
  };
  // The fake graphics creates fake queues.
  auto* queue = static_cast<oxygen::vortex::testing::FakeCommandQueue*>(
    graphics_->GetCommandQueue(oxygen::graphics::QueueRole::kGraphics).get());
  queue->SetAutoComplete(false);
  const auto render = [&](const std::uint32_t number) -> void {
    frame.shadow_casters
      = std::make_shared<const std::vector<ShadowCaster>>(casters);
    service.OnFrameStart(oxygen::frame::SequenceNumber { number },
      oxygen::frame::Slot { number % 3U });
    service.RenderShadowDepths({
      .frame_light_set = &selection,
      .active_views = inputs,
      .preparation_views = {},
    });
  };
  render(1U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 2U);
  // The GPU gets each caster for each face, and leaves out what is not seen.
  EXPECT_EQ(service.GetLastRenderState().submitted_draw_count, 12U);
  const auto submitted = queue->submitted_batches;
  EXPECT_EQ(submitted, 1U); // both maps in one job
  {
    const auto diagnostic = service.InspectLocalSharing();
    EXPECT_EQ(diagnostic.aliases, 2U);
    EXPECT_EQ(diagnostic.live_versions, 2U);
    EXPECT_EQ(diagnostic.cache_misses, 2U);
    EXPECT_EQ(diagnostic.first_allocations, 2U);
    ASSERT_EQ(diagnostic.backings.size(), 1U);
    EXPECT_FALSE(diagnostic.backings.front().closing);
  }
  render(2U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 0U);
  EXPECT_EQ(queue->submitted_batches, submitted);
  EXPECT_EQ(service.InspectLocalSharing().cache_hits, 2U);
  EXPECT_EQ(queue->InspectSubmissionCounters().completion_signals, 1U);
  EXPECT_EQ(queue->InspectSubmissionCounters().dependency_waits, 0U);
  EXPECT_TRUE(queue->submitted_actions
      .empty()); // no shadow self-waits or reserved signals
  move_to(-2.0F);
  render(3U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 1U);
  EXPECT_GT(service.GetLastRenderState().submitted_draw_count, 0U);
  // The order of the lamps must not invalidate either map, including maps
  // sharing one surface.
  std::swap(selection.local_lights.at(0), selection.local_lights.at(1));
  render(4U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 0U);
  // Its holes get another texture.
  caster.material_revision = MaterialRevision { 2U };
  graphics_->SetFailSubmission(true);
  render(5U);
  EXPECT_EQ(service.InspectShadowData(inputs.at(0).view_id), nullptr);
  graphics_->SetFailSubmission(false);
  render(6U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 1U);
  EXPECT_NE(service.InspectShadowData(inputs.at(0).view_id), nullptr);
  move_to(-20.0F);
  render(7U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 1U);
  render(8U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 0U);
  auto added = selection.local_lights.back();
  added.source_node = oxygen::scene::NodeHandle { 1U, 1U };
  selection.local_lights.insert(selection.local_lights.begin(), added);
  render(9U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 1U);
  selection.local_lights.erase(selection.local_lights.begin());
  render(10U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 0U);
  selection.local_lights.front().position.x = 10000.0F;
  render(11U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 0U);
  selection.local_lights.front().position.x = 5.0F;
  render(12U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 0U);
  // Both maps leave camera coverage while caster content is replaced in place.
  move_to(-2.0F);
  render(13U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 1U);
  render(14U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 0U);
  auto away_params = oxygen::ResolvedView::Params {};
  away_params.view_config.viewport = view.Viewport();
  away_params.proj_matrix = view.StableProjectionMatrix();
  away_params.view_matrix
    = glm::translate(glm::mat4 { 1.0F }, glm::vec3 { -10000.0F, 0.0F, 0.0F });
  away_params.near_plane = 0.1F;
  away_params.far_plane = 100.0F;
  view = oxygen::ResolvedView(away_params);
  render(15U);
  EXPECT_TRUE(service.InspectPointShadowSurfaces(inputs.at(0).view_id).empty());
  caster.mesh_revision = MeshRevision { 2U };
  render(16U);
  view = MakePerspectiveResolvedView();
  render(17U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 1U);
  render(18U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 0U);
  caster.mesh_revision = MeshRevision { 3U };
  frame.preparation_revision = 1U;
  selection.selection_epoch = 1U;
  render(19U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 1U);
  render(19U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 0U);
  move_to(-2.01F);
  ++frame.preparation_revision; // Same frame, rebuilt offscreen snapshot.
  render(19U);
  EXPECT_EQ(service.GetLastRenderState().rendered_point_shadow_count, 1U);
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

NOLINT_TEST(ShadowQualityTest, QualityOmissionDoesNotBecomeMissingShadow)
{
  auto selection = FrameLightSelection {};
  selection.local_lights = {
    FrameLocalLightSelection {
      .source_node = {},
      .range = 10.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
  };
  auto data = ShadowFrameData {};
  data.local_quality_omissions = { LightSelectionIndex { 0U } };
  ASSERT_TRUE(
    oxygen::vortex::shadows::internal::BuildShadowReferences(selection, data));
  EXPECT_EQ(data.local_shadow_references.at(0).coverage_state,
    oxygen::vortex::kShadowCoverageQualityOmitted);
  EXPECT_EQ(
    data.local_shadow_references.at(0).record_index, kInvalidShadowRecordIndex);
  data.local_quality_omissions.clear();
  EXPECT_FALSE(
    oxygen::vortex::shadows::internal::BuildShadowReferences(selection, data));
}

NOLINT_TEST_F(
  ShadowServiceBehaviorTest, NewChunkDoesNotReplaceExistingPointArray)
{
  auto allocator = ConventionalShadowTargetAllocator(*renderer_);
  allocator.OnFrameStart(
    oxygen::frame::SequenceNumber { 1 }, oxygen::frame::Slot { 0 });
  const auto view = oxygen::ViewId { 23 };
  const auto first
    = ProduceMap(allocator, view, oxygen::scene::NodeHandle { 1, 1 }, 1024);
  const auto second
    = ProduceMap(allocator, view, oxygen::scene::NodeHandle { 2, 1 }, 1024);
  const auto third
    = ProduceMap(allocator, view, oxygen::scene::NodeHandle { 3, 1 }, 1024);
  EXPECT_EQ(first->version->slot->backing, second->version->slot->backing);
  EXPECT_NE(first->version->slot->backing, third->version->slot->backing);
  EXPECT_EQ(
    first->version->slot->backing->texture->GetDescriptor().array_size, 12U);
  EXPECT_EQ(
    third->version->slot->backing->texture->GetDescriptor().array_size, 12U);
  const auto reused
    = ProduceMap(allocator, view, oxygen::scene::NodeHandle { 1, 1 }, 1024);
  EXPECT_EQ(reused, first);
}

NOLINT_TEST_F(ShadowServiceBehaviorTest,
  NexusSlotsRetireBeforeActualGpuCompletionAndRecycleAfterIt)
{
  auto allocator = ConventionalShadowTargetAllocator(*renderer_);
  const auto view = oxygen::ViewId { 71 };
  // The fake graphics creates fake queues.
  auto* queue = static_cast<oxygen::vortex::testing::FakeCommandQueue*>(
    graphics_->GetCommandQueue(oxygen::graphics::QueueRole::kGraphics).get());
  queue->SetAutoComplete(false);
  allocator.OnFrameStart(
    oxygen::frame::SequenceNumber { 1 }, oxygen::frame::Slot { 0 });
  auto first
    = ProduceMap(allocator, view, oxygen::scene::NodeHandle { 10, 1 }, 512);
  auto survivor
    = ProduceMap(allocator, view, oxygen::scene::NodeHandle { 11, 1 }, 512);
  const auto first_handle = first->version->slot->handle;
  const auto first_offset = first->version->slot->offset;
  if (!first->version->producer.has_value()) {
    FAIL() << "Expected the first map's producer receipt";
  }
  const auto receipt = *first->version->producer;
  const auto pool = first->version->slot->pool.lock();
  const auto backing = first->version->slot->backing;
  std::array lights {
    FrameLocalLightSelection {
      .source_node = oxygen::scene::NodeHandle { 11, 1 },
      .range = 5,
      .luminous_flux_lm = 100,
      .flags = kLocalLightFlagCastsShadows,
    },
  };
  allocator.RetainLocalSources(view, 1, lights);
  first.reset();
  EXPECT_FALSE(pool->reuse.IsHandleCurrent(first_handle));
  EXPECT_EQ(pool->reuse.GetTelemetrySnapshot().pending_count, 1U);
  const auto fresh
    = ProduceMap(allocator, view, oxygen::scene::NodeHandle { 12, 1 }, 512);
  EXPECT_NE(fresh->version->slot->handle.index, first_handle.index);
  queue->CompletePrivateThrough(receipt.Value());
  graphics_->PollCompletedUses();
  EXPECT_EQ(pool->reuse.GetTelemetrySnapshot().pending_count, 0U);
  const auto recycled
    = ProduceMap(allocator, view, oxygen::scene::NodeHandle { 13, 1 }, 512);
  EXPECT_EQ(recycled->version->slot->handle.index, first_handle.index);
  EXPECT_NE(
    recycled->version->slot->handle.generation, first_handle.generation);
  EXPECT_EQ(recycled->version->slot->offset, first_offset);
  EXPECT_EQ(recycled->version->slot->backing, backing);
  const auto survivor_again
    = ProduceMap(allocator, view, oxygen::scene::NodeHandle { 11, 1 }, 512);
  EXPECT_EQ(survivor_again, survivor);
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
  auto light = FrameLocalLightSelection {};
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
  auto selection = FrameLightSelection {};
  selection.scene_generation = 41U;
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
    FrameLocalLightSelection {
      .source_node = oxygen::scene::NodeHandle { 1U, 1U },
      .range = 5.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
    FrameLocalLightSelection {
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
      .shadow_caster_dependencies = {},
      .prepared_scene = {},
      .resolved_view = oxygen::observer_ptr { &view },
      .draw_frame_slot = oxygen::ShaderVisibleIndex { 41U },
      .composition_view = {},
    },
  };
  const auto render = [&](unsigned number) -> void {
    const auto slot = oxygen::frame::Slot { (number - 1U) % 3U };
    graphics_->PollCompletedUses();
    graphics_->GetDeferredReclaimer().OnBeginFrame(slot);
    service.OnFrameStart(oxygen::frame::SequenceNumber { number }, slot);
    service.RenderShadowDepths({
      .frame_light_set = &selection,
      .active_views = views,
      .preparation_views = {},
    });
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
  auto selection = FrameLightSelection {};
  selection.scene_generation = 42U;
  selection.local_lights = {
    FrameLocalLightSelection {
      .source_node = oxygen::scene::NodeHandle { 1U, 1U },
      .range = 5.0F,
      .luminous_flux_lm = 100.0F,
      .flags = kLocalLightFlagCastsShadows,
    },
    FrameLocalLightSelection {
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
  scene.shadow_casters
    = std::make_shared<const std::vector<ShadowCaster>>(std::vector {
      ShadowCaster { .sphere = { 0.0F, 0.0F, -1.0F, 0.1F } },
    });
  const auto views = std::array {
    oxygen::vortex::PreparedViewShadowInput {
      .view_id = oxygen::ViewId { 93U },
      .shadow_caster_dependencies = {},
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
      const auto slot = oxygen::frame::Slot { frame % 3U };
      graphics_->PollCompletedUses();
      graphics_->GetDeferredReclaimer().OnBeginFrame(slot);
      service.OnFrameStart(oxygen::frame::SequenceNumber { ++frame }, slot);
      service.RenderShadowDepths({
        .frame_light_set = &selection,
        .active_views = views,
        .preparation_views = {},
      });
      const auto data = service.InspectShadowData(views.at(0).view_id);
      ASSERT_NE(data, nullptr);
      ASSERT_EQ(data->cube_local_records.size(), 1U);
      ASSERT_EQ(data->projected_local_records.size(), 1U);
      const auto resolution
        = hint == oxygen::scene::ShadowResolutionHint::kLow ? 512U : 1024U;
      EXPECT_FLOAT_EQ(
        data->cube_local_records.at(0).inverse_resolution.x, 1.0F / resolution);
      EXPECT_FLOAT_EQ(data->projected_local_records.at(0).inverse_resolution.x,
        1.0F / resolution);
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
  [[nodiscard]] auto MakeQueueStrategy() const
    -> std::unique_ptr<oxygen::graphics::QueuesStrategy> override
  {
    return std::make_unique<ShadowTestQueues>();
  }
  void SetUp() override
  {
    ShadowServiceBehaviorTest::SetUp();
    selection.scene_generation = 77;
    selection.selection_epoch = 1;
    selection.local_lights = {
      FrameLocalLightSelection {
        .source_node = oxygen::scene::NodeHandle { 9, 1 },
        .range = 5,
        .luminous_flux_lm = 100,
        .flags = kLocalLightFlagCastsShadows,
        .shadow_resolution_hint = oxygen::scene::ShadowResolutionHint::kLow,
      },
    };
    for (size_t i = 0; i < scenes.size(); ++i) {
      casters.at(i) = {
        .record = { .node = oxygen::scene::NodeHandle { 7, 1 } },
        .sphere = glm::vec4(0, 0, -1, 0.1F),
      };
      scenes.at(i).preparation_revision = i + 1;
      scenes.at(i).opaque_runs = one_run;
      inputs.at(i) = {
        .view_id = oxygen::ViewId { static_cast<uint32_t>(101 + i) },
        .shadow_caster_dependencies = {},
        .prepared_scene = oxygen::observer_ptr { &scenes.at(i) },
        .resolved_view = oxygen::observer_ptr { &view },
        .draw_frame_slot = oxygen::ShaderVisibleIndex { 41U },
        .composition_view = {},
      };
    }
    PublishCasters();
    service = std::make_unique<ShadowService>(*renderer_);
  }
  void Render(uint64_t number,
    std::span<const oxygen::vortex::PreparedViewShadowInput> active = {})
  {
    if (number != frame) {
      graphics_->PollCompletedUses();
      service->OnFrameStart(oxygen::frame::SequenceNumber { number },
        oxygen::frame::Slot { static_cast<uint32_t>(number % 3) });
      frame = number;
    }
    service->RenderShadowDepths({
      .frame_light_set = &selection,
      .active_views = active.empty() ? std::span(inputs) : active,
      .preparation_views = inputs,
    });
  }
  [[nodiscard]] auto Record(size_t view_index) const -> CubeLocalShadowRecord
  {
    const auto data = service->InspectShadowData(inputs.at(view_index).view_id);
    if (!data || data->cube_local_records.empty()) {
      throw std::runtime_error("Missing test publication");
    }
    return data->cube_local_records.front();
  }
  //! Makes `count` lamps of the first one, all at its place.
  void MultiplyLamp(const uint32_t count)
  {
    const auto prototype = selection.local_lights.front();
    selection.local_lights.assign(count, prototype);
    for (uint32_t i = 0; i < count; ++i) {
      selection.local_lights.at(i).source_node
        = oxygen::scene::NodeHandle { 20 + i, 1 };
    }
  }
  //! Looks at the lamps from `distance` above them.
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
  //! How many lamps have a map of `resolution` in the view.
  [[nodiscard]] auto CountResolution(
    const oxygen::ViewId view_id, const float resolution) const -> size_t
  {
    const auto data = service->InspectShadowData(view_id);
    return data
      ? static_cast<size_t>(std::ranges::count_if(data->cube_local_records,
          [&](const auto& record) -> bool {
            return record.inverse_resolution.x == 1.0F / resolution;
          }))
      : 0U;
  }
  void PublishCasters()
  {
    for (size_t i = 0; i < scenes.size(); ++i) {
      scenes.at(i).shadow_casters
        = std::make_shared<const std::vector<ShadowCaster>>(1U, casters.at(i));
    }
  }
  void MutateCasters()
  {
    for (size_t i = 0; i < scenes.size(); ++i) {
      auto& revision = casters.at(i).record.mesh_revision;
      revision = oxygen::vortex::MeshRevision { revision.get() + 1U };
      scenes.at(i).preparation_revision += 2;
    }
    PublishCasters();
  }
  oxygen::ResolvedView view = MakePerspectiveResolvedView();
  std::array<DrawRun, 1> one_run { MakeRun(1U) };
  std::array<ShadowCaster, 2> casters;
  std::array<oxygen::vortex::PreparedSceneFrame, 2> scenes;
  std::array<oxygen::vortex::PreparedViewShadowInput, 2> inputs;
  FrameLightSelection selection;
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
  MutateCasters();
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
  MutateCasters();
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
  MutateCasters();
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
  casters.at(1).record.lod = oxygen::data::LodIndex { 1U };
  PublishCasters();
  Render(1);
  EXPECT_EQ(service->GetLastRenderState().rendered_point_shadow_count, 2U);
  EXPECT_TRUE(Record(0).surface_srv != Record(1).surface_srv
    || Record(0).first_array_layer != Record(1).first_array_layer);
  casters.at(1).record.lod = oxygen::data::LodIndex {};
  PublishCasters();
  scenes.at(1).preparation_revision += 2;
  Render(2);
  EXPECT_EQ(service->GetLastRenderState().rendered_point_shadow_count, 0U);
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
//! lamps or the casters.
NOLINT_TEST_F(ShadowSharingTest, ManyLampsAreDrawnWithTheCommandsOfFew)
{
  const auto runs = MakeRunOfEachPipeline(100U);
  scenes.front().opaque_runs = runs;
  const auto one_view = std::span { inputs }.first(1);
  // The fake graphics creates fake queues.
  auto* queue = static_cast<oxygen::vortex::testing::FakeCommandQueue*>(
    graphics_->GetCommandQueue(oxygen::graphics::QueueRole::kGraphics).get());
  LookFrom(15.0F);
  auto number = uint64_t { 0 };
  for (const auto lamps : { 8U, 144U }) {
    SCOPED_TRACE(lamps);
    MultiplyLamp(lamps);
    Render(++number, one_view);
    const auto find_surfaces = [&] -> auto {
      return std::ranges::to<std::vector>(
        service->InspectPointShadowSurfaces(one_view.front().view_id));
    };
    const auto surfaces = find_surfaces();
    for (auto repeat = 0U; repeat < 3U; ++repeat) {
      MutateCasters();
      const auto submissions = queue->submitted_batches;
      graphics_->indirect_log_.draws.clear();
      Render(++number, one_view);
      EXPECT_EQ(
        service->GetLastRenderState().rendered_point_shadow_count, lamps);
      EXPECT_EQ(queue->submitted_batches, submissions + 1U);
      EXPECT_EQ(
        graphics_->indirect_log_.draws.size(), surfaces.size() * runs.size());
      EXPECT_EQ(find_surfaces(), surfaces);
    }
  }
}
NOLINT_TEST_F(ShadowSharingTest, FewSidesAreDrawnWhenOnlyTheCameraMoves)
{
  constexpr auto kLamps = 100U;
  constexpr auto kLampsPerFrame = 2U; // twelve sides
  constexpr auto kFramesToRefine = kLamps / kLampsPerFrame;
  MultiplyLamp(kLamps);
  LookFrom(15.0F);
  Render(1);
  EXPECT_EQ(CountResolution(inputs.at(0).view_id, 64.0F), kLamps);
  EXPECT_EQ(CountResolution(inputs.at(1).view_id, 64.0F), kLamps);
  LookFrom(9.0F);
  for (auto i = 1U; i <= kFramesToRefine; ++i) {
    SCOPED_TRACE(i);
    Render(1 + i);
    EXPECT_EQ(service->GetLastRenderState().rendered_point_shadow_count,
      kLampsPerFrame);
    // Those who wait keep a map that is right.
    EXPECT_EQ(
      CountResolution(inputs.at(0).view_id, 128.0F), i * kLampsPerFrame);
    EXPECT_EQ(CountResolution(inputs.at(0).view_id, 64.0F),
      kLamps - (i * kLampsPerFrame));
  }
  // The other view gets the same maps, and nothing is drawn for it.
  Render(2 + kFramesToRefine);
  EXPECT_EQ(service->GetLastRenderState().rendered_point_shadow_count, 0U);
  EXPECT_EQ(CountResolution(inputs.at(1).view_id, 128.0F), kLamps);
}
NOLINT_TEST_F(ShadowSharingTest, LostJobLeavesNoMapAndTheNextFrameDrawsAll)
{
  constexpr auto kLamps = 20U;
  MultiplyLamp(kLamps);
  LookFrom(15.0F);
  Render(1);
  MutateCasters();
  graphics_->SetFailSubmission(true);
  Render(2);
  EXPECT_EQ(service->InspectShadowData(inputs.at(0).view_id), nullptr);
  EXPECT_EQ(service->InspectShadowData(inputs.at(1).view_id), nullptr);
  graphics_->SetFailSubmission(false);
  Render(3);
  EXPECT_EQ(service->GetLastRenderState().rendered_point_shadow_count, kLamps);
  EXPECT_EQ(CountResolution(inputs.at(0).view_id, 64.0F), kLamps);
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
  MutateCasters();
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
  const auto& a = *service->InspectShadowData(inputs.at(0).view_id);
  const auto& b = *service->InspectShadowData(inputs.at(1).view_id);
  ASSERT_EQ(a.cube_local_records.size(), 2U);
  ASSERT_EQ(b.cube_local_records.size(), 2U);
  const auto find_shared
    = [](const auto& data) -> const CubeLocalShadowRecord& {
    return *std::ranges::find(data.cube_local_records,
      LightSelectionIndex { 1 }, &CubeLocalShadowRecord::selection_index);
  };
  EXPECT_EQ(find_shared(a).surface_srv, find_shared(b).surface_srv);
  EXPECT_EQ(find_shared(a).first_array_layer, find_shared(b).first_array_layer);
  EXPECT_EQ(a.local_shadow_references.at(2).coverage_state,
    oxygen::vortex::kShadowCoverageNoInfluence);
  EXPECT_EQ(b.local_shadow_references.at(0).coverage_state,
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
