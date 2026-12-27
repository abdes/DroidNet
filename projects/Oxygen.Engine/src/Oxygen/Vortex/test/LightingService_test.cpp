//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Config/RendererConfig.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewHelpers.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Lighting/Internal/LightGridBuilder.h>
#include <Oxygen/Vortex/Lighting/LightingService.h>
#include <Oxygen/Vortex/Lighting/Types/DirectionalLightForwardData.h>
#include <Oxygen/Vortex/Lighting/Types/FrameLightingInputs.h>
#include <Oxygen/Vortex/Lighting/Types/LightGridMetadata.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/RendererCapability.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Shadows/Types/ShadowFrameData.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightingFrameBindings.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Upload/StagingProvider.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fixtures/LitScene.h>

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
using oxygen::ResolvedView;
using oxygen::ViewPort;
using oxygen::vortex::DirectionalLightForwardData;
using oxygen::vortex::FrameDirectionalLightSelection;
using oxygen::vortex::FrameLightingInputs;
using oxygen::vortex::FrameLightSelection;
using oxygen::vortex::LightingFrameBindings;
using oxygen::vortex::LightingService;
using oxygen::vortex::PreparedViewLightingInput;
using oxygen::vortex::Renderer;
using oxygen::vortex::RendererCapabilityFamily;
using oxygen::vortex::testing::FakeGraphics;
using oxygen::vortex::testing::LitScene;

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

auto MakeResolvedView(const float width, const float height) -> ResolvedView
{
  auto params = ResolvedView::Params {};
  params.view_config.viewport = ViewPort {
    .top_left_x = 0.0F,
    .top_left_y = 0.0F,
    .width = width,
    .height = height,
    .min_depth = 0.0F,
    .max_depth = 1.0F,
  };
  params.view_matrix = glm::mat4(1.0F);
  params.proj_matrix = glm::mat4(1.0F);
  params.near_plane = 0.1F;
  params.far_plane = 1000.0F;
  return ResolvedView(params);
}

NOLINT_TEST(LightingServiceSurfaceTest,
  LightingFrameBindingsExposeDirectionalAndClusterPublicationFields)
{
  auto bindings = LightingFrameBindings {};

  EXPECT_EQ(bindings.local_records_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.local_indices_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.grid_metadata_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.cluster_ranges_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.directional_records_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.directional_count, 0U);
  EXPECT_EQ(bindings.local_count, 0U);
  EXPECT_EQ(
    bindings.publication_state, oxygen::vortex::kLightingPublicationDisabled);
  EXPECT_EQ(bindings.build_status_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.local_shadow_map_srv, kInvalidShaderVisibleIndex);
  const auto directional = DirectionalLightForwardData {};
  EXPECT_EQ(directional.atmosphere_light_slot,
    oxygen::vortex::kInvalidAtmosphereLightIndex);
  EXPECT_EQ(directional.ground_transmittance_rgb, glm::vec3 { 1.0F });
}

NOLINT_TEST(LightingServiceSurfaceTest,
  FrameLightSelectionCarriesSharedDirectionalLightAuthority)
{
  auto selection = FrameLightSelection {};
  selection.selection_epoch = 77U;
  selection.directional_lights = { FrameDirectionalLightSelection{ .source_node = {},
    .direction = glm::vec3 { 0.0F, -1.0F, 0.0F, },
    .color = glm::vec3 { 1.0F, 0.9F, 0.8F, },
    .illuminance_lux = 1200.0F,
    .transmittance_toward_sun_rgb = glm::vec3 { 0.4F, 0.5F, 0.6F, },
    .atmosphere_light_slot = 0U,
    .atmosphere_mode_flags
    = oxygen::vortex::kDirectionalLightAtmosphereModeFlagAuthority
      | oxygen::vortex::
        kDirectionalLightAtmosphereModeFlagHasBakedGroundTransmittance,
  }, };
  if (selection.directional_lights.empty()) {

    FAIL() << "Expected a selected directional light";
  }
  EXPECT_EQ(selection.selection_epoch, 77U);
  EXPECT_EQ(selection.directional_lights.front().illuminance_lux, 1200.0F);
  EXPECT_EQ(selection.directional_lights.front().atmosphere_light_slot, 0U);
  EXPECT_EQ(selection.directional_lights.front().transmittance_toward_sun_rgb,
    glm::vec3(0.4F, 0.5F, 0.6F));
}

NOLINT_TEST(
  LightingServiceSurfaceTest, LightingServiceIsANonPlaceholderSubsystemSurface)
{
  EXPECT_TRUE((std::is_class_v<oxygen::vortex::LightingService>));
  EXPECT_TRUE((std::is_destructible_v<oxygen::vortex::LightingService>));
  EXPECT_TRUE((std::is_standard_layout_v<DirectionalLightForwardData>));
}

class LightingServiceBehaviorTest : public ::testing::Test {
protected:
  void SetUp() override
  {
    graphics_ = std::make_shared<FakeGraphics>();
    graphics_->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
    renderer_ = MakeRenderer(graphics_);
  }

  //! The memory for uploads starts with the renderer, and then the service.
  auto StartFrame(LightingService& service,
    const oxygen::frame::SequenceNumber sequence) const -> void
  {
    const auto slot = oxygen::frame::Slot {
      static_cast<std::uint32_t>(
        sequence.get() % oxygen::frame::kFramesInFlight.get()),
    };
    renderer_->GetStagingProvider().NotifyFrameStart(
      oxygen::vortex::internal::RendererTagFactory::Get(), sequence, slot);
    service.OnFrameStart(sequence, slot);
  }

  //! Has the local lights of the scene lit, as they are now.
  static auto Select(LightingService& service, const LitScene& scene,
    FrameLightSelection& selection) -> void
  {
    scene.Get().Update();
    selection.scene_generation = scene.Generation();
    std::ignore = service.PrepareLocalLights(scene.Get());
  }

  std::shared_ptr<FakeGraphics> graphics_;
  std::shared_ptr<Renderer> renderer_;
};

NOLINT_TEST_F(LightingServiceBehaviorTest,
  GridMetadataPreservesViewRectangleAndOrthographicSignedNear)
{
  auto params = ResolvedView::Params {};
  params.view_config.viewport = ViewPort {
    .top_left_x = 13.0F,
    .top_left_y = 7.0F,
    .width = 63.0F,
    .height = 65.0F,
    .min_depth = 0.0F,
    .max_depth = 1.0F,
  };
  params.near_plane = -8.0F;
  params.far_plane = 24.0F;
  params.proj_matrix = oxygen::MakeReversedZOrthographicProjectionRH_ZO(
    -2.0F, 2.0F, -2.0F, 2.0F, params.near_plane, params.far_plane);
  const auto view = ResolvedView(params);
  const auto views = std::array {
    PreparedViewLightingInput {
      .view_id = oxygen::ViewId { 1U },
      .prepared_scene = {},
      .resolved_view = oxygen::observer_ptr { &view },
      .composition_view = {},
    },
  };
  const auto selection = FrameLightSelection {};
  auto builder = oxygen::vortex::lighting::internal::LightGridBuilder {};
  const auto result = builder.Build(
    {
      .frame_light_set = &selection,
      .active_views = views,
    },
    {});
  ASSERT_TRUE(result.has_value());
  ASSERT_EQ(result->per_view.size(), 1U);
  const auto& metadata = result->per_view.front().metadata;
  EXPECT_EQ(metadata.grid_size, (glm::uvec3 { 1U, 2U, 64U }));
  EXPECT_EQ(metadata.content_origin_px, (glm::vec2 { 13.0F, 7.0F }));
  EXPECT_EQ(metadata.content_extent_px, (glm::vec2 { 63.0F, 65.0F }));
  EXPECT_EQ(metadata.projection_kind, oxygen::vortex::kLightGridOrthographic);
  EXPECT_EQ(metadata.grid_z_params, glm::vec3 { 0.0F });
  EXPECT_EQ(metadata.near_depth_m, -8.0F);
  EXPECT_EQ(metadata.far_depth_m, 24.0F);
}

NOLINT_TEST_F(LightingServiceBehaviorTest,
  BuildLightGridPublishesSharedBuffersForEveryActiveViewOncePerFrame)
{
  auto service = LightingService(*renderer_);
  StartFrame(service, oxygen::frame::SequenceNumber { 8U });

  auto selection = FrameLightSelection {};
  selection.selection_epoch = 91U;
  selection.directional_lights = { FrameDirectionalLightSelection{ .source_node = {},
    .direction = glm::vec3 { 0.0F, -1.0F, 0.0F, },
    .color = glm::vec3 { 1.0F, 0.95F, 0.8F, },
    .illuminance_lux = 1600.0F,
    .transmittance_toward_sun_rgb = glm::vec3 { 0.25F, 0.5F, 0.75F, },
    .atmosphere_light_slot = 0U,
    .atmosphere_mode_flags
    = oxygen::vortex::kDirectionalLightAtmosphereModeFlagAuthority
      | oxygen::vortex::
        kDirectionalLightAtmosphereModeFlagHasBakedGroundTransmittance,
  }, };
  auto scene = LitScene {};
  scene.AddPoint({ .range = 6.0F, .luminous_flux_lm = 80.0F });
  scene.AddSpot({ .range = 8.0F, .luminous_flux_lm = 120.0F });
  Select(service, scene, selection);

  auto first_view = MakeResolvedView(64.0F, 64.0F);
  auto second_view = MakeResolvedView(96.0F, 54.0F);
  const auto view_inputs = std::array {
    PreparedViewLightingInput {
      .view_id = oxygen::ViewId { 11U, },
      .prepared_scene = {},
      .resolved_view = oxygen::observer_ptr<const ResolvedView> { &first_view, },
      .composition_view = {},
    },
    PreparedViewLightingInput {
      .view_id = oxygen::ViewId { 22U, },
      .prepared_scene = {},
      .resolved_view
      = oxygen::observer_ptr<const ResolvedView> { &second_view, },
      .composition_view = {},
    },
  };

  ASSERT_TRUE(service
      .BuildLightGrid(FrameLightingInputs {
        .frame_light_set = &selection,
        .active_views = std::span(view_inputs),
      })
      .has_value());

  const auto& state = service.GetLastGridBuildState();
  EXPECT_EQ(state.build_count, 1U);
  EXPECT_EQ(state.published_view_count, 2U);
  EXPECT_EQ(state.directional_light_count, 1U);
  EXPECT_EQ(state.local_light_count, 2U);
  EXPECT_EQ(state.selection_epoch, 91U);

  const auto first_bindings
    = service.InspectForwardLightBindings(oxygen::ViewId {
      11U,
    });
  const auto second_bindings
    = service.InspectForwardLightBindings(oxygen::ViewId {
      22U,
    });
  ASSERT_NE(first_bindings, nullptr);
  ASSERT_NE(second_bindings, nullptr);
  EXPECT_NE(first_bindings->brdf_energy_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(first_bindings->brdf_model_revision, 2U);
  EXPECT_EQ(first_bindings->brdf_energy_srv, second_bindings->brdf_energy_srv);
  EXPECT_EQ(
    first_bindings->brdf_model_revision, second_bindings->brdf_model_revision);
  EXPECT_NE(first_bindings->local_records_srv, kInvalidShaderVisibleIndex);
  EXPECT_NE(first_bindings->active_lights_srv, kInvalidShaderVisibleIndex);
  EXPECT_NE(first_bindings->grid_metadata_srv, kInvalidShaderVisibleIndex);
  EXPECT_NE(first_bindings->cluster_ranges_srv, kInvalidShaderVisibleIndex);
  EXPECT_NE(first_bindings->local_indices_srv, kInvalidShaderVisibleIndex);
  EXPECT_NE(
    first_bindings->directional_records_srv, kInvalidShaderVisibleIndex);
  EXPECT_NE(second_bindings->local_records_srv, kInvalidShaderVisibleIndex);
  EXPECT_NE(second_bindings->grid_metadata_srv, kInvalidShaderVisibleIndex);
  EXPECT_NE(second_bindings->cluster_ranges_srv, kInvalidShaderVisibleIndex);
  EXPECT_NE(second_bindings->local_indices_srv, kInvalidShaderVisibleIndex);
  EXPECT_NE(
    second_bindings->directional_records_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(first_bindings->directional_records_srv,
    second_bindings->directional_records_srv);
  EXPECT_EQ(
    first_bindings->local_records_srv, second_bindings->local_records_srv);
  EXPECT_EQ(first_bindings->directional_count, 1U);
  EXPECT_EQ(first_bindings->local_count, 2U);
  EXPECT_EQ(first_bindings->publication_state,
    oxygen::vortex::kLightingPublicationRecorded);
  EXPECT_NE(first_bindings->build_status_srv, kInvalidShaderVisibleIndex);
  EXPECT_EQ(first_bindings->local_shadow_map_srv, kInvalidShaderVisibleIndex);
  EXPECT_GT(first_bindings->index_capacity, 0U);
  EXPECT_EQ(first_bindings->selection_revision.at(0), 91U);
  EXPECT_NE(first_bindings->view_generation, second_bindings->view_generation);
  EXPECT_NE(first_bindings->view_generation, (std::array<std::uint32_t, 2> {}));
}

NOLINT_TEST_F(
  LightingServiceBehaviorTest, FailedPreparationInvalidatesPriorPublication)
{
  auto service = LightingService(*renderer_);
  StartFrame(service, oxygen::frame::SequenceNumber { 1U });
  const auto view = MakeResolvedView(64.0F, 64.0F);
  const auto views = std::array {
    PreparedViewLightingInput {
      .view_id = oxygen::ViewId { 1U },
      .prepared_scene = {},
      .resolved_view = oxygen::observer_ptr { &view },
      .composition_view = {},
    },
  };
  auto selection = FrameLightSelection {};
  auto scene = LitScene {};
  scene.AddPoint();
  Select(service, scene, selection);
  const auto inputs = FrameLightingInputs {
    .frame_light_set = &selection,
    .active_views = views,
  };
  ASSERT_TRUE(service.BuildLightGrid(inputs).has_value());
  ASSERT_NE(
    service.InspectForwardLightBindings(oxygen::ViewId { 1U }), nullptr);
  auto lost = scene.AddPointOutOfNumbers();
  Select(service, scene, selection);
  const auto failure = service.BuildLightGrid(inputs);
  ASSERT_FALSE(failure.has_value());
  EXPECT_EQ(failure.error().error,
    oxygen::vortex::LightingPreparationError::kInvalidInput);
  EXPECT_EQ(failure.error().light_name, "Lost local light");
  EXPECT_EQ(
    service.InspectForwardLightBindings(oxygen::ViewId { 1U }), nullptr);
  EXPECT_EQ(service.ResolveLightingFrameSlot(oxygen::ViewId { 1U }),
    kInvalidShaderVisibleIndex);

  ASSERT_TRUE(lost.GetTransform().SetLocalPosition(glm::vec3 { 0.0F }));
  Select(service, scene, selection);
  ASSERT_TRUE(service.BuildLightGrid(inputs).has_value());
  EXPECT_EQ(
    service.InspectForwardLightBindings(oxygen::ViewId { 1U })->local_count,
    2U);
}

NOLINT_TEST_F(LightingServiceBehaviorTest,
  ShadowReferencesPublishOnlyForMatchingViewGeneration)
{
  using oxygen::vortex::ShadowFrameData;
  auto service = LightingService(*renderer_);
  StartFrame(service, oxygen::frame::SequenceNumber { 3U });
  auto selection = FrameLightSelection {};
  selection.selection_epoch = 11U;
  auto scene = LitScene {};
  scene.AddPoint();
  Select(service, scene, selection);
  const auto resolved_view = MakeResolvedView(64.0F, 64.0F);
  const auto views = std::array {
    PreparedViewLightingInput {
      .view_id = oxygen::ViewId { 17U },
      .prepared_scene = {},
      .resolved_view = oxygen::observer_ptr { &resolved_view },
      .composition_view = {},
    },
  };
  ASSERT_TRUE(service.BuildLightGrid(
    { .frame_light_set = &selection, .active_views = views }));
  const auto initial
    = service.InspectForwardLightBindings(views.front().view_id);
  ASSERT_NE(initial, nullptr);
  const auto old_slot = service.ResolveLightingFrameSlot(views.front().view_id);
  auto shadow = ShadowFrameData {};
  shadow.bindings.frame_sequence = initial->frame_sequence;
  shadow.bindings.scene_generation = initial->scene_generation;
  shadow.bindings.selection_revision = initial->selection_revision;
  shadow.bindings.view_generation = initial->view_generation;
  shadow.bindings.view_status_srv = initial->build_status_srv;
  shadow.local_reference_count = 1U;
  shadow.local_shadow_map_srv = oxygen::ShaderVisibleIndex { 101U };
  ASSERT_TRUE(service.PublishShadowReferences(views.front().view_id, shadow));
  const auto complete
    = service.InspectForwardLightBindings(views.front().view_id);
  ASSERT_NE(complete, nullptr);
  EXPECT_EQ(complete->local_shadow_map_srv, shadow.local_shadow_map_srv);
  EXPECT_NE(service.ResolveLightingFrameSlot(views.front().view_id), old_slot);
  ++shadow.bindings.view_generation.at(0);
  const auto stale
    = service.PublishShadowReferences(views.front().view_id, shadow);
  ASSERT_FALSE(stale);
  EXPECT_EQ(stale.error().error,
    oxygen::vortex::LightingPreparationError::kGenerationMismatch);
  EXPECT_EQ(
    service.InspectForwardLightBindings(views.front().view_id), nullptr);
  EXPECT_FALSE(
    service.ResolveLightingFrameSlot(views.front().view_id).IsValid());
}

NOLINT_TEST_F(LightingServiceBehaviorTest,
  RejectsMissingSceneIdentityAndRecoversWithFreshPublication)
{
  auto service = LightingService(*renderer_);
  StartFrame(service, oxygen::frame::SequenceNumber { 1U });
  const auto resolved = MakeResolvedView(64.0F, 64.0F);
  const auto views = std::array {
    PreparedViewLightingInput {
      .view_id = oxygen::ViewId { 0U },
      .prepared_scene = {},
      .resolved_view = oxygen::observer_ptr { &resolved },
      .composition_view = {},
    },
  };
  auto selection = FrameLightSelection {};
  const auto input = FrameLightingInputs {
    .frame_light_set = &selection,
    .active_views = views,
  };
  // A scene-less empty publication is legitimate, and view ID zero is valid.
  ASSERT_TRUE(service.BuildLightGrid(input));
  EXPECT_EQ(service.InspectForwardLightBindings(views.front().view_id)
              ->publication_state,
    oxygen::vortex::kLightingPublicationEmpty);
  selection.directional_lights.push_back({ .source_node = {} });
  const auto rejected = service.BuildLightGrid(input);
  ASSERT_FALSE(rejected);
  EXPECT_EQ(rejected.error().error,
    oxygen::vortex::LightingPreparationError::kGenerationMismatch);
  EXPECT_EQ(
    service.InspectForwardLightBindings(views.front().view_id), nullptr);
  EXPECT_EQ(service.GetLastGridBuildState().published_view_count, 0U);
  selection.scene_generation = 0x100000003ULL;
  ASSERT_TRUE(service.BuildLightGrid(input));
  const auto first
    = *service.InspectForwardLightBindings(views.front().view_id);
  EXPECT_EQ(first.scene_generation, (std::array<std::uint32_t, 2> { 3U, 1U }));
  selection.scene_generation = 0U;
  ASSERT_FALSE(service.BuildLightGrid(input));
  selection.scene_generation = 0x100000004ULL;
  ASSERT_TRUE(service.BuildLightGrid(input));
  const auto second
    = *service.InspectForwardLightBindings(views.front().view_id);
  EXPECT_NE(first.view_generation, second.view_generation);
  EXPECT_NE(first.scene_generation, second.scene_generation);
}

NOLINT_TEST_F(
  LightingServiceBehaviorTest, RejectsDuplicateAndInvalidViewIdsAtomically)
{
  auto service = LightingService(*renderer_);
  StartFrame(service, oxygen::frame::SequenceNumber { 1U });
  const auto resolved = MakeResolvedView(64.0F, 64.0F);
  auto views = std::array {
    PreparedViewLightingInput {
      .view_id = oxygen::ViewId { 7U },
      .prepared_scene = {},
      .resolved_view = oxygen::observer_ptr { &resolved },
      .composition_view = {},
    },
    PreparedViewLightingInput {
      .view_id = oxygen::ViewId { 9U },
      .prepared_scene = {},
      .resolved_view = oxygen::observer_ptr { &resolved },
      .composition_view = {},
    },
    PreparedViewLightingInput {
      .view_id = oxygen::ViewId { 11U },
      .prepared_scene = {},
      .resolved_view = oxygen::observer_ptr { &resolved },
      .composition_view = {},
    },
  };
  const auto selection = FrameLightSelection {};
  const auto input = FrameLightingInputs {
    .frame_light_set = &selection,
    .active_views = views,
  };
  ASSERT_TRUE(service.BuildLightGrid(input));
  for (const auto invalid : { oxygen::ViewId { 7U }, oxygen::kInvalidViewId }) {
    SCOPED_TRACE(invalid.get());
    views.back().view_id = invalid;
    const auto rejected = service.BuildLightGrid(input);
    ASSERT_FALSE(rejected);
    EXPECT_EQ(rejected.error().error,
      oxygen::vortex::LightingPreparationError::kInvalidInput);
    EXPECT_EQ(rejected.error().view_id, invalid);
    EXPECT_EQ(
      service.InspectForwardLightBindings(oxygen::ViewId { 7U }), nullptr);
    EXPECT_EQ(
      service.InspectForwardLightBindings(oxygen::ViewId { 9U }), nullptr);
    EXPECT_EQ(service.GetLastGridBuildState().published_view_count, 0U);
    views.back().view_id = oxygen::ViewId { 11U };
    ASSERT_TRUE(service.BuildLightGrid(input));
    EXPECT_EQ(service.GetLastGridBuildState().published_view_count, 3U);
  }
}

NOLINT_TEST_F(LightingServiceBehaviorTest,
  RejectsUnrepresentableDepthSpanOnlyWhenLocalGridIsNeeded)
{
  auto service = LightingService(*renderer_);
  StartFrame(service, oxygen::frame::SequenceNumber { 1U });
  auto parameters = ResolvedView::Params {};
  parameters.view_config.viewport
    = ViewPort { .width = 64.0F, .height = 64.0F };
  parameters.proj_matrix = glm::mat4 { 1.0F };
  parameters.near_plane = std::numeric_limits<float>::min();
  parameters.far_plane = std::nextafter(
    parameters.near_plane, std::numeric_limits<float>::infinity());
  const auto resolved = ResolvedView(parameters);
  const auto views = std::array {
    PreparedViewLightingInput {
      .view_id = oxygen::ViewId { 1U },
      .prepared_scene = {},
      .resolved_view = oxygen::observer_ptr { &resolved },
      .composition_view = {},
    },
  };
  auto selection = FrameLightSelection {};
  auto scene = LitScene {};
  auto local_light = scene.AddPoint();
  Select(service, scene, selection);
  const auto input = FrameLightingInputs {
    .frame_light_set = &selection,
    .active_views = views,
  };
  const auto result = service.BuildLightGrid(input);
  ASSERT_FALSE(result);
  EXPECT_EQ(result.error().error,
    oxygen::vortex::LightingPreparationError::kUnrepresentable);
  EXPECT_EQ(result.error().view_id, views.front().view_id);
  EXPECT_EQ(
    service.InspectForwardLightBindings(views.front().view_id), nullptr);
  ASSERT_TRUE(
    local_light.GetLight<oxygen::scene::PointLight>().SetAffectsWorld(false));
  Select(service, scene, selection);
  ASSERT_TRUE(service.BuildLightGrid(input));
  const auto bindings
    = service.InspectForwardLightBindings(views.front().view_id);
  ASSERT_NE(bindings, nullptr);
  EXPECT_EQ(
    bindings->publication_state, oxygen::vortex::kLightingPublicationEmpty);
  EXPECT_EQ(bindings->grid_metadata_srv, kInvalidShaderVisibleIndex);
}

NOLINT_TEST_F(LightingServiceBehaviorTest,
  CompactStorageSharesBudgetAcrossFrameSlotsAndViews)
{
  auto service = LightingService(*renderer_);
  auto selection = FrameLightSelection {};
  selection.selection_epoch = 1U;
  auto scene = LitScene {};
  for (auto local_light = 0U; local_light < 1024U; ++local_light) {
    scene.AddPoint({ .range = 1.0F, .luminous_flux_lm = 100.0F });
  }
  auto resolved = MakeResolvedView(3840.0F, 2160.0F);
  auto views = std::array {
    PreparedViewLightingInput {
      .view_id = oxygen::ViewId { 1U },
      .resolved_view = oxygen::observer_ptr { &resolved },
    },
    PreparedViewLightingInput {
      .view_id = oxygen::ViewId { 2U },
      .resolved_view = oxygen::observer_ptr { &resolved },
    },
  };
  const auto budget = renderer_->GetLightingAllocationBudget()
                        ->Snapshot()
                        .limits.compact_indices.get();
  const auto share
    = budget / views.size() / oxygen::frame::kFramesInFlight.get();
  for (unsigned frame = 0U; frame < 6U; ++frame) {
    StartFrame(service, oxygen::frame::SequenceNumber { frame + 1U });
    Select(service, scene, selection);
    ASSERT_TRUE(service.BuildLightGrid(
      { .frame_light_set = &selection, .active_views = views }));
    for (const auto& view : views) {
      const auto bindings = service.InspectForwardLightBindings(view.view_id);
      ASSERT_NE(bindings, nullptr);
      EXPECT_GT(bindings->index_capacity, 0U);
      EXPECT_LE(
        std::uint64_t { bindings->index_capacity } * sizeof(std::uint32_t),
        share);
      EXPECT_LT(bindings->index_capacity,
        std::uint64_t { bindings->cluster_count } * bindings->local_count);
    }
    EXPECT_LE(renderer_->GetLightingAllocationBudget()
                ->Snapshot()
                .compact_indices.get(),
      budget);
  }
}

} // namespace
