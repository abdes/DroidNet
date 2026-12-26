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
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Fakes/Graphics.h"
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint2.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <glm/trigonometric.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Config/RendererConfig.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/EngineTag.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Graphics/Common/Framebuffer.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/PipelineState.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Graphics/Common/ResourceRegistry.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/DescriptorVisibility.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Graphics/Common/Types/ResourceViewType.h>
#include <Oxygen/Scene/Environment/Fog.h>
#include <Oxygen/Scene/Environment/SceneEnvironment.h>
#include <Oxygen/Scene/Environment/SkyAtmosphere.h>
#include <Oxygen/Scene/Environment/SkyLight.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
// Completes the traversal returned by Scene::Traverse().
#include <Oxygen/Scene/SceneTraversal.h> // IWYU pragma: keep
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Diagnostics/DiagnosticsTypes.h>
#include <Oxygen/Vortex/Diagnostics/ShaderDebugModeRegistry.h>
#include <Oxygen/Vortex/Lighting/Internal/DeferredLightProxyGeometry.h>
#include <Oxygen/Vortex/Lighting/Types/DeferredLightConstants.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/RenderContext.h>
#include <Oxygen/Vortex/RenderMode.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/RendererCapability.h>
#include <Oxygen/Vortex/ScenePrep/RenderItemData.h>
#include <Oxygen/Vortex/SceneRenderer/DepthPrePassPolicy.h>
#include <Oxygen/Vortex/SceneRenderer/SceneRenderer.h>
#include <Oxygen/Vortex/SceneRenderer/SceneTextures.h>
#include <Oxygen/Vortex/SceneRenderer/ShadingMode.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/BasePass/BasePassMeshProcessor.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/BasePass/BasePassModule.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/DepthPrepass/DepthPrepassMeshProcessor.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/DepthPrepass/DepthPrepassModule.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Hzb/ScreenHzbModule.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Translucency/TranslucencyMeshProcessor.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Translucency/TranslucencyModule.h>
#include <Oxygen/Vortex/ShaderDebugMode.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/Generated.ViewContracts.h>
#include <Oxygen/Vortex/Types/GroundGridConfig.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/Types/VelocityPublications.h>
#include <Oxygen/Vortex/Types/ViewRenderStatus.h>
#include <Oxygen/Vortex/ViewExtension.h>
#include <Oxygen/Vortex/ViewFeatureProfile.h>
#include <Oxygen/Vortex/test/Fixtures/MeshRasterStateTest.h>
#include <Oxygen/Vortex/test/Fixtures/RendererPublicationProbe.h>

namespace oxygen::engine::internal {
struct EngineTagFactory {
  static auto Get() noexcept -> EngineTag { return EngineTag {}; }
};
} // namespace oxygen::engine::internal

namespace {

using oxygen::Graphics;
using oxygen::RendererConfig;
using oxygen::ResolvedView;
using oxygen::ViewId;
using oxygen::ViewPort;
using oxygen::engine::FrameContext;
using oxygen::graphics::QueueRole;
using oxygen::scene::DirectionalLight;
using oxygen::scene::DirectionalLightSettings;
using oxygen::scene::PointLight;
using oxygen::scene::PointLightSettings;
using oxygen::scene::Scene;
using oxygen::scene::SpotLight;
using oxygen::scene::SpotLightSettings;
using oxygen::vortex::CapabilitySet;
using oxygen::vortex::CompositionView;
using oxygen::vortex::GetShaderDebugModeInfo;
using oxygen::vortex::RenderContext;
using oxygen::vortex::Renderer;
using oxygen::vortex::RendererCapabilityFamily;
using oxygen::vortex::SceneRenderer;
using oxygen::vortex::SceneTexturesConfig;
using oxygen::vortex::ShaderDebugMode;
using oxygen::vortex::ShadingMode;
using oxygen::vortex::ViewFrameBindings;
using oxygen::vortex::testing::FakeGraphics;
using oxygen::vortex::testing::RendererPublicationProbe;

template <typename DrawCommand>
auto DrawIndices(const std::span<const DrawCommand> commands)
  -> std::vector<std::uint32_t>
{
  auto indices = std::vector<std::uint32_t> {};
  indices.reserve(commands.size());
  for (const auto& command : commands) {
    indices.push_back(command.draw_index);
  }
  return indices;
}

auto TriangleWindsOutwardFromOrigin(const std::array<glm::vec4, 3>& triangle)
  -> bool
{
  const auto& [a, b, c] = triangle;
  const auto p0 = glm::vec3 {
    a,
  };
  const auto p1 = glm::vec3 {
    b,
  };
  const auto p2 = glm::vec3 {
    c,
  };
  const auto normal = glm::cross(p1 - p0, p2 - p0);
  const auto center = (p0 + p1 + p2) / 3.0F;
  return glm::dot(normal, center) > 0.0F;
}

auto FindDiagnosticsPass(
  const oxygen::vortex::DiagnosticsFrameSnapshot& snapshot,
  const std::string_view name) -> const oxygen::vortex::DiagnosticsPassRecord*
{
  const auto iter = std::ranges::find_if(snapshot.passes,
    [name](const auto& pass) -> auto { return pass.name == name; });
  return iter == snapshot.passes.end() ? nullptr : &*iter;
}

auto FindDiagnosticsProduct(
  const oxygen::vortex::DiagnosticsFrameSnapshot& snapshot,
  const std::string_view name)
  -> const oxygen::vortex::DiagnosticsProductRecord*
{
  const auto iter = std::ranges::find_if(snapshot.products,
    [name](const auto& product) -> auto { return product.name == name; });
  return iter == snapshot.products.end() ? nullptr : &*iter;
}

auto DestroyRenderer(Renderer* renderer) -> void
{
  if (renderer != nullptr) {
    renderer->OnShutdown();
    std::default_delete<Renderer> {}(renderer);
  }
}

auto MakeRenderer(const std::shared_ptr<FakeGraphics>& graphics,
  const CapabilitySet capabilities = RendererCapabilityFamily::kScenePreparation
    | RendererCapabilityFamily::kDeferredShading
    | RendererCapabilityFamily::kLightingData) -> std::shared_ptr<Renderer>
{
  auto config = RendererConfig {};
  config.upload_queue_key = graphics->QueueKeyFor(QueueRole::kGraphics).get();
  return {
    new Renderer(
      std::weak_ptr<Graphics>(graphics), std::move(config), capabilities),
    DestroyRenderer,
  };
}

auto MakeSceneView(const ViewId view_id, const float width, const float height)
  -> oxygen::engine::ViewContext
{
  auto view = oxygen::engine::ViewContext {};
  view.id = view_id;
  view.view.viewport = ViewPort {
    .top_left_x = 0.0F,
    .top_left_y = 0.0F,
    .width = width,
    .height = height,
    .min_depth = 0.0F,
    .max_depth = 1.0F,
  };
  view.metadata.name = "SceneView";
  view.metadata.purpose = "scene";
  view.metadata.is_scene_view = true;
  return view;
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

//! Draw metadata with bound geometry buffers, as the emitter publishes it.
template <std::size_t Count>
auto MakeBoundDrawMetadata() -> std::array<oxygen::vortex::DrawMetadata, Count>
{
  auto metadata = std::array<oxygen::vortex::DrawMetadata, Count> {};
  for (auto& draw : metadata) {
    draw.vertex_buffer_index = oxygen::ShaderVisibleIndex { 1U };
    draw.index_buffer_index = oxygen::ShaderVisibleIndex { 2U };
  }
  return metadata;
}

auto MakePerspectiveResolvedView(const float width, const float height,
  const bool reverse_z = true) -> ResolvedView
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
  params.view_config.reverse_z = reverse_z;
  params.view_matrix = glm::mat4(1.0F);
  params.proj_matrix
    = glm::perspective(glm::radians(60.0F), width / height, 0.1F, 1000.0F);
  params.camera_position = glm::vec3(0.0F, 0.0F, 0.0F);
  params.near_plane = 0.1F;
  params.far_plane = 1000.0F;
  return ResolvedView(params);
}

auto MakeOrthographicResolvedView(const float width, const float height)
  -> ResolvedView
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
  params.proj_matrix = glm::orthoRH_ZO(-1.0F, 1.0F, -1.0F, 1.0F, 0.1F, 1000.0F);
  params.camera_position = glm::vec3(0.0F, 0.0F, 0.0F);
  params.near_plane = 0.1F;
  params.far_plane = 1000.0F;
  return ResolvedView(params);
}

class SceneRendererDeferredCoreTest : public ::testing::Test {
protected:
  void SetUp() override
  {
    graphics_ = std::make_shared<FakeGraphics>();
    graphics_->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
    renderer_ = MakeRenderer(graphics_);

    auto scene_config = SceneTexturesConfig {
      .extent = { 64U, 64U },
      .enable_velocity = true,
      .enable_custom_depth = true,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    };
    scene_renderer_ = std::make_unique<SceneRenderer>(
      *renderer_, *graphics_, scene_config, ShadingMode::kDeferred);
    view_constants_buffer_ = graphics_->CreateBuffer({
      .size_bytes = 1024U,
      .usage = oxygen::graphics::BufferUsage::kConstant,
      .memory = oxygen::graphics::BufferMemory::kUpload,
      .debug_name = "SceneRendererDeferredCoreTest.ViewConstants",
    });

    scene_ = std::make_shared<Scene>("SceneRendererDeferredCoreTest");
    frame_context_.SetScene(oxygen::observer_ptr<Scene> {
      scene_.get(),
    });
    std::ignore = frame_context_.RegisterView(
      MakeSceneView(first_view_id_, 64.0F, 64.0F));
    std::ignore = frame_context_.RegisterView(
      MakeSceneView(second_view_id_, 96.0F, 54.0F));

    first_resolved_view_ = MakeResolvedView(64.0F, 64.0F);
    second_resolved_view_ = MakeResolvedView(96.0F, 54.0F);
  }

  //! What the renderer does in each frame before anything is drawn.
  auto PrepareSceneForDrawing() -> void
  {
    scene_->Update();
    scene_->SyncObservers();
  }

  void RecreateRendererWithCapabilities(const CapabilitySet capabilities)
  {
    scene_renderer_.reset();
    renderer_ = MakeRenderer(graphics_, capabilities);
    auto scene_config = SceneTexturesConfig {
      .extent = { 64U, 64U },
      .enable_velocity = true,
      .enable_custom_depth = true,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    };
    scene_renderer_ = std::make_unique<SceneRenderer>(
      *renderer_, *graphics_, scene_config, ShadingMode::kDeferred);
  }

  void InstallAtmosphereEnvironment(const bool enable_volumetric_fog)
  {
    auto environment = std::make_unique<oxygen::scene::SceneEnvironment>();
    auto& atmosphere
      = environment->AddSystem<oxygen::scene::environment::SkyAtmosphere>();
    atmosphere.SetEnabled(true);
    atmosphere.SetPlanetRadiusMeters(7000000.0F);
    atmosphere.SetAtmosphereHeightMeters(120000.0F);

    auto& fog = environment->AddSystem<oxygen::scene::environment::Fog>();
    fog.SetEnabled(true);
    fog.SetEnableHeightFog(true);
    fog.SetEnableVolumetricFog(enable_volumetric_fog);
    fog.SetExtinctionSigmaTPerMeter(0.05F);
    fog.SetVolumetricFogDistance(96000.0F);
    fog.SetVolumetricFogStartDistance(50.0F);

    auto& sky_light
      = environment->AddSystem<oxygen::scene::environment::SkyLight>();
    sky_light.SetEnabled(true);
    sky_light.SetIntensityMul(1.25F);

    scene_->SetEnvironment(std::move(environment));
    scene_->Update();
  }

  //! Starts `sequence` on the slot every render here uses, so per-frame
  //! publications (shadow read sets, bindings) match the rendered frame.
  auto StartFrame(const std::uint64_t sequence) -> void
  {
    using oxygen::engine::internal::EngineTagFactory;
    frame_context_.SetFrameSequenceNumber(
      oxygen::frame::SequenceNumber { sequence }, EngineTagFactory::Get());
    frame_context_.SetFrameSlot(
      oxygen::frame::Slot { 1U }, EngineTagFactory::Get());
    scene_renderer_->OnFrameStart(frame_context_);
  }

  auto RenderForView(const ViewId active_view_id,
    const ResolvedView& active_view,
    const ShaderDebugMode debug_mode = ShaderDebugMode::kDisabled,
    const oxygen::vortex::CompositionView::ViewFeatureProfile feature_profile
    = oxygen::vortex::CompositionView::ViewFeatureProfile::kDefault,
    const bool with_atmosphere = false, const bool with_height_fog = false,
    const bool with_local_fog = false) -> RenderContext
  {
    StartFrame(1U);
    PrepareSceneForDrawing();

    auto published_bindings = ViewFrameBindings {};
    published_bindings.scene_texture_frame_slot = oxygen::ShaderVisibleIndex {
      9001U,
    };
    scene_renderer_->PublishViewFrameBindings(active_view_id,
      published_bindings,
      oxygen::ShaderVisibleIndex {
        9002U,
      });

    auto context = RenderContext {};
    context.scene = oxygen::observer_ptr<Scene> {
      scene_.get(),
    };
    context.frame_slot = oxygen::frame::Slot {
      1U,
    };
    context.frame_sequence = oxygen::frame::SequenceNumber {
      1U,
    };
    context.active_view_index = active_view_id == first_view_id_
      ? std::size_t { 0U }
      : std::size_t { 1U };
    {
      auto& view_entry = context.frame_views.emplace_back();
      view_entry.view_id = first_view_id_;
      view_entry.is_scene_view = true;
      view_entry.resolved_view = oxygen::observer_ptr<const ResolvedView> {
        &first_resolved_view_,
      };
    }
    {
      auto& view_entry = context.frame_views.emplace_back();
      view_entry.view_id = second_view_id_;
      view_entry.is_scene_view = true;
      view_entry.resolved_view = oxygen::observer_ptr<const ResolvedView> {
        &second_resolved_view_,
      };
    }
    context.current_view.view_id = active_view_id;
    context.current_view.exposure_view_id = active_view_id;
    context.current_view.resolved_view
      = oxygen::observer_ptr<const ResolvedView> {
          &active_view,
        };
    context.current_view.feature_profile = feature_profile;
    context.current_view.feature_mask
      = oxygen::vortex::ResolveViewFeatureProfileSpec(feature_profile)
          .feature_mask;
    context.current_view.with_atmosphere = with_atmosphere;
    context.current_view.with_height_fog = with_height_fog;
    context.current_view.with_local_fog = with_local_fog;
    context.view_constants = { .buffer = view_constants_buffer_ };
    renderer_->SetShaderDebugMode(debug_mode);
    context.shader_debug_mode = renderer_->GetShaderDebugMode();

    scene_renderer_->OnRender(context);
    return context;
  }

  auto AddDirectionalLight(std::string_view name,
    oxygen::scene::AtmosphereLightSlot slot
    = oxygen::scene::AtmosphereLightSlot::kPrimary) -> oxygen::scene::SceneNode
  {
    auto node = scene_->CreateNode(std::string(name));
    auto light = DirectionalLightSettings {};
    light.common.affects_world = true;
    light.common.casts_shadows = true;
    light.common.color_rgb = {
      1.0F,
      0.95F,
      0.8F,
    };
    light.intensity_lux = 1500.0F;
    light.atmosphere_light_slot = slot;
    EXPECT_TRUE(node.GetLight<DirectionalLight>().Attach(light));
    PrepareSceneForDrawing();
    return node;
  }

  auto AddPointLight(std::string_view name) -> oxygen::scene::SceneNode
  {
    auto node = scene_->CreateNode(std::string(name));
    auto light = PointLightSettings {};
    light.common.color_rgb = {
      0.4F,
      0.7F,
      1.0F,
    };
    light.range = 6.0F;
    light.luminous_flux_lm = 1200.0F;
    EXPECT_TRUE(node.GetLight<PointLight>().Attach(light));
    PrepareSceneForDrawing();
    return node;
  }

  auto AddSpotLight(std::string_view name) -> oxygen::scene::SceneNode
  {
    auto node = scene_->CreateNode(std::string(name));
    auto light = SpotLightSettings {};
    light.common.color_rgb = {
      1.0F,
      0.6F,
      0.3F,
    };
    light.range = 8.0F;
    light.luminous_flux_lm = 900.0F;
    light.inner_cone_angle_radians = 0.35F;
    light.outer_cone_angle_radians = 0.65F;
    EXPECT_TRUE(node.GetLight<SpotLight>().Attach(light));
    PrepareSceneForDrawing();
    return node;
  }

  std::shared_ptr<FakeGraphics> graphics_;
  std::shared_ptr<Renderer> renderer_;
  std::unique_ptr<SceneRenderer> scene_renderer_;
  std::shared_ptr<oxygen::graphics::Buffer> view_constants_buffer_;
  std::shared_ptr<Scene> scene_;
  FrameContext frame_context_;
  ResolvedView first_resolved_view_ = MakeResolvedView(64.0F, 64.0F);
  ResolvedView second_resolved_view_ = MakeResolvedView(96.0F, 54.0F);
  const ViewId first_view_id_ {
    101U,
  };
  const ViewId second_view_id_ {
    202U,
  };
};

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  InitViewsPublishesPreparedSceneFrameForEverySceneView)
{
  const auto first_context
    = RenderForView(first_view_id_, first_resolved_view_);
  ASSERT_NE(first_context.current_view.prepared_frame.get(), nullptr);

  const auto second_context
    = RenderForView(second_view_id_, second_resolved_view_);
  ASSERT_NE(second_context.current_view.prepared_frame.get(), nullptr);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  InitViewsKeepsTheActiveViewPreparedFrameBoundToCurrentView)
{
  const auto first_context
    = RenderForView(first_view_id_, first_resolved_view_);
  const auto* first_prepared = first_context.current_view.prepared_frame.get();
  ASSERT_NE(first_prepared, nullptr);

  const auto second_context
    = RenderForView(second_view_id_, second_resolved_view_);
  const auto* second_prepared
    = second_context.current_view.prepared_frame.get();
  ASSERT_NE(second_prepared, nullptr);
  EXPECT_NE(second_prepared, first_prepared);

  const auto rebound_context
    = RenderForView(first_view_id_, first_resolved_view_);
  EXPECT_EQ(rebound_context.current_view.prepared_frame.get(), first_prepared);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  ResolvedArtifactDescriptorsRetireAfterLastConsumerAndFence)
{
  auto& reclaimer = graphics_->GetDeferredReclaimer();
  reclaimer.OnBeginFrame(oxygen::frame::Slot {
    1U,
  });
  std::ignore = RenderForView(first_view_id_, first_resolved_view_);
  auto first = scene_renderer_->GetResolvedSceneColorTexture();
  ASSERT_NE(first, nullptr);
  auto& registry = graphics_->GetResourceRegistry();
  const auto desc = oxygen::graphics::TextureViewDescription {
    .view_type = oxygen::graphics::ResourceViewType::kTexture_SRV,
    .visibility = oxygen::graphics::DescriptorVisibility::kShaderVisible,
    .format = first->GetDescriptor().format,
    .dimension = first->GetDescriptor().texture_type,
    .sub_resources = oxygen::graphics::TextureSubResourceSet::EntireTexture(),
  };
  auto slot = registry.FindShaderVisibleIndex(*first, desc);
  if (!slot) {
    auto& allocator = graphics_->GetDescriptorAllocator();
    auto handle = allocator.AllocateRaw(desc.view_type, desc.visibility);
    ASSERT_TRUE(handle.IsValid());
    slot = allocator.GetShaderVisibleIndex(handle);
    ASSERT_TRUE(
      registry.RegisterView(*first, std::move(handle), desc)->IsValid());
  }
  std::ignore = RenderForView(second_view_id_, second_resolved_view_);
  EXPECT_NE(scene_renderer_->GetResolvedSceneColorTexture(), first);
  EXPECT_TRUE(registry.Contains(*first));
  EXPECT_EQ(registry.FindShaderVisibleIndex(*first, desc), slot);
  reclaimer.OnBeginFrame(oxygen::frame::Slot {
    2U,
  });
  EXPECT_EQ(registry.FindShaderVisibleIndex(*first, desc), slot);
  reclaimer.OnBeginFrame(oxygen::frame::Slot {
    1U,
  });
  EXPECT_TRUE(registry.Contains(*first));
  EXPECT_EQ(registry.FindShaderVisibleIndex(*first, desc), slot);
  // Observe the underlying resource without retaining the extraction wrapper.
  const auto resource = first->shared_from_this();
  first.reset();
  EXPECT_TRUE(registry.Contains(*resource));
  reclaimer.OnBeginFrame(oxygen::frame::Slot {
    2U,
  });
  EXPECT_TRUE(registry.Contains(*resource));
  reclaimer.OnBeginFrame(oxygen::frame::Slot {
    1U,
  });
  EXPECT_FALSE(registry.Contains(*resource));
  EXPECT_FALSE(registry.FindShaderVisibleIndex(*resource, desc).has_value());
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  DepthAliasesRetireOnlyAfterBothReadersAndTheirFence)
{
  auto& reclaimer = graphics_->GetDeferredReclaimer();
  auto& registry = graphics_->GetResourceRegistry();
  reclaimer.OnBeginFrame(oxygen::frame::Slot {
    1U,
  });
  std::array<oxygen::vortex::SceneTextureExtractRef, 2> resolved;
  std::array<oxygen::vortex::SceneTextureExtractRef, 2> previous;
  std::array<std::shared_ptr<oxygen::graphics::Texture>, 2> resources;
  std::array<oxygen::graphics::TextureViewDescription, 2> descriptions;
  std::array<oxygen::ShaderVisibleIndex, 2> slots {};
  std::array<glm::uvec2, 2> extents {};
  for (unsigned index = 0U; index < resolved.size(); ++index) {
    if (index == 0U) {
      std::ignore = RenderForView(first_view_id_, first_resolved_view_);
    } else {
      std::ignore = RenderForView(second_view_id_, second_resolved_view_);
    }
    const auto& extracts = scene_renderer_->GetSceneTextureExtracts();
    resolved.at(index) = extracts.resolved_scene_depth;
    previous.at(index) = extracts.prev_scene_depth;
    ASSERT_TRUE(resolved.at(index).valid && previous.at(index).valid);
    ASSERT_NE(resolved.at(index).texture, nullptr);
    ASSERT_NE(resolved.at(index).retained_texture, nullptr);
    ASSERT_EQ(previous.at(index).texture, resolved.at(index).texture);
    ASSERT_EQ(
      previous.at(index).retained_texture, resolved.at(index).retained_texture);
    EXPECT_FALSE(previous.at(index).retained_texture.owner_before(
      resolved.at(index).retained_texture));
    EXPECT_FALSE(resolved.at(index).retained_texture.owner_before(
      previous.at(index).retained_texture));
    EXPECT_NE(resolved.at(index).texture,
      &scene_renderer_->GetSceneTextures().GetSceneDepth());
    resources.at(index) = resolved.at(index).texture->shared_from_this();
    const auto& texture_desc = resources.at(index)->GetDescriptor();
    extents.at(index) = {
      texture_desc.width,
      texture_desc.height,
    };
    descriptions.at(index) = {
      .view_type = oxygen::graphics::ResourceViewType::kTexture_SRV,
      .visibility = oxygen::graphics::DescriptorVisibility::kShaderVisible,
      .format = texture_desc.format,
      .dimension = texture_desc.texture_type,
      .sub_resources = oxygen::graphics::TextureSubResourceSet::EntireTexture(),
    };
    auto slot = registry.FindShaderVisibleIndex(
      *resources.at(index), descriptions.at(index));
    if (!slot) {
      auto handle = graphics_->GetDescriptorAllocator().AllocateRaw(
        descriptions.at(index).view_type, descriptions.at(index).visibility);
      ASSERT_TRUE(handle.IsValid());
      slot = graphics_->GetDescriptorAllocator().GetShaderVisibleIndex(handle);
      ASSERT_TRUE(registry
          .RegisterView(
            *resources.at(index), std::move(handle), descriptions.at(index))
          ->IsValid());
    }
    slots.at(index) = *slot;
  }
  EXPECT_NE(resources.at(0), resources.at(1));

  reclaimer.OnBeginFrame(oxygen::frame::Slot {
    2U,
  });
  scene_renderer_->OnStandaloneFrameStart(
    oxygen::frame::SequenceNumber {
      2U,
    },
    oxygen::frame::Slot {
      2U,
    },
    glm::uvec2 {
      128U,
      72U,
    });
  EXPECT_EQ(scene_renderer_->GetSceneTextures().GetExtent(),
    (glm::uvec2 {
      128U,
      72U,
    }));
  scene_renderer_.reset();
  for (unsigned index = 0U; index < resolved.size(); ++index) {
    SCOPED_TRACE(index);
    const auto& texture = *resources.at(index);
    EXPECT_EQ(texture.GetDescriptor().width, extents.at(index).x);
    EXPECT_EQ(texture.GetDescriptor().height, extents.at(index).y);
    EXPECT_TRUE(registry.Contains(texture));
    EXPECT_EQ(registry.FindShaderVisibleIndex(texture, descriptions.at(index)),
      slots.at(index));
    const auto owner = std::weak_ptr<const oxygen::graphics::Texture>(
      resolved.at(index).retained_texture);
    if (index == 0U) {
      resolved.at(index) = {};
    } else {
      previous.at(index) = {};
    }
    EXPECT_FALSE(owner.expired());
    reclaimer.OnBeginFrame(oxygen::frame::Slot {
      1U,
    });
    reclaimer.OnBeginFrame(oxygen::frame::Slot {
      2U,
    });
    EXPECT_TRUE(registry.Contains(texture));
    EXPECT_EQ(registry.FindShaderVisibleIndex(texture, descriptions.at(index)),
      slots.at(index));

    // The observed underlying resource does not own the extraction wrapper.
    // Its final reader releases in slot2; another slot cannot retire it.
    resolved.at(index) = {};
    previous.at(index) = {};
    EXPECT_TRUE(owner.expired());
    EXPECT_TRUE(registry.Contains(texture));
    reclaimer.OnBeginFrame(oxygen::frame::Slot {
      1U,
    });
    EXPECT_TRUE(registry.Contains(texture));
    EXPECT_EQ(registry.FindShaderVisibleIndex(texture, descriptions.at(index)),
      slots.at(index));
    reclaimer.OnBeginFrame(oxygen::frame::Slot {
      2U,
    });
    EXPECT_FALSE(registry.Contains(texture));
    EXPECT_FALSE(
      registry.FindShaderVisibleIndex(texture, descriptions.at(index))
        .has_value());
  }
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  RenderViewFamilySerializesSceneViewsAndRestoresCursor)
{
  StartFrame(1U);
  PrepareSceneForDrawing();

  auto context = RenderContext {};
  context.scene = oxygen::observer_ptr<Scene> {
    scene_.get(),
  };
  context.frame_slot = oxygen::frame::Slot {
    1U,
  };
  context.frame_sequence = oxygen::frame::SequenceNumber {
    1U,
  };
  context.view_constants = { .buffer = view_constants_buffer_ };
  {
    auto& view_entry = context.frame_views.emplace_back();
    view_entry.view_id = first_view_id_;
    view_entry.is_scene_view = true;
    view_entry.resolved_view = oxygen::observer_ptr<const ResolvedView> {
      &first_resolved_view_,
    };
  }
  {
    auto& view_entry = context.frame_views.emplace_back();
    view_entry.view_id = second_view_id_;
    view_entry.is_scene_view = true;
    view_entry.resolved_view = oxygen::observer_ptr<const ResolvedView> {
      &second_resolved_view_,
    };
  }

  scene_renderer_->RenderViewFamily(context);

  EXPECT_EQ(context.current_view.view_id, oxygen::kInvalidViewId);
  EXPECT_EQ(context.active_view_index, std::numeric_limits<std::size_t>::max());
  EXPECT_EQ(scene_renderer_->GetPublishedViewId(), second_view_id_);
  EXPECT_NE(scene_renderer_->GetPublishedViewFrameBindingsSlot(),
    oxygen::kInvalidShaderVisibleIndex);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  FailedViewDoesNotPublishOrBlockSiblingAndRecovers)
{
  struct Fault final : oxygen::vortex::IViewExtension {
    ViewId failed_view { oxygen::kInvalidViewId };
    bool fail = true;
    unsigned completed = 0U;
    void OnPreRenderViewGpu(
      const oxygen::vortex::ViewRenderGpuContext& hook) override
    {
      if (fail && hook.render_context.current_view.view_id == failed_view) {
        throw std::runtime_error("Injected per-view recording failure");
      }
    }
    void OnPostRenderViewGpu(
      const oxygen::vortex::ViewRenderGpuContext& /*hook*/) override
    {
      ++completed;
    }
  };
  auto fault = std::make_shared<Fault>();
  fault->failed_view = first_view_id_;
  renderer_->RegisterViewExtension(fault);
  StartFrame(1U);
  PrepareSceneForDrawing();
  auto context = RenderContext {};
  context.scene = oxygen::observer_ptr<Scene> { scene_.get() };
  context.frame_slot = oxygen::frame::Slot { 1U };
  context.frame_sequence = oxygen::frame::SequenceNumber { 1U };
  context.view_constants = { .buffer = view_constants_buffer_ };
  for (auto [id, view] : {
         std::pair { first_view_id_, &first_resolved_view_ },
         std::pair { second_view_id_, &second_resolved_view_ },
       }) {
    auto& entry = context.frame_views.emplace_back();
    entry.view_id = id;
    entry.is_scene_view = true;
    entry.resolved_view = oxygen::observer_ptr<const ResolvedView> { view };
  }

  scene_renderer_->RenderViewFamily(context);
  const auto failed = scene_renderer_->InspectViewRenderStatus(first_view_id_);
  if (!failed.has_value()) {
    FAIL() << "Expected a status for the failed view";
  }
  const auto& failed_status = failed.value();
  EXPECT_EQ(failed_status.state, oxygen::vortex::ViewRenderState::kFailed);
  EXPECT_EQ(
    failed_status.failure, oxygen::vortex::ViewRenderFailure::kRecording);
  EXPECT_FALSE(failed_status.IsCaptureEligible(context.frame_sequence));
  EXPECT_FALSE(context.frame_views.at(0).rendered);
  EXPECT_TRUE(context.frame_views.at(1).rendered);
  EXPECT_EQ(fault->completed, 1U);
  EXPECT_EQ(context.current_view.view_id, oxygen::kInvalidViewId);

  fault->fail = false;
  StartFrame(2U);
  context.frame_sequence = oxygen::frame::SequenceNumber { 2U };
  scene_renderer_->RenderViewFamily(context);
  const auto recovered
    = scene_renderer_->InspectViewRenderStatus(first_view_id_);
  if (!recovered.has_value()) {
    FAIL() << "Expected a status for the recovered view";
  }
  const auto& recovered_status = recovered.value();
  EXPECT_TRUE(recovered_status.IsCaptureEligible(context.frame_sequence));
  EXPECT_FALSE(
    recovered_status.IsCaptureEligible(oxygen::frame::SequenceNumber { 1U }));
  EXPECT_TRUE(context.frame_views.at(0).rendered);
  EXPECT_TRUE(context.frame_views.at(1).rendered);
  EXPECT_EQ(fault->completed, 3U);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  RenderViewFamilyPublishesShadowDepthsOnlyForShadowedViews)
{
  std::ignore = AddDirectionalLight("Sun");
  StartFrame(1U);
  PrepareSceneForDrawing();

  auto context = RenderContext {};
  context.scene = oxygen::observer_ptr<Scene> {
    scene_.get(),
  };
  context.frame_slot = oxygen::frame::Slot {
    1U,
  };
  context.frame_sequence = oxygen::frame::SequenceNumber {
    1U,
  };
  context.view_constants = { .buffer = view_constants_buffer_ };
  {
    auto& view_entry = context.frame_views.emplace_back();
    view_entry.view_id = first_view_id_;
    view_entry.is_scene_view = true;
    view_entry.resolved_view = oxygen::observer_ptr<const ResolvedView> {
      &first_resolved_view_,
    };
  }
  {
    auto& view_entry = context.frame_views.emplace_back();
    view_entry.view_id = second_view_id_;
    view_entry.is_scene_view = true;
    view_entry.feature_profile
      = oxygen::vortex::CompositionView::ViewFeatureProfile::kNoShadowing;
    view_entry.feature_mask = oxygen::vortex::ResolveViewFeatureProfileSpec(
      oxygen::vortex::CompositionView::ViewFeatureProfile::kNoShadowing)
                                .feature_mask;
    view_entry.resolved_view = oxygen::observer_ptr<const ResolvedView> {
      &second_resolved_view_,
    };
  }

  scene_renderer_->RenderViewFamily(context);

  const auto* shadow_service
    = RendererPublicationProbe::GetShadowService(*scene_renderer_);
  ASSERT_NE(shadow_service, nullptr);
  EXPECT_NE(shadow_service->ResolveShadowFrameSlot(first_view_id_),
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(shadow_service->ResolveShadowFrameSlot(second_view_id_),
    oxygen::kInvalidShaderVisibleIndex);
}

//! A view that draws only shadows takes the light from nobody: the lit view
//! after it is rendered.
NOLINT_TEST_F(
  SceneRendererDeferredCoreTest, RenderViewFamilyLightsAViewAfterAShadowOnlyOne)
{
  using Profile = oxygen::vortex::CompositionView::ViewFeatureProfile;
  std::ignore = AddDirectionalLight("Sun");
  StartFrame(1U);
  PrepareSceneForDrawing();
  auto context = RenderContext {};
  context.scene = oxygen::observer_ptr<Scene> { scene_.get() };
  context.frame_slot = oxygen::frame::Slot { 1U };
  context.frame_sequence = oxygen::frame::SequenceNumber { 1U };
  context.view_constants = { .buffer = view_constants_buffer_ };
  for (const auto& [id, view, profile] :
    {
      std::tuple {
        first_view_id_, &first_resolved_view_, Profile::kShadowOnly },
      std::tuple { second_view_id_, &second_resolved_view_, Profile::kDefault },
    }) {
    auto& entry = context.frame_views.emplace_back();
    entry.view_id = id;
    entry.is_scene_view = true;
    entry.feature_profile = profile;
    entry.feature_mask
      = oxygen::vortex::ResolveViewFeatureProfileSpec(profile).feature_mask;
    entry.resolved_view = oxygen::observer_ptr<const ResolvedView> { view };
  }

  scene_renderer_->RenderViewFamily(context);

  EXPECT_TRUE(context.frame_views.at(0).rendered);
  EXPECT_TRUE(context.frame_views.at(1).rendered);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  DisabledPrepassKeepsCompletenessDisabledAndPublishesBaseDepth)
{
  StartFrame(1U);

  auto context = RenderContext {};
  context.scene = oxygen::observer_ptr<Scene> {
    scene_.get(),
  };
  context.frame_slot = oxygen::frame::Slot {
    1U,
  };
  context.frame_sequence = oxygen::frame::SequenceNumber {
    1U,
  };
  context.active_view_index = std::size_t {
    0U,
  };
  {
    auto& view_entry = context.frame_views.emplace_back();
    view_entry.view_id = first_view_id_;
    view_entry.is_scene_view = true;
    view_entry.resolved_view = oxygen::observer_ptr<const ResolvedView> {
      &first_resolved_view_,
    };
  }
  context.current_view.view_id = first_view_id_;
  context.current_view.exposure_view_id = first_view_id_;
  context.current_view.resolved_view
    = oxygen::observer_ptr<const ResolvedView> {
        &first_resolved_view_,
      };
  context.current_view.depth_prepass_mode
    = oxygen::vortex::DepthPrePassMode::kDisabled;

  PrepareSceneForDrawing();
  scene_renderer_->OnRender(context);

  EXPECT_EQ(context.current_view.depth_prepass_completeness,
    oxygen::vortex::DepthPrePassCompleteness::kDisabled);
  EXPECT_TRUE(context.current_view.HasValidSceneDepthProduct());
  EXPECT_NE(scene_renderer_->GetSceneTextureBindings().scene_depth_srv,
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(scene_renderer_->GetSceneTextureBindings().partial_depth_srv,
    oxygen::kInvalidShaderVisibleIndex);
}

NOLINT_TEST_F(
  SceneRendererDeferredCoreTest, DepthPrepassPublishesSceneDepthAndPartialDepth)
{
  const auto context = RenderForView(first_view_id_, first_resolved_view_);

  EXPECT_EQ(context.current_view.depth_prepass_completeness,
    oxygen::vortex::DepthPrePassCompleteness::kComplete);
  EXPECT_NE(scene_renderer_->GetSceneTextureBindings().scene_depth_srv,
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(scene_renderer_->GetSceneTextureBindings().partial_depth_srv,
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(scene_renderer_->GetSceneTextureBindings().velocity_srv,
    oxygen::kInvalidShaderVisibleIndex);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  DepthPrepassCompletenessControlsEarlyDepthContract)
{
  const auto context = RenderForView(first_view_id_, first_resolved_view_);

  EXPECT_TRUE(context.current_view.HasPlannedDepthPrePass());
  EXPECT_TRUE(context.current_view.IsEarlyDepthComplete());
  EXPECT_EQ(context.current_view.depth_prepass_completeness,
    oxygen::vortex::DepthPrePassCompleteness::kComplete);
}

NOLINT_TEST(SceneRendererDeferredCoreSurfaceTest,
  ScreenHzbEligibilityDependsOnRequestAndValidDepthInsteadOfCompleteness)
{
  auto view = RenderContext::ViewSpecific {};
  view.depth_prepass_completeness
    = oxygen::vortex::DepthPrePassCompleteness::kIncomplete;
  view.screen_hzb_request.current_furthest = true;

  EXPECT_FALSE(view.CanBuildScreenHzb());

  view.scene_depth_product_valid = true;
  EXPECT_TRUE(view.CanBuildScreenHzb());

  view.screen_hzb_request.current_furthest = false;
  view.screen_hzb_request.current_closest = false;
  EXPECT_FALSE(view.CanBuildScreenHzb());
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  DepthPrepassRecordsRealDrawWorkFromPreparedMetadata)
{
  auto scene_config = SceneTexturesConfig {
    .extent = { 64U, 64U },
    .enable_velocity = true,
    .enable_custom_depth = false,
    .gbuffer_count = 4U,
    .msaa_sample_count = 1U,
  };
  auto depth_prepass
    = oxygen::vortex::DepthPrepassModule(*renderer_, scene_config);
  auto scene_textures = oxygen::vortex::SceneTextures(*graphics_, scene_config);

  auto draw_metadata = MakeBoundDrawMetadata<1>();
  draw_metadata.front().is_indexed = 0U;
  draw_metadata.front().instance_count = 1U;
  draw_metadata.front().vertex_count = 3U;
  draw_metadata.front().flags = oxygen::vortex::PassMask {
    oxygen::vortex::PassMaskBit::kOpaque,
  };

  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.draw_metadata_bytes = std::as_bytes(std::span(draw_metadata));

  auto context = RenderContext {};
  context.frame_slot = oxygen::frame::Slot {
    1U,
  };
  context.current_view.prepared_frame
    = oxygen::observer_ptr<const oxygen::vortex::PreparedSceneFrame> {
        &prepared_frame,
      };
  context.current_view.resolved_view
    = oxygen::observer_ptr<const ResolvedView> {
        &first_resolved_view_,
      };
  context.view_constants = {
    .buffer = graphics_->CreateBuffer({
      .size_bytes = 1024U,
      .usage = oxygen::graphics::BufferUsage::kConstant,
      .memory = oxygen::graphics::BufferMemory::kUpload,
      .debug_name = "SceneRendererDeferredCoreTest.DepthPrepassViewConstants",
    }),
  };

  graphics_->draw_log_.draws.clear();
  graphics_->indirect_log_.draws.clear();
  graphics_->graphics_pipeline_log_.binds.clear();

  depth_prepass.SetConfig(oxygen::vortex::DepthPrepassConfig {
    .mode = oxygen::vortex::DepthPrePassMode::kOpaqueAndMasked,
    .write_velocity = true,
  });
  {
    auto recorder = graphics_->AcquireCommandRecorder(
      graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test stage");
    depth_prepass.ExecutePhase1(context, *recorder, scene_textures);
    depth_prepass.ExecutePhase2(context, *recorder, scene_textures);
  }

  // The draw is one GPU-compacted indirect command with a GPU count.
  EXPECT_TRUE(graphics_->draw_log_.draws.empty());
  ASSERT_EQ(graphics_->indirect_log_.draws.size(), 1U);
  const auto& indirect = graphics_->indirect_log_.draws.front().execution_desc;
  EXPECT_EQ(indirect.command_count.get(), 1U);
  EXPECT_NE(indirect.count_buffer, nullptr);
  ASSERT_FALSE(graphics_->graphics_pipeline_log_.binds.empty());
  EXPECT_EQ(graphics_->graphics_pipeline_log_.binds.back().desc.GetName(),
    "Vortex.DepthPrepass.OpaqueVelocity");
  EXPECT_TRUE(depth_prepass.HasPublishedDepthProducts());
  EXPECT_EQ(depth_prepass.GetCompleteness(),
    oxygen::vortex::DepthPrePassCompleteness::kComplete);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  BasePassLeavesSceneColorAndGBuffersInvalidUntilStage10)
{
  auto scene_renderer = SceneRenderer(*renderer_, *graphics_,
    SceneTexturesConfig {
      .extent = { 64U, 64U },
      .enable_velocity = true,
      .enable_custom_depth = true,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    },
    ShadingMode::kDeferred);

  scene_renderer.PublishDepthPrepassProducts();
  scene_renderer.PublishBasePassVelocity();

  auto bindings = scene_renderer.GetSceneTextureBindings();
  EXPECT_EQ(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.scene_color_uav, oxygen::kInvalidShaderVisibleIndex);
  for (const auto gbuffer_srv : bindings.gbuffer_srvs) {
    EXPECT_EQ(gbuffer_srv, oxygen::kInvalidShaderVisibleIndex);
  }
  EXPECT_NE(bindings.scene_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.partial_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.velocity_srv, oxygen::kInvalidShaderVisibleIndex);

  auto stage10_context = RenderContext {};
  stage10_context.scene = oxygen::observer_ptr<Scene> {
    scene_.get(),
  };
  stage10_context.frame_slot = oxygen::frame::Slot {
    1U,
  };
  stage10_context.frame_sequence = oxygen::frame::SequenceNumber {
    1U,
  };
  stage10_context.current_view.view_id = first_view_id_;
  stage10_context.current_view.exposure_view_id = first_view_id_;
  stage10_context.current_view.resolved_view
    = oxygen::observer_ptr<const ResolvedView> {
        &first_resolved_view_,
      };
  stage10_context.view_constants = { .buffer = view_constants_buffer_ };
  // Stage 10 republishes on the view's pre-scene record.
  scene_renderer.PublishViewFrameBindings(stage10_context.current_view.view_id,
    ViewFrameBindings {}, oxygen::kInvalidShaderVisibleIndex);
  ASSERT_TRUE(
    scene_renderer.PublishDeferredBasePassSceneTextures(stage10_context));

  bindings = scene_renderer.GetSceneTextureBindings();
  EXPECT_NE(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.scene_color_uav, oxygen::kInvalidShaderVisibleIndex);
  for (std::size_t i = 0;
    i < static_cast<std::size_t>(oxygen::vortex::GBufferIndex::kActiveCount);
    ++i) {
    EXPECT_NE(bindings.gbuffer_srvs.at(i), oxygen::kInvalidShaderVisibleIndex);
  }
  EXPECT_EQ(bindings.gbuffer_srvs.at(static_cast<std::size_t>(
              oxygen::vortex::GBufferIndex::kShadowFactors)),
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(static_cast<std::size_t>(
              oxygen::vortex::GBufferIndex::kWorldTangent)),
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.stencil_srv, oxygen::kInvalidShaderVisibleIndex);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  BasePassLeavesSceneColorAndGBuffersInvalidAtStage9WithoutVelocity)
{
  auto scene_renderer = SceneRenderer(*renderer_, *graphics_,
    SceneTexturesConfig {
      .extent = { 64U, 64U },
      .enable_velocity = false,
      .enable_custom_depth = true,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    },
    ShadingMode::kDeferred);

  scene_renderer.PublishDepthPrepassProducts();
  scene_renderer.PublishBasePassVelocity();

  const auto& bindings = scene_renderer.GetSceneTextureBindings();
  EXPECT_EQ(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.scene_color_uav, oxygen::kInvalidShaderVisibleIndex);
  for (const auto gbuffer_srv : bindings.gbuffer_srvs) {
    EXPECT_EQ(gbuffer_srv, oxygen::kInvalidShaderVisibleIndex);
  }
  EXPECT_NE(bindings.scene_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.partial_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.velocity_srv, oxygen::kInvalidShaderVisibleIndex);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  ForwardBasePassPublishesColorAndDepthWithoutGBuffers)
{
  StartFrame(1U);

  auto context = RenderContext {};
  context.scene = oxygen::observer_ptr<Scene> {
    scene_.get(),
  };
  context.frame_slot = oxygen::frame::Slot {
    1U,
  };
  context.frame_sequence = oxygen::frame::SequenceNumber {
    1U,
  };
  context.active_view_index = std::size_t {
    0U,
  };
  {
    auto& view_entry = context.frame_views.emplace_back();
    view_entry.view_id = first_view_id_;
    view_entry.is_scene_view = true;
    view_entry.resolved_view = oxygen::observer_ptr<const ResolvedView> {
      &first_resolved_view_,
    };
  }
  context.current_view.view_id = first_view_id_;
  context.current_view.exposure_view_id = first_view_id_;
  context.current_view.resolved_view
    = oxygen::observer_ptr<const ResolvedView> {
        &first_resolved_view_,
      };
  context.current_view.shading_mode_override = ShadingMode::kForward;
  context.view_constants = {
    .buffer = graphics_->CreateBuffer({
      .size_bytes = 1024U,
      .usage = oxygen::graphics::BufferUsage::kConstant,
      .memory = oxygen::graphics::BufferMemory::kUpload,
      .debug_name = "SceneRendererDeferredCoreTest.ForwardModeViewConstants",
    }),
  };
  auto published_bindings = ViewFrameBindings {};
  published_bindings.scene_texture_frame_slot = oxygen::ShaderVisibleIndex {
    9001U,
  };
  scene_renderer_->PublishViewFrameBindings(first_view_id_, published_bindings,
    oxygen::ShaderVisibleIndex {
      9002U,
    });

  PrepareSceneForDrawing();
  scene_renderer_->OnRender(context);

  const auto& bindings = scene_renderer_->GetSceneTextureBindings();
  EXPECT_EQ(
    scene_renderer_->GetEffectiveShadingMode(context), ShadingMode::kForward);
  EXPECT_NE(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.scene_color_uav, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_TRUE(
    scene_renderer_->GetSceneTextureExtracts().resolved_scene_color.valid);
  for (const auto gbuffer_srv : bindings.gbuffer_srvs) {
    EXPECT_EQ(gbuffer_srv, oxygen::kInvalidShaderVisibleIndex);
  }
  EXPECT_NE(bindings.scene_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.partial_depth_srv, oxygen::kInvalidShaderVisibleIndex);
}

NOLINT_TEST_F(
  SceneRendererDeferredCoreTest, BasePassSolidForwardWritesSceneColor)
{
  auto scene_config = SceneTexturesConfig {
    .extent = { 64U, 64U },
    .enable_velocity = true,
    .enable_custom_depth = false,
    .gbuffer_count = 4U,
    .msaa_sample_count = 1U,
  };
  auto base_pass = oxygen::vortex::BasePassModule(*renderer_, scene_config);
  auto scene_textures = oxygen::vortex::SceneTextures(*graphics_, scene_config);

  auto draw_metadata = MakeBoundDrawMetadata<1>();
  draw_metadata.front().is_indexed = 0U;
  draw_metadata.front().vertex_count = 3U;
  draw_metadata.front().instance_count = 1U;
  draw_metadata.front().flags = oxygen::vortex::PassMask {
    oxygen::vortex::PassMaskBit::kOpaque,
  };

  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.draw_metadata_bytes = std::as_bytes(std::span(draw_metadata));

  auto context = RenderContext {};
  context.frame_slot = oxygen::frame::Slot {
    1U,
  };
  context.current_view.prepared_frame
    = oxygen::observer_ptr<const oxygen::vortex::PreparedSceneFrame> {
        &prepared_frame,
      };
  context.current_view.resolved_view
    = oxygen::observer_ptr<const ResolvedView> {
        &first_resolved_view_,
      };
  context.view_constants = {
    .buffer = graphics_->CreateBuffer({
      .size_bytes = 1024U,
      .usage = oxygen::graphics::BufferUsage::kConstant,
      .memory = oxygen::graphics::BufferMemory::kUpload,
      .debug_name = "SceneRendererDeferredCoreTest.ForwardBasePassConstants",
    }),
  };

  graphics_->draw_log_.draws.clear();
  graphics_->indirect_log_.draws.clear();
  graphics_->graphics_pipeline_log_.binds.clear();

  base_pass.SetConfig(oxygen::vortex::BasePassConfig {
    .write_velocity = true,
    .early_z_pass_done = true,
    .shading_mode = ShadingMode::kForward,
    .render_mode = oxygen::vortex::RenderMode::kSolid,
  });

  const auto result = base_pass.Execute(context,
    *graphics_->AcquireCommandRecorder(
      graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test stage"),
    scene_textures);

  EXPECT_FALSE(result.published_base_pass_products);
  EXPECT_TRUE(result.completed_velocity_for_dynamic_geometry);
  EXPECT_FALSE(result.wrote_velocity_target);
  EXPECT_TRUE(result.wrote_scene_color);
  EXPECT_EQ(result.draw_count, 1U);
  // The draw is one GPU-compacted indirect command with a GPU count.
  EXPECT_TRUE(graphics_->draw_log_.draws.empty());
  ASSERT_EQ(graphics_->indirect_log_.draws.size(), 1U);
  const auto& indirect = graphics_->indirect_log_.draws.front().execution_desc;
  EXPECT_EQ(indirect.command_count.get(), 1U);
  EXPECT_NE(indirect.count_buffer, nullptr);
  ASSERT_FALSE(graphics_->graphics_pipeline_log_.binds.empty());
  EXPECT_EQ(graphics_->graphics_pipeline_log_.binds.back().desc.GetName(),
    "Vortex.BasePass.Forward.Opaque");
  EXPECT_EQ(graphics_->graphics_pipeline_log_.binds.back()
              .desc.FramebufferLayout()
              .color_target_formats.size(),
    1U);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest, BasePassWireframeRunsInForwardMode)
{
  auto scene_config = SceneTexturesConfig {
    .extent = { 64U, 64U },
    .enable_velocity = false,
    .enable_custom_depth = false,
    .gbuffer_count = 4U,
    .msaa_sample_count = 1U,
  };
  auto base_pass = oxygen::vortex::BasePassModule(*renderer_, scene_config);
  auto scene_textures = oxygen::vortex::SceneTextures(*graphics_, scene_config);

  auto draw_metadata = MakeBoundDrawMetadata<1>();
  draw_metadata.front().is_indexed = 0U;
  draw_metadata.front().vertex_count = 3U;
  draw_metadata.front().instance_count = 1U;
  draw_metadata.front().flags = oxygen::vortex::PassMask {
    oxygen::vortex::PassMaskBit::kOpaque,
  };

  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.draw_metadata_bytes = std::as_bytes(std::span(draw_metadata));

  auto context = RenderContext {};
  context.frame_slot = oxygen::frame::Slot {
    1U,
  };
  context.current_view.prepared_frame
    = oxygen::observer_ptr<const oxygen::vortex::PreparedSceneFrame> {
        &prepared_frame,
      };
  context.current_view.resolved_view
    = oxygen::observer_ptr<const ResolvedView> {
        &first_resolved_view_,
      };
  context.view_constants = {
    .buffer = graphics_->CreateBuffer({
      .size_bytes = 1024U,
      .usage = oxygen::graphics::BufferUsage::kConstant,
      .memory = oxygen::graphics::BufferMemory::kUpload,
      .debug_name = "SceneRendererDeferredCoreTest.ForwardWireframeConstants",
    }),
  };

  graphics_->draw_log_.draws.clear();
  graphics_->indirect_log_.draws.clear();
  graphics_->graphics_pipeline_log_.binds.clear();

  base_pass.SetConfig(oxygen::vortex::BasePassConfig {
    .write_velocity = false,
    .early_z_pass_done = false,
    .shading_mode = ShadingMode::kForward,
    .render_mode = oxygen::vortex::RenderMode::kWireframe,
  });

  const auto result = base_pass.Execute(context,
    *graphics_->AcquireCommandRecorder(
      graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test stage"),
    scene_textures);

  EXPECT_FALSE(result.published_base_pass_products);
  EXPECT_TRUE(result.completed_velocity_for_dynamic_geometry);
  EXPECT_FALSE(result.wrote_velocity_target);
  EXPECT_TRUE(result.wrote_scene_color);
  EXPECT_EQ(result.draw_count, 1U);
  // The draw is one GPU-compacted indirect command with a GPU count.
  EXPECT_TRUE(graphics_->draw_log_.draws.empty());
  ASSERT_EQ(graphics_->indirect_log_.draws.size(), 1U);
  const auto& indirect = graphics_->indirect_log_.draws.front().execution_desc;
  EXPECT_EQ(indirect.command_count.get(), 1U);
  EXPECT_NE(indirect.count_buffer, nullptr);
  ASSERT_FALSE(graphics_->graphics_pipeline_log_.binds.empty());
  EXPECT_EQ(graphics_->graphics_pipeline_log_.binds.back().desc.GetName(),
    "Vortex.BasePass.Wireframe");
}

//! A geometry view debug mode draws the scene's geometry straight to scene
//! color with that mode's debug pixel shader, in deferred shading, and
//! publishes no GBuffer for lighting to consume.
NOLINT_TEST_F(
  SceneRendererDeferredCoreTest, BasePassGeometryDebugModesDrawTheGeometryView)
{
  struct ModeCase {
    oxygen::vortex::ShaderDebugMode mode;
    std::string_view pipeline_name;
  };
  for (const auto& [mode, pipeline_name] : std::array {
         ModeCase {
           .mode = oxygen::vortex::ShaderDebugMode::kTextureCoordinates,
           .pipeline_name = "Vortex.BasePass.GeometryView.TextureCoordinates",
         },
         ModeCase {
           .mode = oxygen::vortex::ShaderDebugMode::kTangentFrameCheck,
           .pipeline_name = "Vortex.BasePass.GeometryView.TangentFrameCheck",
         },
       }) {
    SCOPED_TRACE(pipeline_name);
    auto scene_config = SceneTexturesConfig {
      .extent = { 64U, 64U },
      .enable_velocity = false,
      .enable_custom_depth = false,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    };
    auto base_pass = oxygen::vortex::BasePassModule(*renderer_, scene_config);
    auto scene_textures
      = oxygen::vortex::SceneTextures(*graphics_, scene_config);

    auto draw_metadata = MakeBoundDrawMetadata<1>();
    draw_metadata.front().is_indexed = 0U;
    draw_metadata.front().vertex_count = 3U;
    draw_metadata.front().instance_count = 1U;
    draw_metadata.front().flags = oxygen::vortex::PassMask {
      oxygen::vortex::PassMaskBit::kOpaque,
    };

    auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
    prepared_frame.draw_metadata_bytes
      = std::as_bytes(std::span(draw_metadata));

    auto context = RenderContext {};
    context.frame_slot = oxygen::frame::Slot {
      1U,
    };
    context.current_view.prepared_frame
      = oxygen::observer_ptr<const oxygen::vortex::PreparedSceneFrame> {
          &prepared_frame,
        };
    context.current_view.resolved_view
      = oxygen::observer_ptr<const ResolvedView> {
          &first_resolved_view_,
        };
    context.view_constants = {
      .buffer = graphics_->CreateBuffer({
        .size_bytes = 1024U,
        .usage = oxygen::graphics::BufferUsage::kConstant,
        .memory = oxygen::graphics::BufferMemory::kUpload,
        .debug_name = "SceneRendererDeferredCoreTest.GeometryViewConstants",
      }),
    };

    graphics_->graphics_pipeline_log_.binds.clear();
    base_pass.SetConfig(oxygen::vortex::BasePassConfig {
      .write_velocity = false,
      .early_z_pass_done = false,
      .shading_mode = ShadingMode::kDeferred,
      .render_mode = oxygen::vortex::RenderMode::kSolid,
      .shader_debug_mode = mode,
    });

    const auto result = base_pass.Execute(context,
      *graphics_->AcquireCommandRecorder(
        graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
        "Test stage"),
      scene_textures);

    EXPECT_FALSE(result.published_base_pass_products);
    EXPECT_TRUE(result.wrote_scene_color);
    EXPECT_EQ(result.draw_count, 1U);
    ASSERT_FALSE(graphics_->graphics_pipeline_log_.binds.empty());
    EXPECT_EQ(graphics_->graphics_pipeline_log_.binds.back().desc.GetName(),
      pipeline_name);
  }
}

NOLINT_TEST_F(
  SceneRendererDeferredCoreTest, BasePassCompletesVelocityForDynamicGeometry)
{
  auto scene_config = SceneTexturesConfig {
    .extent = { 64U, 64U },
    .enable_velocity = true,
    .enable_custom_depth = false,
    .gbuffer_count = 4U,
    .msaa_sample_count = 1U,
  };
  auto base_pass = oxygen::vortex::BasePassModule(*renderer_, scene_config);
  auto scene_textures = oxygen::vortex::SceneTextures(*graphics_, scene_config);

  auto render_items
    = std::vector<oxygen::vortex::sceneprep::RenderItemData>(1U);
  render_items.front().main_view_visible = true;

  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.render_items
    = std::span<const oxygen::vortex::sceneprep::RenderItemData>(
      render_items.data(), render_items.size());

  auto context = RenderContext {};
  context.frame_slot = oxygen::frame::Slot {
    1U,
  };
  context.current_view.prepared_frame
    = oxygen::observer_ptr<const oxygen::vortex::PreparedSceneFrame> {
        &prepared_frame,
      };
  context.view_constants = {
    .buffer = graphics_->CreateBuffer({
      .size_bytes = 1024U,
      .usage = oxygen::graphics::BufferUsage::kConstant,
      .memory = oxygen::graphics::BufferMemory::kUpload,
      .debug_name = "SceneRendererDeferredCoreTest.BasePassViewConstants",
    }),
  };

  base_pass.SetConfig(oxygen::vortex::BasePassConfig {
    .write_velocity = true,
    .early_z_pass_done = false,
    .shading_mode = ShadingMode::kDeferred,
  });

  const auto result = base_pass.Execute(context,
    *graphics_->AcquireCommandRecorder(
      graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test stage"),
    scene_textures);

  EXPECT_TRUE(result.published_base_pass_products);
  EXPECT_TRUE(result.completed_velocity_for_dynamic_geometry);
  EXPECT_TRUE(result.wrote_velocity_target);
  EXPECT_EQ(result.draw_count, 1U);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  BasePassVelocityAuxiliaryChainPreservesDepthAndRetiresIntermediates)
{
  auto scene_config = SceneTexturesConfig {
    .extent = { 64U, 64U },
    .enable_velocity = true,
    .enable_custom_depth = false,
    .gbuffer_count = 4U,
    .msaa_sample_count = 1U,
  };
  auto base_pass = std::make_unique<oxygen::vortex::BasePassModule>(
    *renderer_, scene_config);
  graphics_->GetDeferredReclaimer().OnBeginFrame(oxygen::frame::Slot {
    1U,
  });
  auto scene_textures = oxygen::vortex::SceneTextures(*graphics_, scene_config);

  auto render_items
    = std::vector<oxygen::vortex::sceneprep::RenderItemData>(2U);
  render_items.front().main_view_visible = true;
  render_items.back().main_view_visible = true;

  auto draw_metadata = MakeBoundDrawMetadata<2>();
  for (auto& metadata : draw_metadata) {
    metadata.is_indexed = 0U;
    metadata.vertex_count = 3U;
    metadata.instance_count = 1U;
    metadata.flags = oxygen::vortex::PassMask {
      oxygen::vortex::PassMaskBit::kOpaque,
    };
  }

  auto current_status = std::array<
    oxygen::vortex::MotionVectorStatusPublication, 1U> {
    oxygen::vortex::MotionVectorStatusPublication {
      .contract_hash = 0x1234U,
      .capability_flags
      = static_cast<std::uint32_t>(oxygen::vortex::
            MotionPublicationCapabilityBits::kUsesMotionVectorWorldOffset)
        | static_cast<std::uint32_t>(
          oxygen::vortex::MotionPublicationCapabilityBits::kHasRuntimePayload),
      .parameter_block0 = { 0.1F, 0.0F, 0.0F, 0.0F },
    },
  };
  auto previous_status = current_status;

  auto velocity_metadata
    = std::array<oxygen::vortex::VelocityDrawMetadata, 2U> {};
  velocity_metadata.front().current_motion_vector_status_index = 0U;
  velocity_metadata.front().previous_motion_vector_status_index = 0U;
  velocity_metadata.front().publication_flags
    = static_cast<std::uint32_t>(oxygen::vortex::
          VelocityDrawPublicationFlagBits::kCurrentMotionVectorStatusValid)
    | static_cast<std::uint32_t>(oxygen::vortex::
        VelocityDrawPublicationFlagBits::kPreviousMotionVectorStatusValid);

  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.render_items
    = std::span<const oxygen::vortex::sceneprep::RenderItemData>(
      render_items.data(), render_items.size());
  prepared_frame.draw_metadata_bytes
    = std::as_bytes(std::span<const oxygen::vortex::DrawMetadata>(
      draw_metadata.data(), draw_metadata.size()));
  prepared_frame.current_motion_vector_status_publications
    = std::span<const oxygen::vortex::MotionVectorStatusPublication>(
      current_status.data(), current_status.size());
  prepared_frame.previous_motion_vector_status_publications
    = std::span<const oxygen::vortex::MotionVectorStatusPublication>(
      previous_status.data(), previous_status.size());
  prepared_frame.velocity_draw_metadata
    = std::span<const oxygen::vortex::VelocityDrawMetadata>(
      velocity_metadata.data(), velocity_metadata.size());

  auto context = RenderContext {};
  context.frame_slot = oxygen::frame::Slot {
    1U,
  };
  context.current_view.prepared_frame
    = oxygen::observer_ptr<const oxygen::vortex::PreparedSceneFrame> {
        &prepared_frame,
      };
  context.view_constants = {
    .buffer = graphics_->CreateBuffer({
      .size_bytes = 1024U,
      .usage = oxygen::graphics::BufferUsage::kConstant,
      .memory = oxygen::graphics::BufferMemory::kUpload,
      .debug_name = "SceneRendererDeferredCoreTest.MvwoAux.ViewConstants",
    }),
  };

  graphics_->draw_log_.draws.clear();
  graphics_->texture_copy_log_.copies.clear();
  graphics_->compute_pipeline_log_.binds.clear();
  graphics_->dispatch_log_.dispatches.clear();
  graphics_->clear_framebuffer_log_.clears.clear();

  base_pass->SetConfig(oxygen::vortex::BasePassConfig {
    .write_velocity = true,
    .early_z_pass_done = true,
    .shading_mode = ShadingMode::kDeferred,
  });

  const auto result = base_pass->Execute(context,
    *graphics_->AcquireCommandRecorder(
      graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test stage"),
    scene_textures);

  EXPECT_TRUE(result.published_base_pass_products);
  EXPECT_TRUE(result.completed_velocity_for_dynamic_geometry);
  EXPECT_TRUE(result.wrote_velocity_target);
  EXPECT_EQ(result.draw_count, 2U);
  ASSERT_EQ(graphics_->texture_copy_log_.copies.size(), 1U);
  EXPECT_EQ(graphics_->texture_copy_log_.copies.front().src,
    scene_textures.GetVelocity());
  EXPECT_NE(graphics_->texture_copy_log_.copies.front().dst,
    scene_textures.GetVelocity());
  EXPECT_TRUE(graphics_->draw_log_.draws.empty());
  ASSERT_EQ(graphics_->indirect_log_.draws.size(), 2U);
  EXPECT_EQ(
    graphics_->indirect_log_.draws.front().execution_desc.command_count.get(),
    2U);
  EXPECT_EQ(
    graphics_->indirect_log_.draws.back().execution_desc.command_count.get(),
    1U);
  constexpr auto kListCompactionDispatches = 3U;
  EXPECT_EQ(graphics_->dispatch_log_.dispatches.size(),
    1U + (2U * kListCompactionDispatches));
  EXPECT_TRUE(std::ranges::any_of(
    graphics_->compute_pipeline_log_.binds, [](const auto& bind) -> bool {
      return bind.desc.GetName() == "Vortex.BasePass.VelocityMerge";
    }));
  EXPECT_TRUE(std::ranges::any_of(
    graphics_->clear_framebuffer_log_.clears, [](const auto& clear) -> bool {
      return clear.color_attachment_count == 1U && !clear.has_depth_attachment
        && !clear.depth_clear_requested && !clear.stencil_clear_requested;
    }));
  EXPECT_FALSE(std::ranges::any_of(
    graphics_->clear_framebuffer_log_.clears, [](const auto& clear) -> bool {
      return clear.color_attachment_count == 1U && clear.has_depth_attachment;
    }));
  const auto intermediates
    = RendererPublicationProbe::VelocityIntermediates(*base_pass);
  auto& registry = graphics_->GetResourceRegistry();
  std::array<oxygen::graphics::TextureViewDescription, 2> descriptions;
  std::array<std::optional<oxygen::ShaderVisibleIndex>, 2> descriptors;
  for (std::size_t i = 0; i < intermediates.size(); ++i) {
    ASSERT_NE(intermediates.at(i), nullptr);
    descriptions.at(i) = {
      .view_type = oxygen::graphics::ResourceViewType::kTexture_SRV,
      .visibility = oxygen::graphics::DescriptorVisibility::kShaderVisible,
      .format = intermediates.at(i)->GetDescriptor().format,
      .dimension = intermediates.at(i)->GetDescriptor().texture_type,
      .sub_resources = oxygen::graphics::TextureSubResourceSet::EntireTexture(),
    };
    descriptors.at(i) = registry.FindShaderVisibleIndex(
      *intermediates.at(i), descriptions.at(i));
    if (!descriptors.at(i).has_value()) {
      FAIL() << "Expected descriptors.at(i) to have a value";
    }
  }
  base_pass.reset();
  graphics_->GetDeferredReclaimer().OnBeginFrame(oxygen::frame::Slot {
    2U,
  });
  for (std::size_t i = 0; i < intermediates.size(); ++i) {
    EXPECT_EQ(
      registry.FindShaderVisibleIndex(*intermediates.at(i), descriptions.at(i)),
      descriptors.at(i));
  }
  graphics_->GetDeferredReclaimer().OnBeginFrame(oxygen::frame::Slot {
    1U,
  });
  for (const auto& texture : intermediates) {
    EXPECT_FALSE(registry.Contains(*texture));
  }
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  BasePassRequiresPreparedFrameBeforePublishingProducts)
{
  auto scene_config = SceneTexturesConfig {
    .extent = { 64U, 64U },
    .enable_velocity = true,
    .enable_custom_depth = false,
    .gbuffer_count = 4U,
    .msaa_sample_count = 1U,
  };
  auto base_pass = oxygen::vortex::BasePassModule(*renderer_, scene_config);
  auto scene_textures = oxygen::vortex::SceneTextures(*graphics_, scene_config);
  auto context = RenderContext {};
  context.frame_slot = oxygen::frame::Slot {
    1U,
  };
  context.view_constants = {
    .buffer = graphics_->CreateBuffer({
      .size_bytes = 1024U,
      .usage = oxygen::graphics::BufferUsage::kConstant,
      .memory = oxygen::graphics::BufferMemory::kUpload,
      .debug_name = "SceneRendererDeferredCoreTest.BasePassGuardViewConstants",
    }),
  };

  base_pass.SetConfig(oxygen::vortex::BasePassConfig {
    .write_velocity = true,
    .early_z_pass_done = false,
    .shading_mode = ShadingMode::kDeferred,
  });

  const auto result = base_pass.Execute(context,
    *graphics_->AcquireCommandRecorder(
      graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test stage"),
    scene_textures);

  EXPECT_FALSE(result.published_base_pass_products);
  EXPECT_FALSE(result.completed_velocity_for_dynamic_geometry);
  EXPECT_FALSE(result.wrote_velocity_target);
  EXPECT_EQ(result.draw_count, 0U);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  DeferredDebugVisualizationRoutesSupportedModesThroughSceneRenderer)
{
  std::ignore = AddDirectionalLight("DebugKeyLight");

  struct DebugCase {
    ShaderDebugMode mode {
      ShaderDebugMode::kDisabled,
    };
    const char* pipeline_name {
      nullptr,
    };
  };

  const auto cases = std::array<DebugCase, 14U> {
    DebugCase {
      .mode = ShaderDebugMode::kBaseColor,
      .pipeline_name = "Vortex.DebugVisualization.BaseColor",
    },
    DebugCase {
      .mode = ShaderDebugMode::kWorldNormals,
      .pipeline_name = "Vortex.DebugVisualization.WorldNormals",
    },
    DebugCase {
      .mode = ShaderDebugMode::kRoughness,
      .pipeline_name = "Vortex.DebugVisualization.Roughness",
    },
    DebugCase {
      .mode = ShaderDebugMode::kMetalness,
      .pipeline_name = "Vortex.DebugVisualization.Metalness",
    },
    DebugCase {
      .mode = ShaderDebugMode::kSceneDepthRaw,
      .pipeline_name = "Vortex.DebugVisualization.SceneDepthRaw",
    },
    DebugCase {
      .mode = ShaderDebugMode::kSceneDepthLinear,
      .pipeline_name = "Vortex.DebugVisualization.SceneDepthLinear",
    },
    DebugCase {
      .mode = ShaderDebugMode::kLightCullingHeatMap,
      .pipeline_name = "Vortex.DebugVisualization.LightCullingHeatMap",
    },
    DebugCase {
      .mode = ShaderDebugMode::kDepthSlice,
      .pipeline_name = "Vortex.DebugVisualization.DepthSlice",
    },
    DebugCase {
      .mode = ShaderDebugMode::kClusterIndex,
      .pipeline_name = "Vortex.DebugVisualization.ClusterIndex",
    },
    DebugCase {
      .mode = ShaderDebugMode::kIblRawSky,
      .pipeline_name = "Vortex.DebugVisualization.IblRawSky",
    },
    DebugCase {
      .mode = ShaderDebugMode::kIblIrradiance,
      .pipeline_name = "Vortex.DebugVisualization.IblIrradiance",
    },
    DebugCase {
      .mode = ShaderDebugMode::kIblNoBrdfLut,
      .pipeline_name = "Vortex.DebugVisualization.IblNoBrdfLut",
    },
    DebugCase {
      .mode = ShaderDebugMode::kIblSpecular,
      .pipeline_name = "Vortex.DebugVisualization.IblSpecular",
    },
    DebugCase {
      .mode = ShaderDebugMode::kIblFaceIndex,
      .pipeline_name = "Vortex.DebugVisualization.IblFaceIndex",
    },
  };

  for (const auto& debug_case : cases) {
    SCOPED_TRACE(std::string(to_string(debug_case.mode)));
    graphics_->draw_log_.draws.clear();
    graphics_->graphics_pipeline_log_.binds.clear();

    std::ignore
      = RenderForView(first_view_id_, first_resolved_view_, debug_case.mode);

    EXPECT_FALSE(scene_renderer_->GetLastDeferredLightingState()
        .consumed_published_scene_textures);
    EXPECT_EQ(graphics_->draw_log_.draws.size(), 1U);
    EXPECT_TRUE(std::ranges::any_of(graphics_->graphics_pipeline_log_.binds,
      [&debug_case](const auto& bind) -> bool {
        return bind.desc.GetName() == debug_case.pipeline_name;
      }));
    EXPECT_FALSE(std::ranges::any_of(
      graphics_->graphics_pipeline_log_.binds, [](const auto& bind) -> bool {
        return bind.desc.GetName().starts_with("Vortex.DeferredLight.");
      }));
  }
}

//! The mode list alone decides which lights are drawn.
NOLINT_TEST_F(
  SceneRendererDeferredCoreTest, DebugLightingDrawsTheTermsOfTheMode)
{
  std::ignore = AddDirectionalLight("Sun");
  auto lamp = AddPointLight("Lamp");
  lamp.GetTransform().SetLocalPosition({ 0.0F, 0.0F, -20.0F });
  PrepareSceneForDrawing();
  const auto view = MakePerspectiveResolvedView(64.0F, 64.0F);
  for (const auto mode : {
         ShaderDebugMode::kDirectLighting,
         ShaderDebugMode::kDirectPlusIbl,
         ShaderDebugMode::kIblOnly,
         ShaderDebugMode::kDirectLightGates,
         ShaderDebugMode::kDirectBrdfCore,
       }) {
    SCOPED_TRACE(std::string(to_string(mode)));
    const auto& terms = GetShaderDebugModeInfo(mode).lighting;
    std::ignore = RenderForView(first_view_id_, view, mode);

    const auto& state = scene_renderer_->GetLastDeferredLightingState();
    EXPECT_EQ(state.directional_light_count, terms.directional ? 1U : 0U);
    EXPECT_EQ(state.direct_local_light_pass_count, terms.local ? 1U : 0U);
  }
}

NOLINT_TEST_F(
  SceneRendererDeferredCoreTest, DeferredLightingConsumesPublishedGBuffers)
{
  std::ignore = AddDirectionalLight("KeyLight");

  graphics_->draw_log_.draws.clear();
  graphics_->graphics_pipeline_log_.binds.clear();
  std::ignore = RenderForView(first_view_id_, first_resolved_view_);

  const auto& state = scene_renderer_->GetLastDeferredLightingState();
  const auto& bindings = scene_renderer_->GetSceneTextureBindings();

  EXPECT_TRUE(state.consumed_published_scene_textures);
  EXPECT_EQ(state.published_view_id, first_view_id_);
  EXPECT_EQ(state.published_view_frame_bindings_slot,
    scene_renderer_->GetPublishedViewFrameBindingsSlot());
  EXPECT_EQ(state.published_scene_texture_frame_slot,
    scene_renderer_->GetPublishedViewFrameBindings().scene_texture_frame_slot);
  EXPECT_EQ(state.consumed_scene_depth_srv, bindings.scene_depth_srv);
  for (std::size_t i = 0; i < state.consumed_gbuffer_srvs.size(); ++i) {
    EXPECT_EQ(state.consumed_gbuffer_srvs.at(i), bindings.gbuffer_srvs.at(i));
  }
  EXPECT_EQ(graphics_->draw_log_.draws.size(), 1U);
  EXPECT_TRUE(std::ranges::any_of(
    graphics_->graphics_pipeline_log_.binds, [](const auto& bind) -> bool {
      return bind.desc.GetName() == "Vortex.DeferredLight.Directional";
    }));
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  SingleViewRendersNeverInheritAnotherViewsRecords)
{
  std::ignore = AddDirectionalLight("Sun");
  std::ignore = RenderForView(first_view_id_, first_resolved_view_);
  const auto first
    = scene_renderer_->GetPublishedViewFrameBindings(first_view_id_);
  ASSERT_HAS_VALUE(first);
  ASSERT_TRUE(first->frame_exposure_slot.IsValid());

  std::ignore = RenderForView(second_view_id_, second_resolved_view_);
  const auto second
    = scene_renderer_->GetPublishedViewFrameBindings(second_view_id_);
  ASSERT_HAS_VALUE(second);
  // The second view publishes its own pre-scene record; nothing carries over.
  EXPECT_TRUE(second->frame_exposure_slot.IsValid());
  EXPECT_NE(second->frame_exposure_slot, first->frame_exposure_slot);
  EXPECT_FALSE(
    scene_renderer_->GetPublishedViewFrameBindings(first_view_id_).has_value());
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  DeferredConstantsRemainImmutableAcrossQueuedViews)
{
  using oxygen::vortex::DeferredLightConstants;
  constexpr float kFirstPosition = 1.0F;
  constexpr float kSecondPosition = 2.0F;
  auto point = AddPointLight("MovingPoint");
  point.GetTransform().SetLocalPosition({ kFirstPosition, 0.0F, 0.0F });
  graphics_->buffer_view_log_.events.clear();
  std::ignore = RenderForView(first_view_id_, first_resolved_view_);
  const std::byte* first_constants = nullptr;
  // Local-light records are one structured array per recording.
  for (const auto& event : graphics_->buffer_view_log_.events) {
    if (event.stride != sizeof(DeferredLightConstants)) {
      continue;
    }
    auto value = DeferredLightConstants {};
    std::memcpy(&value, event.data, sizeof(value));
    if (value.light_type == 1U
      && glm::column(value.light_world_matrix, 3).x == kFirstPosition) {
      first_constants = event.data;
      break;
    }
  }
  ASSERT_NE(first_constants, nullptr);
  point.GetTransform().SetLocalPosition({ kSecondPosition, 0.0F, 0.0F });
  std::ignore = RenderForView(second_view_id_, second_resolved_view_);
  auto retained = DeferredLightConstants {};
  std::memcpy(&retained, first_constants, sizeof(retained));
  EXPECT_EQ(glm::column(retained.light_world_matrix, 3).x, kFirstPosition);
}

NOLINT_TEST_F(
  SceneRendererDeferredCoreTest, UnmappableStagingRejectsTheViewAndRecovers)
{
  std::ignore = AddDirectionalLight("Sun");
  // Staging that cannot be mapped publishes no records; the view is rejected
  // instead of drawing with missing bindings.
  graphics_->SetFailMap(true);
  graphics_->draw_log_.draws.clear();
  std::ignore = RenderForView(first_view_id_, first_resolved_view_);
  EXPECT_EQ(scene_renderer_->GetPublishedViewFrameBindingsSlot(),
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_TRUE(graphics_->draw_log_.draws.empty());

  graphics_->SetFailMap(false);
  std::ignore = RenderForView(second_view_id_, second_resolved_view_);
  EXPECT_TRUE(scene_renderer_->GetPublishedViewFrameBindingsSlot().IsValid());
  EXPECT_TRUE(scene_renderer_->GetLastDeferredLightingState()
      .accumulated_into_scene_color);
  EXPECT_EQ(
    scene_renderer_->GetLastDeferredLightingState().directional_light_count,
    1U);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  DeferredLightingRunsThroughLightingServiceAndPublishesLightingBindings)
{
  std::ignore = AddDirectionalLight("KeyLight");

  graphics_->draw_log_.draws.clear();
  graphics_->graphics_pipeline_log_.binds.clear();
  std::ignore = RenderForView(first_view_id_, first_resolved_view_);

  const auto& state = scene_renderer_->GetLastDeferredLightingState();
  EXPECT_TRUE(state.owned_by_lighting_service);
  EXPECT_NE(
    state.published_lighting_frame_slot, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(state.published_lighting_frame_slot,
    scene_renderer_->GetPublishedViewFrameBindings().lighting_frame_slot);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  UnassignedDirectionalRendersWithoutAnAtmosphereSource)
{
  auto node = AddDirectionalLight("StandaloneSource");
  auto source = node.GetLightAs<DirectionalLight>();
  ASSERT_TRUE(source.has_value());
  ASSERT_TRUE(node.GetLight<DirectionalLight>().SetAtmosphereLightSlot(
    oxygen::scene::AtmosphereLightSlot::kNone));
  PrepareSceneForDrawing();
  std::ignore = RenderForView(first_view_id_, first_resolved_view_);
  const auto& selection
    = RendererPublicationProbe::GetFrameLightSelection(*scene_renderer_);
  ASSERT_EQ(selection.directional_lights.size(), 1U);
  EXPECT_EQ(selection.directional_lights.front().source_node, node.GetHandle());
  EXPECT_EQ(selection.directional_lights.front().atmosphere_light_slot,
    oxygen::vortex::kInvalidAtmosphereLightIndex.get());
  EXPECT_EQ(
    scene_renderer_->GetLastDeferredLightingState().directional_light_count,
    1U);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  SecondaryDirectionalRendersWithoutPromotionToPrimary)
{
  auto node = AddDirectionalLight("StandaloneSource");
  auto source = node.GetLightAs<DirectionalLight>();
  ASSERT_TRUE(source.has_value());
  ASSERT_TRUE(node.GetLight<DirectionalLight>().SetAtmosphereLightSlot(
    oxygen::scene::AtmosphereLightSlot::kSecondary));
  PrepareSceneForDrawing();
  std::ignore = RenderForView(first_view_id_, first_resolved_view_);
  const auto& selection
    = RendererPublicationProbe::GetFrameLightSelection(*scene_renderer_);
  ASSERT_EQ(selection.directional_lights.size(), 1U);
  EXPECT_EQ(selection.directional_lights.front().source_node, node.GetHandle());
  EXPECT_EQ(selection.directional_lights.front().atmosphere_light_slot, 1U);
  EXPECT_EQ(
    scene_renderer_->GetLastDeferredLightingState().directional_light_count,
    1U);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  DirectionalLightBindingsPublishDirectionTowardSourceFromNodeForward)
{
  auto sun = AddDirectionalLight("Sun");
  auto sun_light = sun.GetLightAs<DirectionalLight>();
  if (!sun_light.has_value()) {
    FAIL() << "Expected sun_light to have a value";
  }
  auto light = sun.GetLightAs<DirectionalLight>()->get().GetSettings();
  auto& csm = light.cascaded_shadows;
  csm.cascade_count = 3U;
  csm.split_mode = oxygen::scene::DirectionalCsmSplitMode::kManualDistances;
  csm.max_shadow_distance = 96.0F;
  csm.cascade_distances = { 12.0F, 36.0F, 96.0F, 160.0F };
  csm.transition_fraction = 0.2F;
  csm.distance_fadeout_fraction = 0.25F;
  light.common.shadow.bias = 0.001F;
  light.common.shadow.normal_bias = 0.04F;
  ASSERT_TRUE(sun.GetLight<DirectionalLight>().Set(light));
  sun.GetTransform().SetLocalRotation(
    glm::angleAxis(-oxygen::math::HalfPi, oxygen::space::move::Right));
  PrepareSceneForDrawing();

  std::ignore = RenderForView(first_view_id_, first_resolved_view_);

  const auto& selection
    = RendererPublicationProbe::GetFrameLightSelection(*scene_renderer_);
  if (selection.directional_lights.empty()) {
    FAIL() << "Expected a selected directional light";
  }
  EXPECT_NEAR(selection.directional_lights.front().direction.x, 0.0F, 1.0e-5F);
  EXPECT_NEAR(selection.directional_lights.front().direction.y, 0.0F, 1.0e-5F);
  EXPECT_NEAR(selection.directional_lights.front().direction.z, -1.0F, 1.0e-5F);
  EXPECT_EQ(selection.directional_lights.front().atmosphere_light_slot, 0U);
  EXPECT_NE(selection.directional_lights.front().atmosphere_mode_flags
      & oxygen::vortex::kDirectionalLightAtmosphereModeFlagAuthority,
    0U);
  EXPECT_NE(selection.directional_lights.front().shadow_flags
      & oxygen::vortex::kDirectionalLightShadowFlagCastsShadows,
    0U);
  EXPECT_EQ(selection.directional_lights.front().cascade_count, 3U);
  EXPECT_EQ(selection.directional_lights.front().cascade_split_mode,
    oxygen::vortex::FrameDirectionalCsmSplitMode::kManualDistances);
  EXPECT_FLOAT_EQ(
    selection.directional_lights.front().max_shadow_distance, 96.0F);
  EXPECT_FLOAT_EQ(
    selection.directional_lights.front().cascade_distances.at(1), 36.0F);
  EXPECT_FLOAT_EQ(
    selection.directional_lights.front().transition_fraction, 0.2F);
  EXPECT_FLOAT_EQ(
    selection.directional_lights.front().distance_fadeout_fraction, 0.25F);
  EXPECT_FLOAT_EQ(selection.directional_lights.front().shadow_bias, 0.001F);
  EXPECT_FLOAT_EQ(
    selection.directional_lights.front().shadow_normal_bias, 0.04F);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  DirectionalLightSelectionRetainsUnassignedFillAndAssignedSun)
{
  auto fill
    = AddDirectionalLight("Fill", oxygen::scene::AtmosphereLightSlot::kNone);
  auto fill_light = fill.GetLightAs<DirectionalLight>();
  if (!fill_light.has_value()) {
    FAIL() << "Expected fill_light to have a value";
  }
  ASSERT_TRUE(fill.GetLight<DirectionalLight>().SetAffectsWorld(true));
  fill.GetTransform().SetLocalRotation(
    glm::angleAxis(+oxygen::math::HalfPi, oxygen::space::move::Right));

  auto sun = AddDirectionalLight("Sun");
  auto sun_light = sun.GetLightAs<DirectionalLight>();
  if (!sun_light.has_value()) {
    FAIL() << "Expected sun_light to have a value";
  }
  ASSERT_TRUE(sun.GetLight<DirectionalLight>().SetAffectsWorld(true));
  sun.GetTransform().SetLocalRotation(
    glm::angleAxis(-oxygen::math::HalfPi, oxygen::space::move::Right));

  PrepareSceneForDrawing();
  std::ignore = RenderForView(first_view_id_, first_resolved_view_);

  const auto& selection
    = RendererPublicationProbe::GetFrameLightSelection(*scene_renderer_);
  ASSERT_EQ(selection.directional_lights.size(), 2U);
  const auto fill_record
    = std::ranges::find(selection.directional_lights, fill.GetHandle(),
      &oxygen::vortex::FrameDirectionalLightSelection::source_node);
  const auto sun_record
    = std::ranges::find(selection.directional_lights, sun.GetHandle(),
      &oxygen::vortex::FrameDirectionalLightSelection::source_node);
  ASSERT_NE(fill_record, selection.directional_lights.end());
  ASSERT_NE(sun_record, selection.directional_lights.end());
  EXPECT_NEAR(fill_record->direction.z, 1.0F, 1.0e-5F);
  EXPECT_EQ(fill_record->atmosphere_light_slot,
    oxygen::vortex::kInvalidAtmosphereLightIndex.get());
  EXPECT_EQ(fill_record->atmosphere_mode_flags, 0U);
  EXPECT_NEAR(sun_record->direction.z, -1.0F, 1.0e-5F);
  EXPECT_EQ(sun_record->atmosphere_light_slot, 0U);
  EXPECT_EQ(
    scene_renderer_->GetLastDeferredLightingState().directional_light_count,
    2U);
}

NOLINT_TEST_F(
  SceneRendererDeferredCoreTest, DeferredLightingAccumulatesIntoSceneColor)
{
  std::ignore = AddDirectionalLight("Sun");

  graphics_->draw_log_.draws.clear();
  graphics_->graphics_pipeline_log_.binds.clear();
  std::ignore = RenderForView(first_view_id_, first_resolved_view_);

  const auto& state = scene_renderer_->GetLastDeferredLightingState();
  const auto& bindings = scene_renderer_->GetSceneTextureBindings();

  EXPECT_TRUE(state.accumulated_into_scene_color);
  EXPECT_EQ(state.consumed_scene_color_uav, bindings.scene_color_uav);
  EXPECT_EQ(state.directional_light_count, 1U);
  EXPECT_EQ(graphics_->draw_log_.draws.size(), 1U);
  EXPECT_EQ(std::ranges::count_if(graphics_->graphics_pipeline_log_.binds,
              [](const auto& bind) -> bool {
                return bind.desc.GetName()
                  == "Vortex.DeferredLight.Directional";
              }),
    1);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  Stage8PublishesDirectionalShadowFrameSlotForDeferredLighting)
{
  std::ignore = AddDirectionalLight("Sun");

  const auto context = RenderForView(first_view_id_, first_resolved_view_);
  const auto& published_bindings
    = scene_renderer_->GetPublishedViewFrameBindings();
  const auto& lighting_state = scene_renderer_->GetLastDeferredLightingState();

  EXPECT_NE(
    published_bindings.shadow_frame_slot, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(lighting_state.published_shadow_frame_slot,
    published_bindings.shadow_frame_slot);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  DepthOnlyFeatureProfilePublishesDepthWithoutSceneColorProducts)
{
  const auto context = RenderForView(first_view_id_, first_resolved_view_,
    ShaderDebugMode::kDisabled,
    oxygen::vortex::CompositionView::ViewFeatureProfile::kDepthOnly);
  const auto& bindings = scene_renderer_->GetSceneTextureBindings();
  const auto& lighting_state = scene_renderer_->GetLastDeferredLightingState();

  EXPECT_EQ(context.current_view.depth_prepass_completeness,
    oxygen::vortex::DepthPrePassCompleteness::kComplete);
  EXPECT_NE(bindings.scene_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.scene_color_uav, oxygen::kInvalidShaderVisibleIndex);
  for (const auto gbuffer_srv : bindings.gbuffer_srvs) {
    EXPECT_EQ(gbuffer_srv, oxygen::kInvalidShaderVisibleIndex);
  }
  EXPECT_FALSE(lighting_state.consumed_published_scene_textures);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  ShadowOnlyFeatureProfilePublishesShadowBindingsWithoutSceneColorProducts)
{
  std::ignore = AddDirectionalLight("Sun");

  const auto context = RenderForView(first_view_id_, first_resolved_view_,
    ShaderDebugMode::kDisabled,
    oxygen::vortex::CompositionView::ViewFeatureProfile::kShadowOnly);
  const auto& published_bindings
    = scene_renderer_->GetPublishedViewFrameBindings();
  const auto& bindings = scene_renderer_->GetSceneTextureBindings();
  const auto& lighting_state = scene_renderer_->GetLastDeferredLightingState();

  EXPECT_EQ(context.current_view.depth_prepass_completeness,
    oxygen::vortex::DepthPrePassCompleteness::kDisabled);
  EXPECT_NE(
    published_bindings.shadow_frame_slot, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.scene_color_uav, oxygen::kInvalidShaderVisibleIndex);
  for (const auto gbuffer_srv : bindings.gbuffer_srvs) {
    EXPECT_EQ(gbuffer_srv, oxygen::kInvalidShaderVisibleIndex);
  }
  EXPECT_FALSE(lighting_state.consumed_published_scene_textures);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  NoEnvironmentFeatureProfileSkipsEnvironmentWhileRenderingSceneLighting)
{
  RecreateRendererWithCapabilities(RendererCapabilityFamily::kScenePreparation
    | RendererCapabilityFamily::kDeferredShading
    | RendererCapabilityFamily::kLightingData
    | RendererCapabilityFamily::kEnvironmentLighting);
  InstallAtmosphereEnvironment(false);

  const auto context = RenderForView(first_view_id_, first_resolved_view_,
    ShaderDebugMode::kDisabled,
    oxygen::vortex::CompositionView::ViewFeatureProfile::kNoEnvironment, true,
    true);
  const auto& published_bindings
    = scene_renderer_->GetPublishedViewFrameBindings();
  const auto& bindings = scene_renderer_->GetSceneTextureBindings();
  const auto& environment_state
    = scene_renderer_->GetLastEnvironmentLightingState();
  const auto& lighting_state = scene_renderer_->GetLastDeferredLightingState();

  EXPECT_TRUE(context.current_view.feature_mask.Has(
    oxygen::vortex::CompositionView::ViewFeatureMask::kSceneLighting));
  EXPECT_FALSE(context.current_view.feature_mask.Has(
    oxygen::vortex::CompositionView::ViewFeatureMask::kEnvironment));
  EXPECT_EQ(published_bindings.environment_frame_slot,
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_FALSE(environment_state.published_bindings);
  EXPECT_FALSE(environment_state.stage14_requested);
  EXPECT_FALSE(environment_state.stage15_requested);
  EXPECT_NE(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_TRUE(lighting_state.consumed_published_scene_textures);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  NoShadowingFeatureProfileSkipsShadowProductsWhileRenderingSceneLighting)
{
  std::ignore = AddDirectionalLight("Sun");

  const auto context = RenderForView(first_view_id_, first_resolved_view_,
    ShaderDebugMode::kDisabled,
    oxygen::vortex::CompositionView::ViewFeatureProfile::kNoShadowing);
  const auto& published_bindings
    = scene_renderer_->GetPublishedViewFrameBindings();
  const auto& bindings = scene_renderer_->GetSceneTextureBindings();
  const auto& lighting_state = scene_renderer_->GetLastDeferredLightingState();

  EXPECT_TRUE(context.current_view.feature_mask.Has(
    oxygen::vortex::CompositionView::ViewFeatureMask::kSceneLighting));
  EXPECT_FALSE(context.current_view.feature_mask.Has(
    oxygen::vortex::CompositionView::ViewFeatureMask::kShadows));
  EXPECT_EQ(
    published_bindings.shadow_frame_slot, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(lighting_state.published_shadow_frame_slot,
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_FALSE(lighting_state.consumed_directional_shadow_product);
  EXPECT_TRUE(lighting_state.directional_shadow_surface_srvs.empty());
  EXPECT_NE(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_TRUE(lighting_state.consumed_published_scene_textures);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  NoVolumetricsFeatureProfileKeepsEnvironmentWithoutIntegratedScattering)
{
  RecreateRendererWithCapabilities(RendererCapabilityFamily::kScenePreparation
    | RendererCapabilityFamily::kDeferredShading
    | RendererCapabilityFamily::kLightingData
    | RendererCapabilityFamily::kEnvironmentLighting);
  InstallAtmosphereEnvironment(true);
  std::ignore = AddDirectionalLight("Sun");

  const auto context = RenderForView(first_view_id_, first_resolved_view_,
    ShaderDebugMode::kDisabled,
    oxygen::vortex::CompositionView::ViewFeatureProfile::kNoVolumetrics, true,
    true);
  const auto& published_bindings
    = scene_renderer_->GetPublishedViewFrameBindings();
  const auto& environment_state
    = scene_renderer_->GetLastEnvironmentLightingState();
  const auto& lighting_state = scene_renderer_->GetLastDeferredLightingState();

  EXPECT_TRUE(context.current_view.feature_mask.Has(
    oxygen::vortex::CompositionView::ViewFeatureMask::kEnvironment));
  EXPECT_FALSE(context.current_view.feature_mask.Has(
    oxygen::vortex::CompositionView::ViewFeatureMask::kVolumetrics));
  EXPECT_NE(published_bindings.environment_frame_slot,
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_TRUE(environment_state.published_bindings);
  EXPECT_FALSE(environment_state.stage14_requested);
  EXPECT_FALSE(environment_state.stage14_volumetric_fog_requested);
  EXPECT_FALSE(environment_state.stage14_volumetric_fog_executed);
  EXPECT_FALSE(environment_state.stage14_integrated_light_scattering_valid);
  EXPECT_EQ(environment_state.stage14_integrated_light_scattering_srv,
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_TRUE(environment_state.stage15_requested);
  EXPECT_TRUE(lighting_state.consumed_published_scene_textures);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  DiagnosticsOnlyFeatureProfilePublishesLedgerWithoutSceneProducts)
{
  RecreateRendererWithCapabilities(RendererCapabilityFamily::kScenePreparation
    | RendererCapabilityFamily::kDeferredShading
    | RendererCapabilityFamily::kLightingData
    | RendererCapabilityFamily::kDiagnosticsAndProfiling);
  std::ignore = AddDirectionalLight("DiagnosticsOnlySun");
  renderer_->GetDiagnosticsService().SetEnabledFeatures(
    oxygen::vortex::DiagnosticsFeature::kFrameLedger);
  renderer_->GetDiagnosticsService().BeginFrame(oxygen::frame::SequenceNumber {
    77U,
  });

  const auto context = RenderForView(first_view_id_, first_resolved_view_,
    ShaderDebugMode::kDisabled,
    oxygen::vortex::CompositionView::ViewFeatureProfile::kDiagnosticsOnly);

  renderer_->GetDiagnosticsService().EndFrame();
  const auto snapshot = renderer_->GetDiagnosticsService().GetLatestSnapshot();
  const auto& published_bindings
    = scene_renderer_->GetPublishedViewFrameBindings();
  const auto& bindings = scene_renderer_->GetSceneTextureBindings();
  const auto& extracts = scene_renderer_->GetSceneTextureExtracts();
  const auto& lighting_state = scene_renderer_->GetLastDeferredLightingState();
  const auto& environment_state
    = scene_renderer_->GetLastEnvironmentLightingState();

  EXPECT_TRUE(context.current_view.feature_mask.Has(
    oxygen::vortex::CompositionView::ViewFeatureMask::kDiagnostics));
  EXPECT_FALSE(context.current_view.feature_mask.Has(
    oxygen::vortex::CompositionView::ViewFeatureMask::kSceneLighting));
  EXPECT_EQ(context.current_view.depth_prepass_completeness,
    oxygen::vortex::DepthPrePassCompleteness::kDisabled);
  EXPECT_EQ(bindings.scene_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.partial_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.scene_color_uav, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.custom_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.custom_stencil_srv, oxygen::kInvalidShaderVisibleIndex);
  for (const auto gbuffer_srv : bindings.gbuffer_srvs) {
    EXPECT_EQ(gbuffer_srv, oxygen::kInvalidShaderVisibleIndex);
  }
  EXPECT_FALSE(extracts.resolved_scene_color.valid);
  EXPECT_FALSE(extracts.resolved_scene_depth.valid);
  EXPECT_EQ(
    published_bindings.shadow_frame_slot, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(published_bindings.environment_frame_slot,
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_FALSE(lighting_state.consumed_published_scene_textures);
  EXPECT_FALSE(environment_state.published_bindings);

  const auto* diagnostics_pass
    = FindDiagnosticsPass(snapshot, "Vortex.FeatureVariant.DiagnosticsOnly");
  ASSERT_NE(diagnostics_pass, nullptr);
  EXPECT_TRUE(diagnostics_pass->executed);
  EXPECT_TRUE(std::ranges::contains(diagnostics_pass->outputs,
    std::string {
      "Vortex.DiagnosticsLedger",
    }));
  const auto* diagnostics_product
    = FindDiagnosticsProduct(snapshot, "Vortex.DiagnosticsLedger");
  ASSERT_NE(diagnostics_product, nullptr);
  EXPECT_TRUE(diagnostics_product->published);
  EXPECT_TRUE(diagnostics_product->valid);

  const auto* base_pass
    = FindDiagnosticsPass(snapshot, "Vortex.Stage9.BasePass");
  ASSERT_NE(base_pass, nullptr);
  EXPECT_FALSE(base_pass->executed);
  EXPECT_TRUE(base_pass->outputs.empty());
  const auto* deferred_lighting
    = FindDiagnosticsPass(snapshot, "Vortex.Stage12.DeferredLighting");
  ASSERT_NE(deferred_lighting, nullptr);
  EXPECT_FALSE(deferred_lighting->executed);
  EXPECT_TRUE(deferred_lighting->outputs.empty());
  const auto* translucency
    = FindDiagnosticsPass(snapshot, "Vortex.Stage18.Translucency");
  ASSERT_NE(translucency, nullptr);
  EXPECT_FALSE(translucency->executed);
  EXPECT_TRUE(translucency->outputs.empty());
  const auto* resolve
    = FindDiagnosticsPass(snapshot, "Vortex.Stage21.ResolveSceneColor");
  ASSERT_NE(resolve, nullptr);
  EXPECT_FALSE(resolve->executed);
  EXPECT_TRUE(resolve->outputs.empty());
  EXPECT_TRUE(resolve->missing_inputs.empty());
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  DeferredLightingConsumesDirectionalShadowProductWithoutVsmOrLocalShadowExpansion)
{
  std::ignore = AddDirectionalLight("Sun");
  std::ignore = AddPointLight("PointFill");
  std::ignore = AddSpotLight("SpotRim");

  std::ignore = RenderForView(first_view_id_, first_resolved_view_);

  const auto& lighting_state = scene_renderer_->GetLastDeferredLightingState();
  EXPECT_TRUE(lighting_state.consumed_directional_shadow_product);
  EXPECT_FALSE(lighting_state.directional_shadow_vsm_active);
  EXPECT_GT(lighting_state.directional_shadow_cascade_count, 0U);
  ASSERT_FALSE(lighting_state.directional_shadow_surface_srvs.empty());
  EXPECT_TRUE(lighting_state.directional_shadow_surface_srvs.front().IsValid());
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  DeferredLightingConsumesSpotShadowProductForShadowCastingSpotLight)
{
  auto spot = AddSpotLight("SpotKey");
  auto spot_light = spot.GetLightAs<SpotLight>();
  if (!spot_light.has_value()) {
    FAIL() << "Expected spot_light to have a value";
  }
  auto light = spot.GetLightAs<SpotLight>()->get().GetSettings();
  light.common.casts_shadows = true;
  light.common.shadow.bias = 0.5F;
  light.common.shadow.normal_bias = 0.03F;
  ASSERT_TRUE(spot.GetLight<SpotLight>().Set(light));

  std::ignore = RenderForView(first_view_id_, first_resolved_view_);

  const auto& selection
    = RendererPublicationProbe::GetFrameLightSelection(*scene_renderer_);
  ASSERT_EQ(selection.local_lights.size(), 1U);
  EXPECT_EQ(selection.local_lights.front().source_node, spot.GetHandle());
  EXPECT_NE(selection.local_lights.front().flags
      & oxygen::vortex::kLocalLightFlagCastsShadows,
    0U);

  const auto& lighting_state = scene_renderer_->GetLastDeferredLightingState();
  EXPECT_TRUE(lighting_state.consumed_spot_shadow_product);
  EXPECT_EQ(lighting_state.spot_shadow_count, 1U);
  EXPECT_NE(
    lighting_state.spot_shadow_surface_srv, oxygen::kInvalidShaderVisibleIndex);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  DeferredLightingConsumesPointShadowProductForShadowCastingPointLight)
{
  auto point = AddPointLight("PointKey");
  auto point_light = point.GetLightAs<PointLight>();
  if (!point_light.has_value()) {
    FAIL() << "Expected point_light to have a value";
  }
  auto light = point.GetLightAs<PointLight>()->get().GetSettings();
  light.common.casts_shadows = true;
  light.common.shadow.bias = 0.5F;
  light.common.shadow.normal_bias = 0.03F;
  ASSERT_TRUE(point.GetLight<PointLight>().Set(light));

  std::ignore = RenderForView(first_view_id_, first_resolved_view_);

  const auto& selection
    = RendererPublicationProbe::GetFrameLightSelection(*scene_renderer_);
  ASSERT_EQ(selection.local_lights.size(), 1U);
  EXPECT_EQ(selection.local_lights.front().source_node, point.GetHandle());
  EXPECT_NE(selection.local_lights.front().flags
      & oxygen::vortex::kLocalLightFlagCastsShadows,
    0U);

  const auto& lighting_state = scene_renderer_->GetLastDeferredLightingState();
  EXPECT_TRUE(lighting_state.consumed_point_shadow_product);
  EXPECT_EQ(lighting_state.point_shadow_count, 1U);
  EXPECT_NE(lighting_state.point_shadow_surface_srv,
    oxygen::kInvalidShaderVisibleIndex);
}

NOLINT_TEST_F(
  SceneRendererDeferredCoreTest, DeferredLightingUsesOutsideVolumeLocalLights)
{
  const auto outside_view = MakePerspectiveResolvedView(64.0F, 64.0F);
  auto point = AddPointLight("PointFill");
  auto spot = AddSpotLight("SpotRim");
  point.GetTransform().SetLocalPosition({
    0.0F,
    0.0F,
    -20.0F,
  });
  spot.GetTransform().SetLocalPosition({
    0.0F,
    0.0F,
    -20.0F,
  });
  PrepareSceneForDrawing();

  graphics_->draw_log_.draws.clear();
  graphics_->graphics_pipeline_log_.binds.clear();
  std::ignore = RenderForView(first_view_id_, outside_view);

  const auto& state = scene_renderer_->GetLastDeferredLightingState();

  EXPECT_TRUE(state.used_outside_volume_local_lights);
  EXPECT_FALSE(state.used_camera_inside_local_lights);
  EXPECT_FALSE(state.used_non_perspective_local_lights);
  EXPECT_EQ(state.point_light_count, 1U);
  EXPECT_EQ(state.spot_light_count, 1U);
  EXPECT_EQ(state.local_light_count, 2U);
  EXPECT_EQ(state.outside_volume_local_light_count, state.local_light_count);
  EXPECT_EQ(state.camera_inside_local_light_count, 0U);
  EXPECT_EQ(state.direct_local_light_pass_count, state.local_light_count);
  EXPECT_EQ(state.non_perspective_local_light_count, 0U);
  EXPECT_EQ(graphics_->draw_log_.draws.size(), 2U);
  EXPECT_EQ(std::ranges::count_if(graphics_->graphics_pipeline_log_.binds,
              [](const auto& bind) -> bool {
                return bind.desc.GetName()
                  == "Vortex.DeferredLight.Point.Lighting";
              }),
    1);
  EXPECT_EQ(std::ranges::count_if(graphics_->graphics_pipeline_log_.binds,
              [](const auto& bind) -> bool {
                return bind.desc.GetName()
                  == "Vortex.DeferredLight.Spot.Lighting";
              }),
    1);
  EXPECT_TRUE(state.used_service_owned_local_light_geometry);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  DeferredLightingUsesInsideVolumePathWhenCameraStartsInsideLocalLights)
{
  const auto inside_view = MakePerspectiveResolvedView(64.0F, 64.0F);
  std::ignore = AddPointLight("PointFill");
  std::ignore = AddSpotLight("SpotRim");

  graphics_->draw_log_.draws.clear();
  graphics_->graphics_pipeline_log_.binds.clear();
  std::ignore = RenderForView(first_view_id_, inside_view);

  const auto& state = scene_renderer_->GetLastDeferredLightingState();

  EXPECT_FALSE(state.used_outside_volume_local_lights);
  EXPECT_TRUE(state.used_camera_inside_local_lights);
  EXPECT_FALSE(state.used_non_perspective_local_lights);
  EXPECT_EQ(state.point_light_count, 1U);
  EXPECT_EQ(state.spot_light_count, 1U);
  EXPECT_EQ(state.local_light_count, 2U);
  EXPECT_EQ(state.outside_volume_local_light_count, 0U);
  EXPECT_EQ(state.camera_inside_local_light_count, state.local_light_count);
  EXPECT_EQ(state.direct_local_light_pass_count, state.local_light_count);
  EXPECT_EQ(state.non_perspective_local_light_count, 0U);
  EXPECT_EQ(graphics_->draw_log_.draws.size(), 2U);
  EXPECT_EQ(std::ranges::count_if(graphics_->graphics_pipeline_log_.binds,
              [](const auto& bind) -> bool {
                return bind.desc.GetName()
                  == "Vortex.DeferredLight.Point.InsideVolumeLighting";
              }),
    1);
  EXPECT_EQ(std::ranges::count_if(graphics_->graphics_pipeline_log_.binds,
              [](const auto& bind) -> bool {
                return bind.desc.GetName()
                  == "Vortex.DeferredLight.Spot.InsideVolumeLighting";
              }),
    1);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  SpotVolumeClassificationUsesOuterAngleRatherThanPenumbraWidth)
{
  const auto view = MakePerspectiveResolvedView(64.0F, 64.0F);
  auto spot = AddSpotLight("OutsideCone");
  spot.GetTransform().SetLocalPosition({ 2.0F, 2.0F, 0.0F });
  PrepareSceneForDrawing();
  for (const auto inner : { 0.35F, 0.65F }) {
    const auto current = spot.GetLightAs<SpotLight>();
    ASSERT_HAS_VALUE(current);
    auto light = current->get().GetSettings();
    light.inner_cone_angle_radians = inner;
    ASSERT_TRUE(spot.GetLight<SpotLight>().Set(light));
    std::ignore = RenderForView(first_view_id_, view);
    const auto& state = scene_renderer_->GetLastDeferredLightingState();
    EXPECT_EQ(state.spot_light_count, 1U);
    EXPECT_EQ(state.outside_volume_local_light_count, 1U);
    EXPECT_EQ(state.camera_inside_local_light_count, 0U);
  }
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  FrustumCullingKeepsOverlappingInfluenceAndDoesNotAlterSelection)
{
  auto overlapping = AddPointLight("OffscreenOverlapping");
  auto distant = AddSpotLight("OffscreenDistant");
  overlapping.GetTransform().SetLocalPosition({ 2.0F, 0.0F, -1.0F });
  distant.GetTransform().SetLocalPosition({ 100.0F, 0.0F, -1.0F });
  PrepareSceneForDrawing();
  for (const auto& view : {
         MakePerspectiveResolvedView(64.0F, 64.0F),
         MakePerspectiveResolvedView(64.0F, 64.0F, false),
         MakeOrthographicResolvedView(64.0F, 64.0F),
       }) {
    std::ignore = RenderForView(first_view_id_, view);
    const auto& state = scene_renderer_->GetLastDeferredLightingState();
    EXPECT_EQ(state.point_light_count, 1U);
    EXPECT_EQ(state.spot_light_count, 0U);
    EXPECT_EQ(RendererPublicationProbe::GetFrameLightSelection(*scene_renderer_)
                .local_lights.size(),
      2U);
  }
}

NOLINT_TEST_F(
  SceneRendererDeferredCoreTest, OverlayConstantsKeepPayloadsAcrossFrameSlots)
{
  auto context = RenderForView(first_view_id_, first_resolved_view_);
  auto grid = oxygen::vortex::GroundGridPass(*renderer_);
  auto wireframe
    = oxygen::vortex::BasePassModule(*renderer_, SceneTexturesConfig {});
  struct Snapshot {
    unsigned slot;
    const std::byte* data;
    std::vector<std::byte> expected;
  };
  std::vector<Snapshot> snapshots;
  std::set<std::uint32_t> indices;
  for (unsigned frame = 0U; frame < 4U; ++frame) {
    context.frame_sequence = oxygen::frame::SequenceNumber {
      100U + frame,
    };
    context.frame_slot = oxygen::frame::Slot {
      frame % 3U,
    };
    for (unsigned local_view = 0U; local_view < 4U; ++local_view) {
      const auto index = (frame * 4U) + local_view;
      auto params = ResolvedView::Params {};
      params.view_config.viewport = ViewPort {
        .width = 64.0F,
        .height = 64.0F,
      };
      params.view_matrix = glm::rotate(
        glm::mat4 {
          1.0F,
        },
        static_cast<float>(index) * .1F,
        glm::vec3 {
          0.0F,
          0.0F,
          1.0F,
        });
      params.proj_matrix = glm::mat4 {
        1.0F,
      };
      const auto view = ResolvedView(params);
      context.current_view.view_id = ViewId {
        900U + local_view,
      };
      context.current_view.resolved_view = oxygen::observer_ptr {
        &view,
      };
      context.wireframe_color = {
        static_cast<float>(index) / 16.0F,
        .25F,
        .5F,
        1.0F,
      };
      const std::array published {
        RendererPublicationProbe::PublishGroundGridConstants(grid, context),
        RendererPublicationProbe::PublishWireframeConstants(
          wireframe, *graphics_, context, index % 2U != 0U),
      };
      for (unsigned kind = 0U; kind < published.size(); ++kind) {
        const auto descriptor = published.at(kind);
        ASSERT_TRUE(descriptor.IsValid());
        if (frame < 3U) {
          EXPECT_TRUE(indices.insert(descriptor.get()).second);
        }
        const auto& events = graphics_->buffer_view_log_.events;
        const auto found = std::ranges::find_if(
          std::views::reverse(events), [descriptor](const auto& event) -> auto {
            return event.slot == descriptor;
          });
        ASSERT_NE(found, events.rend());
        EXPECT_EQ(found->stride, kind == 0U ? 208U : 32U);
        float first_value = 0;
        std::memcpy(&first_value, found->data, sizeof(first_value));
        EXPECT_NEAR(first_value,
          kind == 0U ? std::cos(static_cast<float>(index) * .1F)
                     : static_cast<float>(index) / 16.0F,
          1e-6F);
        if (local_view == 0U && frame < 3U) {
          const auto bytes = std::span(found->data, found->size);
          snapshots.push_back({
            .slot = frame,
            .data = found->data,
            .expected = std::vector<std::byte>(bytes.begin(), bytes.end()),
          });
        }
      }
    }
    for (const auto& snapshot : snapshots) {
      // Frame-slot zero has retired when the fourth frame starts. Slots one
      // and two must still retain their exact submitted bytes after reuse.
      if (frame == 3U && snapshot.slot == 0U) {
        continue;
      }
      EXPECT_TRUE(std::equal(
        snapshot.expected.begin(), snapshot.expected.end(), snapshot.data));
    }
  }
}

NOLINT_TEST(SceneRendererDeferredCoreMeshProcessorTest,
  PointLightProxySphereUsesConsistentOutwardWinding)
{
  const auto vertices = oxygen::vortex::lighting::internal::
    GeneratePointLightProxySphereVertices();

  ASSERT_FALSE(vertices.empty());
  ASSERT_EQ(vertices.size() % 3U, 0U);
  for (std::size_t i = 0; i < vertices.size(); i += 3U) {
    EXPECT_TRUE(TriangleWindsOutwardFromOrigin({
      vertices.at(i),
      vertices.at(i + 1U),
      vertices.at(i + 2U),
    }))
      << "triangle " << (i / 3U);
  }
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  DeferredLightingUsesNonPerspectiveLocalLightModeForNonPerspectiveViews)
{
  std::ignore = AddPointLight("PointFill");
  std::ignore = AddSpotLight("SpotRim");

  graphics_->draw_log_.draws.clear();
  graphics_->graphics_pipeline_log_.binds.clear();
  std::ignore = RenderForView(first_view_id_, first_resolved_view_);

  const auto& state = scene_renderer_->GetLastDeferredLightingState();

  EXPECT_FALSE(state.used_outside_volume_local_lights);
  EXPECT_FALSE(state.used_camera_inside_local_lights);
  EXPECT_TRUE(state.used_non_perspective_local_lights);
  EXPECT_EQ(state.point_light_count, 1U);
  EXPECT_EQ(state.spot_light_count, 1U);
  EXPECT_EQ(state.local_light_count, 2U);
  EXPECT_EQ(state.outside_volume_local_light_count, 0U);
  EXPECT_EQ(state.camera_inside_local_light_count, 0U);
  EXPECT_EQ(state.direct_local_light_pass_count, state.local_light_count);
  EXPECT_EQ(state.non_perspective_local_light_count, state.local_light_count);
  EXPECT_EQ(graphics_->draw_log_.draws.size(), 2U);
  EXPECT_EQ(std::ranges::count_if(graphics_->graphics_pipeline_log_.binds,
              [](const auto& bind) -> bool {
                return bind.desc.GetName()
                  == "Vortex.DeferredLight.Point.NonPerspectiveLighting";
              }),
    1);
  EXPECT_EQ(std::ranges::count_if(graphics_->graphics_pipeline_log_.binds,
              [](const auto& bind) -> bool {
                return bind.desc.GetName()
                  == "Vortex.DeferredLight.Spot.NonPerspectiveLighting";
              }),
    1);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  GroundGridPassRequiresLateOverlayTargetWhenEnabled)
{
  renderer_->SetGroundGridConfig(oxygen::vortex::GroundGridConfig {
    .enabled = true,
  });

  graphics_->draw_log_.draws.clear();
  graphics_->graphics_pipeline_log_.binds.clear();
  std::ignore = RenderForView(first_view_id_, first_resolved_view_);

  EXPECT_FALSE(std::ranges::any_of(
    graphics_->graphics_pipeline_log_.binds, [](const auto& bind) -> bool {
      return bind.desc.GetName() == "Vortex.Stage20.GroundGrid";
    }));
  EXPECT_EQ(graphics_->draw_log_.draws.size(), 0U);
}

NOLINT_TEST_F(
  SceneRendererDeferredCoreTest, GroundGridPassSkipsViewsWithoutGroundGrid)
{
  using Mask = oxygen::vortex::CompositionView::ViewFeatureMask;
  renderer_->SetGroundGridConfig(oxygen::vortex::GroundGridConfig {
    .enabled = true,
  });

  auto color_desc = oxygen::graphics::TextureDesc {};
  color_desc.width = 64U;
  color_desc.height = 64U;
  color_desc.format = oxygen::Format::kRGBA8UNorm;
  color_desc.texture_type = oxygen::TextureType::kTexture2D;
  color_desc.is_render_target = true;
  color_desc.is_shader_resource = true;
  color_desc.initial_state = oxygen::graphics::ResourceStates::kCommon;
  color_desc.debug_name = "SceneRendererDeferredCoreTest.GroundGridTarget";
  auto framebuffer_desc = oxygen::graphics::FramebufferDesc {};
  framebuffer_desc.AddColorAttachment({
    .texture = graphics_->CreateTexture(color_desc),
  });
  const auto target = graphics_->CreateFramebuffer(framebuffer_desc);
  const auto scene_textures = oxygen::vortex::SceneTextures(*graphics_,
    SceneTexturesConfig {
      .extent = { 64U, 64U },
      .enable_velocity = false,
      .enable_custom_depth = false,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    });
  auto context = RenderForView(first_view_id_, first_resolved_view_);
  context.current_view.feature_mask = Mask {
    .bits = oxygen::vortex::CompositionView::ViewFeatureBits {
      Mask::kAll & ~Mask::kGroundGrid,
    },
  };
  auto grid = oxygen::vortex::GroundGridPass(*renderer_);

  graphics_->draw_log_.draws.clear();
  const auto state = grid.Record(context,
    *graphics_->AcquireCommandRecorder(
      graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Ground grid opt-out"),
    scene_textures, oxygen::observer_ptr { target.get() });

  EXPECT_TRUE(Mask {}.Has(Mask::kGroundGrid));
  EXPECT_FALSE(state.requested);
  EXPECT_EQ(graphics_->draw_log_.draws.size(), 0U);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  GroundGridConstantsRemainDistinctBeyondEightQueuedViews)
{
  auto context = RenderForView(first_view_id_, first_resolved_view_);
  auto grid = oxygen::vortex::GroundGridPass(*renderer_);
  std::set<std::uint32_t> slots;
  for (unsigned index = 0U; index < 12U; ++index) {
    auto params = ResolvedView::Params {};
    params.view_config.viewport = ViewPort {
      .width = 64.0F,
      .height = 64.0F,
    };
    params.view_matrix = glm::rotate(
      glm::mat4 {
        1.0F,
      },
      static_cast<float>(index) * .1F,
      glm::vec3 {
        0.0F,
        0.0F,
        1.0F,
      });
    params.proj_matrix = glm::mat4 {
      1.0F,
    };
    const auto view = ResolvedView(params);
    context.current_view.view_id = ViewId {
      800U + index,
    };
    context.current_view.resolved_view = oxygen::observer_ptr {
      &view,
    };
    const auto slot
      = RendererPublicationProbe::PublishGroundGridConstants(grid, context);
    ASSERT_TRUE(slot.IsValid());
    EXPECT_TRUE(slots.insert(slot.get()).second)
      << "A later view overwrote a queued view's grid constants";
  }
}

//! After the camera crosses grid cells, the eased grid reports settling until
//! it reaches rest, then stays at rest while the camera is still.
NOLINT_TEST_F(SceneRendererDeferredCoreTest, GroundGridSettlesAfterCameraStops)
{
  auto context = RenderForView(first_view_id_, first_resolved_view_);
  auto grid = oxygen::vortex::GroundGridPass(*renderer_);
  context.delta_time = 1.0F / 60.0F;
  context.current_view.view_id = ViewId { 700U };
  auto frame = 200U;
  const auto settling_at = [&](const float camera_x) -> bool {
    auto params = ResolvedView::Params {};
    params.view_config.viewport = ViewPort {
      .width = 64.0F,
      .height = 64.0F,
    };
    params.view_matrix = glm::translate(
      glm::mat4 { 1.0F }, glm::vec3 { -camera_x, 0.0F, -5.0F });
    params.proj_matrix = glm::mat4 { 1.0F };
    const auto view = ResolvedView(params);
    context.current_view.resolved_view = oxygen::observer_ptr { &view };
    context.frame_sequence = oxygen::frame::SequenceNumber { ++frame };
    context.frame_slot = oxygen::frame::Slot { frame % 3U };
    return RendererPublicationProbe::IsGroundGridSettling(grid, context);
  };

  EXPECT_FALSE(settling_at(0.0F)) << "The first frame starts at rest";
  EXPECT_TRUE(settling_at(3.5F)) << "Crossing cells starts easing";

  auto frames_to_rest = 0;
  while (settling_at(3.5F)) {
    ASSERT_LT(++frames_to_rest, 60 * 10) << "The grid never came to rest";
  }
  EXPECT_FALSE(settling_at(3.5F));
}

NOLINT_TEST(SceneRendererDeferredCoreMeshProcessorTest,
  DepthPrepassMeshProcessorRefinesOpaqueDrawsFrontToBackForPerspectiveViews)
{
  auto graphics = std::make_shared<FakeGraphics>();
  graphics->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
  const auto renderer = MakeRenderer(graphics);
  auto mesh_processor = oxygen::vortex::DepthPrepassMeshProcessor(*renderer);

  auto draw_metadata = MakeBoundDrawMetadata<2>();
  draw_metadata.at(0).vertex_count = 3U;
  draw_metadata.at(0).instance_count = 1U;
  draw_metadata.at(0).flags = oxygen::vortex::PassMask {
    oxygen::vortex::PassMaskBit::kOpaque,
  };
  draw_metadata.at(1).vertex_count = 3U;
  draw_metadata.at(1).instance_count = 1U;
  draw_metadata.at(1).flags = oxygen::vortex::PassMask {
    oxygen::vortex::PassMaskBit::kOpaque,
  };

  auto draw_bounds = std::array<glm::vec4, 2> {
    glm::vec4 {
      0.0F,
      0.0F,
      -8.0F,
      0.5F,
    },
    glm::vec4 {
      0.0F,
      0.0F,
      -2.0F,
      0.5F,
    },
  };

  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.draw_metadata_bytes = std::as_bytes(std::span(draw_metadata));
  prepared_frame.draw_bounding_spheres = std::span(draw_bounds);

  const auto resolved_view = MakePerspectiveResolvedView(64.0F, 64.0F);
  mesh_processor.BuildDrawCommands(prepared_frame, &resolved_view, false);

  const auto draw_commands = mesh_processor.GetDrawCommands();
  ASSERT_EQ(draw_commands.size(), 2U);
  EXPECT_THAT(DrawIndices(draw_commands), ::testing::ElementsAre(1U, 0U));
}

NOLINT_TEST(SceneRendererDeferredCoreMeshProcessorTest,
  DepthPrepassMeshProcessorKeepsOpaqueBeforeMaskedWhileRefiningBuckets)
{
  auto graphics = std::make_shared<FakeGraphics>();
  graphics->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
  const auto renderer = MakeRenderer(graphics);
  auto mesh_processor = oxygen::vortex::DepthPrepassMeshProcessor(*renderer);

  auto draw_metadata = MakeBoundDrawMetadata<4>();
  for (auto& metadata : draw_metadata) {
    metadata.vertex_count = 3U;
    metadata.instance_count = 1U;
  }
  draw_metadata.at(0).flags = oxygen::vortex::PassMask {
    oxygen::vortex::PassMaskBit::kOpaque,
  };
  draw_metadata.at(1).flags = oxygen::vortex::PassMask {
    oxygen::vortex::PassMaskBit::kMasked,
  };
  draw_metadata.at(2).flags = oxygen::vortex::PassMask {
    oxygen::vortex::PassMaskBit::kOpaque,
  };
  draw_metadata.at(3).flags = oxygen::vortex::PassMask {
    oxygen::vortex::PassMaskBit::kMasked,
  };

  auto draw_bounds = std::array<glm::vec4, 4> {
    glm::vec4 {
      0.0F,
      0.0F,
      -8.0F,
      0.5F,
    }, // opaque far
    glm::vec4 {
      0.0F,
      0.0F,
      -1.0F,
      0.5F,
    }, // masked near
    glm::vec4 {
      0.0F,
      0.0F,
      -2.0F,
      0.5F,
    }, // opaque near
    glm::vec4 {
      0.0F,
      0.0F,
      -6.0F,
      0.5F,
    }, // masked far
  };

  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.draw_metadata_bytes = std::as_bytes(std::span(draw_metadata));
  prepared_frame.draw_bounding_spheres = std::span(draw_bounds);

  const auto resolved_view = MakePerspectiveResolvedView(64.0F, 64.0F);
  mesh_processor.BuildDrawCommands(prepared_frame, &resolved_view, true);

  const auto draw_commands = mesh_processor.GetDrawCommands();
  ASSERT_EQ(draw_commands.size(), 4U);
  EXPECT_THAT(
    DrawIndices(draw_commands), ::testing::ElementsAre(2U, 0U, 1U, 3U));
}

NOLINT_TEST(SceneRendererDeferredCoreMeshProcessorTest,
  DepthPrepassMeshProcessorPreservesRelativeOrderForEqualDepthKeys)
{
  auto graphics = std::make_shared<FakeGraphics>();
  graphics->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
  const auto renderer = MakeRenderer(graphics);
  auto mesh_processor = oxygen::vortex::DepthPrepassMeshProcessor(*renderer);

  auto draw_metadata = MakeBoundDrawMetadata<2>();
  for (auto& metadata : draw_metadata) {
    metadata.vertex_count = 3U;
    metadata.instance_count = 1U;
    metadata.flags = oxygen::vortex::PassMask {
      oxygen::vortex::PassMaskBit::kOpaque,
    };
  }

  auto draw_bounds = std::array<glm::vec4, 2> {
    glm::vec4 {
      0.0F,
      0.0F,
      -4.0F,
      0.5F,
    },
    glm::vec4 {
      0.0F,
      0.0F,
      -4.0F,
      0.5F,
    },
  };

  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.draw_metadata_bytes = std::as_bytes(std::span(draw_metadata));
  prepared_frame.draw_bounding_spheres = std::span(draw_bounds);

  const auto resolved_view = MakePerspectiveResolvedView(64.0F, 64.0F);
  mesh_processor.BuildDrawCommands(prepared_frame, &resolved_view, false);

  const auto draw_commands = mesh_processor.GetDrawCommands();
  ASSERT_EQ(draw_commands.size(), 2U);
  EXPECT_THAT(DrawIndices(draw_commands), ::testing::ElementsAre(0U, 1U));
}

NOLINT_TEST(SceneRendererDeferredCoreMeshProcessorTest,
  DepthPrepassMeshProcessorUsesViewAxisDepthForNonPerspectiveViews)
{
  auto graphics = std::make_shared<FakeGraphics>();
  graphics->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
  const auto renderer = MakeRenderer(graphics);
  auto mesh_processor = oxygen::vortex::DepthPrepassMeshProcessor(*renderer);

  auto draw_metadata = MakeBoundDrawMetadata<2>();
  for (auto& metadata : draw_metadata) {
    metadata.vertex_count = 3U;
    metadata.instance_count = 1U;
    metadata.flags = oxygen::vortex::PassMask {
      oxygen::vortex::PassMaskBit::kOpaque,
    };
  }

  auto draw_bounds = std::array<glm::vec4, 2> {
    glm::vec4 {
      3.0F,
      0.0F,
      -6.0F,
      2.0F,
    },
    glm::vec4 {
      0.0F,
      0.0F,
      -2.0F,
      0.5F,
    },
  };

  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.draw_metadata_bytes = std::as_bytes(std::span(draw_metadata));
  prepared_frame.draw_bounding_spheres = std::span(draw_bounds);

  const auto resolved_view = MakeOrthographicResolvedView(64.0F, 64.0F);
  mesh_processor.BuildDrawCommands(prepared_frame, &resolved_view, false);

  const auto draw_commands = mesh_processor.GetDrawCommands();
  ASSERT_EQ(draw_commands.size(), 2U);
  EXPECT_THAT(DrawIndices(draw_commands), ::testing::ElementsAre(1U, 0U));
}

NOLINT_TEST(SceneRendererDeferredCoreMeshProcessorTest,
  TranslucencyMeshProcessorAcceptsOnlyMainVisibleTransparentDraws)
{
  auto graphics = std::make_shared<FakeGraphics>();
  graphics->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
  const auto renderer = MakeRenderer(graphics);
  auto mesh_processor = oxygen::vortex::TranslucencyMeshProcessor(*renderer);

  auto draw_metadata = MakeBoundDrawMetadata<4>();
  for (auto& metadata : draw_metadata) {
    metadata.vertex_count = 3U;
    metadata.instance_count = 1U;
    metadata.material_handle = 1U;
  }
  draw_metadata.at(0).flags = oxygen::vortex::PassMask {
    oxygen::vortex::PassMaskBit::kTransparent,
    oxygen::vortex::PassMaskBit::kMainViewVisible,
  };
  draw_metadata.at(1).flags = oxygen::vortex::PassMask {
    oxygen::vortex::PassMaskBit::kOpaque,
    oxygen::vortex::PassMaskBit::kMainViewVisible,
  };
  draw_metadata.at(2).flags = oxygen::vortex::PassMask {
    oxygen::vortex::PassMaskBit::kTransparent,
  };
  draw_metadata.at(3).flags = oxygen::vortex::PassMask {
    oxygen::vortex::PassMaskBit::kMasked,
    oxygen::vortex::PassMaskBit::kMainViewVisible,
  };

  auto draw_bounds = std::array<glm::vec4, 4> {
    glm::vec4 {
      0.0F,
      0.0F,
      -3.0F,
      0.5F,
    },
    glm::vec4 {
      0.0F,
      0.0F,
      -4.0F,
      0.5F,
    },
    glm::vec4 {
      0.0F,
      0.0F,
      -5.0F,
      0.5F,
    },
    glm::vec4 {
      0.0F,
      0.0F,
      -6.0F,
      0.5F,
    },
  };

  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.draw_metadata_bytes = std::as_bytes(std::span(draw_metadata));
  prepared_frame.draw_bounding_spheres = std::span(draw_bounds);

  const auto resolved_view = MakePerspectiveResolvedView(64.0F, 64.0F);
  mesh_processor.BuildDrawCommands(prepared_frame, &resolved_view);

  const auto draw_commands = mesh_processor.GetDrawCommands();
  ASSERT_EQ(draw_commands.size(), 1U);
  EXPECT_EQ(draw_commands.front().draw_index, 0U);
}

NOLINT_TEST(SceneRendererDeferredCoreMeshProcessorTest,
  TranslucencyMeshProcessorSortsTransparentDrawsBackToFront)
{
  auto graphics = std::make_shared<FakeGraphics>();
  graphics->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
  const auto renderer = MakeRenderer(graphics);
  auto mesh_processor = oxygen::vortex::TranslucencyMeshProcessor(*renderer);

  auto draw_metadata = MakeBoundDrawMetadata<3>();
  for (auto& metadata : draw_metadata) {
    metadata.vertex_count = 3U;
    metadata.instance_count = 1U;
    metadata.material_handle = 1U;
    metadata.flags = oxygen::vortex::PassMask {
      oxygen::vortex::PassMaskBit::kTransparent,
      oxygen::vortex::PassMaskBit::kMainViewVisible,
    };
  }

  auto draw_bounds = std::array<glm::vec4, 3> {
    glm::vec4 {
      0.0F,
      0.0F,
      -2.0F,
      0.5F,
    },
    glm::vec4 {
      0.0F,
      0.0F,
      -9.0F,
      0.5F,
    },
    glm::vec4 {
      0.0F,
      0.0F,
      -5.0F,
      0.5F,
    },
  };

  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.draw_metadata_bytes = std::as_bytes(std::span(draw_metadata));
  prepared_frame.draw_bounding_spheres = std::span(draw_bounds);

  const auto resolved_view = MakePerspectiveResolvedView(64.0F, 64.0F);
  mesh_processor.BuildDrawCommands(prepared_frame, &resolved_view);

  const auto draw_commands = mesh_processor.GetDrawCommands();
  ASSERT_EQ(draw_commands.size(), 3U);
  EXPECT_THAT(DrawIndices(draw_commands), ::testing::ElementsAre(1U, 2U, 0U));
}

NOLINT_TEST(SceneRendererDeferredCoreMeshProcessorTest,
  TranslucencyMeshProcessorPreservesRelativeOrderForEqualDepthKeys)
{
  auto graphics = std::make_shared<FakeGraphics>();
  graphics->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
  const auto renderer = MakeRenderer(graphics);
  auto mesh_processor = oxygen::vortex::TranslucencyMeshProcessor(*renderer);

  auto draw_metadata = MakeBoundDrawMetadata<2>();
  for (auto& metadata : draw_metadata) {
    metadata.vertex_count = 3U;
    metadata.instance_count = 1U;
    metadata.material_handle = 1U;
    metadata.flags = oxygen::vortex::PassMask {
      oxygen::vortex::PassMaskBit::kTransparent,
      oxygen::vortex::PassMaskBit::kMainViewVisible,
    };
  }

  auto draw_bounds = std::array<glm::vec4, 2> {
    glm::vec4 {
      0.0F,
      0.0F,
      -4.0F,
      0.5F,
    },
    glm::vec4 {
      0.0F,
      0.0F,
      -4.0F,
      0.5F,
    },
  };

  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.draw_metadata_bytes = std::as_bytes(std::span(draw_metadata));
  prepared_frame.draw_bounding_spheres = std::span(draw_bounds);

  const auto resolved_view = MakePerspectiveResolvedView(64.0F, 64.0F);
  mesh_processor.BuildDrawCommands(prepared_frame, &resolved_view);

  const auto draw_commands = mesh_processor.GetDrawCommands();
  ASSERT_EQ(draw_commands.size(), 2U);
  EXPECT_THAT(DrawIndices(draw_commands), ::testing::ElementsAre(0U, 1U));
}

NOLINT_TEST(SceneRendererDeferredCoreMeshProcessorTest,
  TranslucencyMeshProcessorUsesRenderItemBoundsForSparseDrawSpheres)
{
  auto graphics = std::make_shared<FakeGraphics>();
  graphics->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
  const auto renderer = MakeRenderer(graphics);
  auto mesh_processor = oxygen::vortex::TranslucencyMeshProcessor(*renderer);

  auto draw_metadata = MakeBoundDrawMetadata<2>();
  for (auto& metadata : draw_metadata) {
    metadata.vertex_count = 3U;
    metadata.instance_count = 1U;
    metadata.material_handle = 1U;
    metadata.flags = oxygen::vortex::PassMask {
      oxygen::vortex::PassMaskBit::kTransparent,
      oxygen::vortex::PassMaskBit::kMainViewVisible,
    };
  }

  auto sparse_draw_bounds = std::array<glm::vec4, 1> {
    glm::vec4 {
      0.0F,
      0.0F,
      -2.0F,
      0.5F,
    },
  };
  auto render_items
    = std::array<oxygen::vortex::sceneprep::RenderItemData, 2> {};
  const auto valid_material_handle = oxygen::vortex::sceneprep::MaterialHandle {
    oxygen::vortex::sceneprep::MaterialHandle::Index {
      1U,
    },
    oxygen::vortex::sceneprep::MaterialHandle::Generation {
      1U,
    },
  };
  render_items.at(0).material_handle = valid_material_handle;
  render_items.at(0).world_bounding_sphere = glm::vec4 {
    0.0F,
    0.0F,
    -2.0F,
    0.5F,
  };
  render_items.at(0).sort_distance2 = 4.0F;
  render_items.at(1).material_handle = valid_material_handle;
  render_items.at(1).world_bounding_sphere = glm::vec4 {
    0.0F,
    0.0F,
    -8.0F,
    0.5F,
  };
  render_items.at(1).sort_distance2 = 64.0F;

  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.draw_metadata_bytes = std::as_bytes(std::span(draw_metadata));
  prepared_frame.draw_bounding_spheres = std::span(sparse_draw_bounds);
  prepared_frame.render_items = std::span(render_items);

  const auto resolved_view = MakePerspectiveResolvedView(64.0F, 64.0F);
  mesh_processor.BuildDrawCommands(prepared_frame, &resolved_view);

  const auto draw_commands = mesh_processor.GetDrawCommands();
  ASSERT_EQ(draw_commands.size(), 2U);
  EXPECT_THAT(DrawIndices(draw_commands), ::testing::ElementsAre(1U, 0U));
}

NOLINT_TEST(SceneRendererDeferredCoreMeshProcessorTest,
  TranslucencyMeshProcessorUsesProjectionKindForDepthKey)
{
  auto graphics = std::make_shared<FakeGraphics>();
  graphics->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
  const auto renderer = MakeRenderer(graphics);
  auto mesh_processor = oxygen::vortex::TranslucencyMeshProcessor(*renderer);

  auto draw_metadata = MakeBoundDrawMetadata<2>();
  for (auto& metadata : draw_metadata) {
    metadata.vertex_count = 3U;
    metadata.instance_count = 1U;
    metadata.material_handle = 1U;
    metadata.flags = oxygen::vortex::PassMask {
      oxygen::vortex::PassMaskBit::kTransparent,
      oxygen::vortex::PassMaskBit::kMainViewVisible,
    };
  }

  auto draw_bounds = std::array<glm::vec4, 2> {
    glm::vec4 {
      0.0F,
      0.0F,
      -4.0F,
      10.0F,
    },
    glm::vec4 {
      0.0F,
      0.0F,
      -8.0F,
      0.0F,
    },
  };

  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.draw_metadata_bytes = std::as_bytes(std::span(draw_metadata));
  prepared_frame.draw_bounding_spheres = std::span(draw_bounds);

  const auto perspective_view = MakePerspectiveResolvedView(64.0F, 64.0F);
  mesh_processor.BuildDrawCommands(prepared_frame, &perspective_view);
  auto draw_commands = mesh_processor.GetDrawCommands();
  ASSERT_EQ(draw_commands.size(), 2U);
  EXPECT_THAT(DrawIndices(draw_commands), ::testing::ElementsAre(0U, 1U));

  const auto orthographic_view = MakeOrthographicResolvedView(64.0F, 64.0F);
  mesh_processor.BuildDrawCommands(prepared_frame, &orthographic_view);
  draw_commands = mesh_processor.GetDrawCommands();
  ASSERT_EQ(draw_commands.size(), 2U);
  EXPECT_THAT(DrawIndices(draw_commands), ::testing::ElementsAre(1U, 0U));
}

NOLINT_TEST(SceneRendererDeferredCoreMeshProcessorTest,
  TranslucencyMeshProcessorRejectsInvalidDrawCommands)
{
  auto graphics = std::make_shared<FakeGraphics>();
  graphics->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
  const auto renderer = MakeRenderer(graphics);
  auto mesh_processor = oxygen::vortex::TranslucencyMeshProcessor(*renderer);

  auto draw_metadata = MakeBoundDrawMetadata<4>();
  for (auto& metadata : draw_metadata) {
    metadata.instance_count = 1U;
    metadata.material_handle = 1U;
    metadata.flags = oxygen::vortex::PassMask {
      oxygen::vortex::PassMaskBit::kTransparent,
      oxygen::vortex::PassMaskBit::kMainViewVisible,
    };
  }
  draw_metadata.at(0).vertex_count = 3U;
  draw_metadata.at(1).vertex_count = 0U;
  draw_metadata.at(2).is_indexed = 1U;
  draw_metadata.at(2).index_count = 0U;
  draw_metadata.at(3).vertex_count = 3U;
  draw_metadata.at(3).material_handle = 0U;

  auto draw_bounds = std::array<glm::vec4, 4> {
    glm::vec4 {
      0.0F,
      0.0F,
      -4.0F,
      0.5F,
    },
    glm::vec4 {
      0.0F,
      0.0F,
      -5.0F,
      0.5F,
    },
    glm::vec4 {
      0.0F,
      0.0F,
      -6.0F,
      0.5F,
    },
    glm::vec4 {
      0.0F,
      0.0F,
      -7.0F,
      0.5F,
    },
  };

  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.draw_metadata_bytes = std::as_bytes(std::span(draw_metadata));
  prepared_frame.draw_bounding_spheres = std::span(draw_bounds);

  const auto resolved_view = MakePerspectiveResolvedView(64.0F, 64.0F);
  mesh_processor.BuildDrawCommands(prepared_frame, &resolved_view);

  const auto draw_commands = mesh_processor.GetDrawCommands();
  ASSERT_EQ(draw_commands.size(), 1U);
  EXPECT_THAT(DrawIndices(draw_commands), ::testing::ElementsAre(0U));
}

NOLINT_TEST(SceneRendererDeferredCoreMeshProcessorTest,
  TranslucencyModuleBindsDistinctReverseZPipelinePermutations)
{
  auto graphics = std::make_shared<FakeGraphics>();
  graphics->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
  const auto renderer = MakeRenderer(graphics);

  auto module = oxygen::vortex::TranslucencyModule(*renderer);
  auto scene_textures = oxygen::vortex::SceneTextures(*graphics,
    SceneTexturesConfig {
      .extent = { 64U, 64U },
      .enable_velocity = true,
      .enable_custom_depth = false,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    });

  auto draw_metadata = MakeBoundDrawMetadata<1>();
  draw_metadata.at(0).vertex_count = 3U;
  draw_metadata.at(0).instance_count = 1U;
  draw_metadata.at(0).material_handle = 1U;
  draw_metadata.at(0).flags = oxygen::vortex::PassMask {
    oxygen::vortex::PassMaskBit::kTransparent,
    oxygen::vortex::PassMaskBit::kMainViewVisible,
  };
  auto draw_bounds = std::array<glm::vec4, 1> {
    glm::vec4 {
      0.0F,
      0.0F,
      -4.0F,
      0.5F,
    },
  };
  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.draw_metadata_bytes = std::as_bytes(std::span(draw_metadata));
  prepared_frame.draw_bounding_spheres = std::span(draw_bounds);

  auto context = RenderContext {};
  context.frame_slot = oxygen::frame::Slot { 1U };
  context.current_view.prepared_frame
    = oxygen::observer_ptr<const oxygen::vortex::PreparedSceneFrame> {
        &prepared_frame,
      };
  context.view_constants = {
    .buffer = graphics->CreateBuffer({
      .size_bytes = 1024U,
      .usage = oxygen::graphics::BufferUsage::kConstant,
      .memory = oxygen::graphics::BufferMemory::kUpload,
      .debug_name = "SceneRendererDeferredCoreTest.TranslucencyViewConstants",
    }),
  };

  const auto reverse_z_view = MakePerspectiveResolvedView(64.0F, 64.0F, true);
  context.current_view.resolved_view
    = oxygen::observer_ptr<const ResolvedView> {
        &reverse_z_view,
      };
  auto result = module.Execute(context,
    *graphics->AcquireCommandRecorder(
      graphics->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test stage"),
    scene_textures);
  EXPECT_TRUE(result.executed);

  const auto forward_z_view = MakePerspectiveResolvedView(64.0F, 64.0F, false);
  context.current_view.resolved_view
    = oxygen::observer_ptr<const ResolvedView> {
        &forward_z_view,
      };
  result = module.Execute(context,
    *graphics->AcquireCommandRecorder(
      graphics->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test stage"),
    scene_textures);
  EXPECT_TRUE(result.executed);

  context.current_view.resolved_view
    = oxygen::observer_ptr<const ResolvedView> {
        &reverse_z_view,
      };
  result = module.Execute(context,
    *graphics->AcquireCommandRecorder(
      graphics->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test stage"),
    scene_textures);
  EXPECT_TRUE(result.executed);

  const auto& binds = graphics->graphics_pipeline_log_.binds;
  ASSERT_EQ(binds.size(), 3U);
  EXPECT_EQ(binds.at(0).desc.DepthStencilState().depth_func,
    oxygen::graphics::CompareOp::kGreaterOrEqual);
  EXPECT_EQ(binds.at(1).desc.DepthStencilState().depth_func,
    oxygen::graphics::CompareOp::kLessOrEqual);
  EXPECT_EQ(binds.at(2).desc.DepthStencilState().depth_func,
    oxygen::graphics::CompareOp::kGreaterOrEqual);

  const auto hasher = std::hash<oxygen::graphics::GraphicsPipelineDesc> {};
  EXPECT_EQ(hasher(binds.at(0).desc), hasher(binds.at(2).desc));
  EXPECT_NE(hasher(binds.at(0).desc), hasher(binds.at(1).desc));
}

NOLINT_TEST(SceneRendererDeferredCoreMeshProcessorTest,
  BasePassModuleSelectsMaskedPipelinePermutation)
{
  auto graphics = std::make_shared<FakeGraphics>();
  graphics->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
  const auto renderer = MakeRenderer(graphics);

  auto base_pass = oxygen::vortex::BasePassModule(*renderer,
    SceneTexturesConfig {
      .extent = { 64U, 64U },
      .enable_velocity = true,
      .enable_custom_depth = false,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    });
  auto scene_textures = oxygen::vortex::SceneTextures(*graphics,
    SceneTexturesConfig {
      .extent = { 64U, 64U },
      .enable_velocity = true,
      .enable_custom_depth = false,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    });

  auto render_items
    = std::vector<oxygen::vortex::sceneprep::RenderItemData>(1U);
  render_items.front().main_view_visible = true;

  auto draw_metadata = MakeBoundDrawMetadata<1>();
  draw_metadata.front().is_indexed = 0U;
  draw_metadata.front().vertex_count = 3U;
  draw_metadata.front().instance_count = 1U;
  draw_metadata.front().flags = oxygen::vortex::PassMask {
    oxygen::vortex::PassMaskBit::kOpaque,
    oxygen::vortex::PassMaskBit::kMasked,
  };

  auto prepared_frame = oxygen::vortex::PreparedSceneFrame {};
  prepared_frame.render_items
    = std::span<const oxygen::vortex::sceneprep::RenderItemData>(
      render_items.data(), render_items.size());
  prepared_frame.draw_metadata_bytes
    = std::as_bytes(std::span<const oxygen::vortex::DrawMetadata>(
      draw_metadata.data(), draw_metadata.size()));

  auto context = RenderContext {};
  context.frame_slot = oxygen::frame::Slot {
    1U,
  };
  context.current_view.prepared_frame
    = oxygen::observer_ptr<const oxygen::vortex::PreparedSceneFrame> {
        &prepared_frame,
      };
  context.view_constants = {
    .buffer = graphics->CreateBuffer({
      .size_bytes = 1024U,
      .usage = oxygen::graphics::BufferUsage::kConstant,
      .memory = oxygen::graphics::BufferMemory::kUpload,
      .debug_name = "SceneRendererDeferredCoreTest.BasePassMaskedViewConstants",
    }),
  };

  base_pass.SetConfig(oxygen::vortex::BasePassConfig {
    .write_velocity = false,
    .early_z_pass_done = false,
    .shading_mode = ShadingMode::kDeferred,
  });

  base_pass.Execute(context,
    *graphics->AcquireCommandRecorder(
      graphics->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test stage"),
    scene_textures);

  EXPECT_EQ(std::ranges::count_if(graphics->graphics_pipeline_log_.binds,
              [](const auto& bind) -> bool {
                return bind.desc.GetName() == "Vortex.BasePass.GBuffer.Masked";
              }),
    1);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  BaseAndDepthPassesBindSidednessAndHandednessForEveryDraw)
{
  const auto config = SceneTexturesConfig {
    .extent = { 64U, 64U },
    .enable_velocity = true,
    .enable_custom_depth = false,
    .gbuffer_count = 4U,
    .msaa_sample_count = 1U,
  };
  auto scene_textures = oxygen::vortex::SceneTextures(*graphics_, config);
  auto base_pass = oxygen::vortex::BasePassModule(*renderer_, config);
  auto depth_pass = oxygen::vortex::DepthPrepassModule(*renderer_, config);
  auto context = RenderContext {};
  context.frame_slot = oxygen::frame::Slot {
    1U,
  };
  context.current_view.resolved_view
    = oxygen::observer_ptr<const ResolvedView> {
        &first_resolved_view_,
      };
  context.view_constants = {
    .buffer = graphics_->CreateBuffer({
      .size_bytes = 1024U,
      .usage = oxygen::graphics::BufferUsage::kConstant,
      .memory = oxygen::graphics::BufferMemory::kUpload,
      .debug_name = "RasterState.ViewConstants",
    }),
  };
  for (const auto kind : {
         oxygen::vortex::PassMaskBit::kOpaque,
         oxygen::vortex::PassMaskBit::kMasked,
       }) {
    SCOPED_TRACE(static_cast<std::uint32_t>(kind));
    auto draws = oxygen::vortex::testing::MakeRasterStateDraws(kind);
    auto frame = oxygen::vortex::PreparedSceneFrame {};
    frame.draw_metadata_bytes = std::as_bytes(std::span(draws));
    context.current_view.prepared_frame
      = oxygen::observer_ptr<const oxygen::vortex::PreparedSceneFrame> {
          &frame,
        };
    for (const auto shading : {
           ShadingMode::kForward,
           ShadingMode::kDeferred,
         }) {
      SCOPED_TRACE(static_cast<int>(shading));
      graphics_->indirect_log_.draws.clear();
      base_pass.SetConfig(oxygen::vortex::BasePassConfig {
        .write_velocity = false,
        .early_z_pass_done = false,
        .shading_mode = shading,
        .render_mode = oxygen::vortex::RenderMode::kSolid,
      });
      EXPECT_EQ(
        base_pass
          .Execute(context,
            *graphics_->AcquireCommandRecorder(
              graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
              "Test stage"),
            scene_textures)
          .draw_count,
        draws.size());
      oxygen::vortex::testing::ExpectRasterStateIndirectDraws(
        graphics_->indirect_log_.draws, "Vortex.BasePass.");
    }
    for (const auto write_velocity : {
           false,
           true,
         }) {
      SCOPED_TRACE(write_velocity);
      graphics_->indirect_log_.draws.clear();
      depth_pass.SetConfig(oxygen::vortex::DepthPrepassConfig {
        .mode = oxygen::vortex::DepthPrePassMode::kOpaqueAndMasked,
        .write_velocity = write_velocity,
      });
      {
        auto recorder = graphics_->AcquireCommandRecorder(
          graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
          "Test stage");
        depth_pass.ExecutePhase1(context, *recorder, scene_textures);
        depth_pass.ExecutePhase2(context, *recorder, scene_textures);
      }
      oxygen::vortex::testing::ExpectRasterStateIndirectDraws(
        graphics_->indirect_log_.draws, "Vortex.DepthPrepass.");
    }
  }
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  AuxiliaryVelocityBindsSidednessAndHandednessForEveryDraw)
{
  const auto config = SceneTexturesConfig {
    .extent = { 64U, 64U },
    .enable_velocity = true,
    .enable_custom_depth = false,
    .gbuffer_count = 4U,
    .msaa_sample_count = 1U,
  };
  auto scene_textures = oxygen::vortex::SceneTextures(*graphics_, config);
  auto base_pass = oxygen::vortex::BasePassModule(*renderer_, config);
  const auto status = std::array {
    oxygen::vortex::MotionVectorStatusPublication {
      .contract_hash = 0x1234U,
      .capability_flags
      = static_cast<std::uint32_t>(oxygen::vortex::
            MotionPublicationCapabilityBits::kUsesMotionVectorWorldOffset)
        | static_cast<std::uint32_t>(
          oxygen::vortex::MotionPublicationCapabilityBits::kHasRuntimePayload),
      .parameter_block0 = { 0.1F, 0.0F, 0.0F, 0.0F },
    },
  };
  auto velocity = std::array<oxygen::vortex::VelocityDrawMetadata, 5> {};
  for (auto& item : velocity) {
    item.current_motion_vector_status_index = 0U;
    item.previous_motion_vector_status_index = 0U;
    item.publication_flags
      = static_cast<std::uint32_t>(oxygen::vortex::
            VelocityDrawPublicationFlagBits::kCurrentMotionVectorStatusValid)
      | static_cast<std::uint32_t>(oxygen::vortex::
          VelocityDrawPublicationFlagBits::kPreviousMotionVectorStatusValid);
  }
  auto context = RenderContext {};
  context.frame_slot = oxygen::frame::Slot {
    1U,
  };
  context.view_constants = {
    .buffer = graphics_->CreateBuffer({
      .size_bytes = 1024U,
      .usage = oxygen::graphics::BufferUsage::kConstant,
      .memory = oxygen::graphics::BufferMemory::kUpload,
      .debug_name = "RasterState.VelocityConstants",
    }),
  };
  base_pass.SetConfig(oxygen::vortex::BasePassConfig {
    .write_velocity = true,
    .early_z_pass_done = true,
    .shading_mode = ShadingMode::kDeferred,
  });
  for (const auto kind : {
         oxygen::vortex::PassMaskBit::kOpaque,
         oxygen::vortex::PassMaskBit::kMasked,
       }) {
    auto draws = oxygen::vortex::testing::MakeRasterStateDraws(kind);
    auto frame = oxygen::vortex::PreparedSceneFrame {};
    frame.draw_metadata_bytes = std::as_bytes(std::span(draws));
    frame.current_motion_vector_status_publications = std::span(status);
    frame.previous_motion_vector_status_publications = std::span(status);
    frame.velocity_draw_metadata = std::span(velocity);
    context.current_view.prepared_frame
      = oxygen::observer_ptr<const oxygen::vortex::PreparedSceneFrame> {
          &frame,
        };
    graphics_->indirect_log_.draws.clear();
    const auto result = base_pass.Execute(context,
      *graphics_->AcquireCommandRecorder(
        graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
        "Test stage"),
      scene_textures);
    EXPECT_TRUE(result.wrote_velocity_target);
    oxygen::vortex::testing::ExpectRasterStateIndirectDraws(
      graphics_->indirect_log_.draws, "Vortex.BasePass.VelocityAux.");
  }
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  TranslucencyBindsSidednessAndHandednessForEveryDraw)
{
  const auto config = SceneTexturesConfig {
    .extent = { 64U, 64U },
    .enable_velocity = true,
    .enable_custom_depth = false,
    .gbuffer_count = 4U,
    .msaa_sample_count = 1U,
  };
  auto scene_textures = oxygen::vortex::SceneTextures(*graphics_, config);
  auto translucency = oxygen::vortex::TranslucencyModule(*renderer_);
  auto draws = oxygen::vortex::testing::MakeRasterStateDraws(
    oxygen::vortex::PassMaskBit::kTransparent);
  auto frame = oxygen::vortex::PreparedSceneFrame {};
  frame.draw_metadata_bytes = std::as_bytes(std::span(draws));
  auto context = RenderContext {};
  context.frame_slot = oxygen::frame::Slot { 1U };
  context.current_view.prepared_frame
    = oxygen::observer_ptr<const oxygen::vortex::PreparedSceneFrame> {
        &frame,
      };
  context.view_constants = {
    .buffer = graphics_->CreateBuffer({
      .size_bytes = 1024U,
      .usage = oxygen::graphics::BufferUsage::kConstant,
      .memory = oxygen::graphics::BufferMemory::kUpload,
      .debug_name = "RasterState.TranslucencyConstants",
    }),
  };
  for (const auto reverse_z : {
         true,
         false,
         true,
       }) {
    const auto view = MakePerspectiveResolvedView(64.0F, 64.0F, reverse_z);
    context.current_view.resolved_view
      = oxygen::observer_ptr<const ResolvedView> {
          &view,
        };
    graphics_->indirect_log_.draws.clear();
    EXPECT_TRUE(translucency
        .Execute(context,
          *graphics_->AcquireCommandRecorder(
            graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
            "Test stage"),
          scene_textures)
        .executed);
    oxygen::vortex::testing::ExpectRasterStateIndirectDraws(
      graphics_->indirect_log_.draws, "Vortex.Translucency.");
  }
}

NOLINT_TEST(SceneRendererDeferredCoreCapabilityTest,
  DepthPrepassStaysDisabledWithoutDeferredShadingCapability)
{
  auto graphics = std::make_shared<FakeGraphics>();
  graphics->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());
  const auto renderer
    = MakeRenderer(graphics, RendererCapabilityFamily::kScenePreparation);
  auto scene_renderer = std::make_unique<SceneRenderer>(*renderer, *graphics,
    SceneTexturesConfig {
      .extent = { 64U, 64U },
      .enable_velocity = true,
      .enable_custom_depth = true,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    },
    ShadingMode::kDeferred);
  auto scene
    = std::make_shared<Scene>("SceneRendererDeferredCoreCapabilityTest");
  auto frame_context = FrameContext {};
  frame_context.SetScene(oxygen::observer_ptr<Scene> {
    scene.get(),
  });
  std::ignore = frame_context.RegisterView(MakeSceneView(
    ViewId {
      11U,
    },
    64.0F, 64.0F));

  scene_renderer->OnFrameStart(frame_context);

  auto resolved_view = MakeResolvedView(64.0F, 64.0F);
  auto context = RenderContext {};
  context.scene = oxygen::observer_ptr<Scene> {
    scene.get(),
  };
  context.frame_slot = oxygen::frame::Slot {
    1U,
  };
  context.frame_sequence = oxygen::frame::SequenceNumber {
    1U,
  };
  context.active_view_index = std::size_t {
    0U,
  };
  {
    auto& view_entry = context.frame_views.emplace_back();
    view_entry.view_id = ViewId {
      11U,
    };
    view_entry.is_scene_view = true;
    view_entry.resolved_view = oxygen::observer_ptr<const ResolvedView> {
      &resolved_view,
    };
  }
  context.current_view.view_id = ViewId {
    11U,
  };
  context.current_view.exposure_view_id = ViewId {
    11U,
  };
  context.current_view.resolved_view
    = oxygen::observer_ptr<const ResolvedView> {
        &resolved_view,
      };

  scene_renderer->OnRender(context);

  EXPECT_EQ(context.current_view.depth_prepass_completeness,
    oxygen::vortex::DepthPrePassCompleteness::kDisabled);
  const auto& bindings = scene_renderer->GetSceneTextureBindings();
  EXPECT_EQ(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.scene_color_uav, oxygen::kInvalidShaderVisibleIndex);
  for (const auto gbuffer_srv : bindings.gbuffer_srvs) {
    EXPECT_EQ(gbuffer_srv, oxygen::kInvalidShaderVisibleIndex);
  }
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  ViewDiscontinuityInvalidatesPreviousHzbForOneFrame)
{
  const auto config = SceneTexturesConfig { .extent = { 64U, 64U } };
  auto module = oxygen::vortex::ScreenHzbModule(*renderer_, config);
  auto textures = oxygen::vortex::SceneTextures(*graphics_, config);
  auto context = RenderContext {};
  context.current_view.view_id = first_view_id_;
  context.current_view.view_state_handle = CompositionView::ViewStateHandle {
    first_view_id_.get(),
  };
  context.current_view.screen_hzb_request = {
    .current_furthest = true,
    .publish_previous_furthest = true,
  };
  context.frame_slot = oxygen::frame::Slot {
    0U,
  };
  context.frame_sequence = oxygen::frame::SequenceNumber {
    1U,
  };
  module.Execute(context,
    *graphics_->AcquireCommandRecorder(
      graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test stage"),
    textures);
  EXPECT_FALSE(module.GetPreviousOutput().available);
  module.OnFrameStart();
  context.frame_sequence = oxygen::frame::SequenceNumber {
    2U,
  };
  module.Execute(context,
    *graphics_->AcquireCommandRecorder(
      graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test stage"),
    textures);
  EXPECT_TRUE(module.GetPreviousOutput().available);
  module.OnFrameStart();
  context.frame_sequence = oxygen::frame::SequenceNumber {
    3U,
  };
  context.current_view.history_discontinuity = true;
  module.Execute(context,
    *graphics_->AcquireCommandRecorder(
      graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test stage"),
    textures);
  EXPECT_FALSE(module.GetPreviousOutput().available);
  module.OnFrameStart();
  context.frame_sequence = oxygen::frame::SequenceNumber {
    4U,
  };
  context.current_view.history_discontinuity = false;
  module.Execute(context,
    *graphics_->AcquireCommandRecorder(
      graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test stage"),
    textures);
  EXPECT_TRUE(module.GetPreviousOutput().available);
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  HzbConstantsSurviveSameFrameResetsAndOutstandingSlots)
{
  auto context = RenderForView(first_view_id_, first_resolved_view_);
  auto module
    = oxygen::vortex::ScreenHzbModule(*renderer_, SceneTexturesConfig {});
  auto first = oxygen::vortex::SceneTextures(
    *graphics_, SceneTexturesConfig { .extent = { 64U, 64U } });
  auto second = oxygen::vortex::SceneTextures(
    *graphics_, SceneTexturesConfig { .extent = { 32U, 16U } });
  struct Snapshot {
    unsigned slot;
    const std::byte* data;
    std::array<std::byte, 48U> bytes;
  };
  std::vector<Snapshot> snapshots;
  for (unsigned frame = 0U; frame < 4U; ++frame) {
    context.frame_sequence = oxygen::frame::SequenceNumber {
      100U + frame,
    };
    context.frame_slot = oxygen::frame::Slot {
      frame % 3U,
    };
    context.current_view.resolved_view = {};
    context.current_view.view_state_handle = {};
    context.current_view.screen_hzb_request = {
      .current_furthest = true,
      .current_closest = true,
    };
    graphics_->buffer_view_log_.events.clear();
    module.OnFrameStart();
    context.current_view.view_id = ViewId {
      800U + (frame * 2U),
    };
    module.Execute(context,
      *graphics_->AcquireCommandRecorder(
        graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
        "Test stage"),
      first);
    ASSERT_FALSE(graphics_->buffer_view_log_.events.empty());
    if (frame < 3U) {
      for (const auto& event : graphics_->buffer_view_log_.events) {
        ASSERT_GE(event.size, 48U);
        Snapshot snapshot {
          .slot = frame,
          .data = event.data,
          .bytes = {},
        };
        std::memcpy(snapshot.bytes.data(), event.data, snapshot.bytes.size());
        snapshots.push_back(snapshot);
      }
    }
    module.OnFrameStart();
    context.current_view.view_id = ViewId {
      801U + (frame * 2U),
    };
    module.Execute(context,
      *graphics_->AcquireCommandRecorder(
        graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
        "Test stage"),
      second);
    for (const auto& snapshot : snapshots) {
      if (frame == 3U && snapshot.slot == 0U) {
        continue;
      }
      EXPECT_EQ(std::memcmp(
                  snapshot.bytes.data(), snapshot.data, snapshot.bytes.size()),
        0)
        << "A later HZB build overwrote queued constants";
    }
  }
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  HzbViewRetirementKeepsCurrentOutputsUntilTheGpuSlotRetires)
{
  for (const bool persistent : {
         true,
         false,
       }) {
    SCOPED_TRACE(persistent);
    auto& reclaimer = graphics_->GetDeferredReclaimer();
    reclaimer.OnBeginFrame(oxygen::frame::Slot {
      1U,
    });
    const auto config = SceneTexturesConfig { .extent = { 64U, 64U } };
    auto module = oxygen::vortex::ScreenHzbModule(*renderer_, config);
    auto textures = oxygen::vortex::SceneTextures(*graphics_, config);
    auto context = RenderContext {};
    context.current_view.view_id = first_view_id_;
    context.current_view.view_state_handle = persistent
      ? CompositionView::ViewStateHandle { first_view_id_.get(), }
      : CompositionView::kInvalidViewStateHandle;
    context.current_view.screen_hzb_request = {
      .current_furthest = true,
      .current_closest = true,
      .publish_previous_furthest = true,
    };
    context.frame_slot = oxygen::frame::Slot {
      1U,
    };
    context.frame_sequence = oxygen::frame::SequenceNumber {
      1U,
    };
    module.Execute(context,
      *graphics_->AcquireCommandRecorder(
        graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
        "Test stage"),
      textures);
    const auto output = module.GetCurrentOutput();
    ASSERT_TRUE(output.available);
    ASSERT_NE(output.closest_texture, nullptr);
    ASSERT_NE(output.furthest_texture, nullptr);
    auto& registry = graphics_->GetResourceRegistry();
    const auto before_retirement = registry.GetRegisteredResourceCount();
    if (persistent) {
      module.OnFrameStart();
      context.frame_sequence = oxygen::frame::SequenceNumber {
        2U,
      };
      module.Execute(context,
        *graphics_->AcquireCommandRecorder(
          graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
          "Test stage"),
        textures);
      EXPECT_TRUE(module.GetPreviousOutput().available);
      module.RemoveViewState(first_view_id_);
      EXPECT_FALSE(module.GetCurrentOutput().available);
      EXPECT_FALSE(module.GetPreviousOutput().available);
    } else {
      EXPECT_FALSE(module.GetPreviousOutput().available);
    }
    EXPECT_TRUE(registry.Contains(*output.closest_texture));
    EXPECT_TRUE(registry.Contains(*output.furthest_texture));
    reclaimer.OnBeginFrame(oxygen::frame::Slot {
      2U,
    });
    EXPECT_TRUE(registry.Contains(*output.closest_texture));
    reclaimer.OnBeginFrame(oxygen::frame::Slot {
      1U,
    });
    EXPECT_FALSE(registry.Contains(*output.closest_texture));
    EXPECT_FALSE(registry.Contains(*output.furthest_texture));
    // Two history textures for each of the closest and furthest pyramids.
    EXPECT_EQ(registry.GetRegisteredResourceCount(), before_retirement - 4U);
    module.OnFrameStart();
    EXPECT_FALSE(module.GetCurrentOutput().available);
    EXPECT_FALSE(module.GetPreviousOutput().available);
  }
}

NOLINT_TEST_F(SceneRendererDeferredCoreTest,
  Fp32SceneFamilyPublishesMatchingPipelineAndResolvedArtifact)
{
  scene_renderer_ = std::make_unique<SceneRenderer>(*renderer_, *graphics_,
    SceneTexturesConfig {
      .extent = { 64U, 64U },
      .scene_color_format = oxygen::Format::kRGBA32Float,
    },
    ShadingMode::kDeferred);
  std::ignore = AddDirectionalLight("Fp32Sun");
  const auto context = RenderForView(first_view_id_, first_resolved_view_);
  EXPECT_EQ(
    context.current_view.hdr_color_format, oxygen::Format::kRGBA32Float);
  const auto& extracts = scene_renderer_->GetSceneTextureExtracts();
  ASSERT_TRUE(extracts.resolved_scene_color.valid);
  ASSERT_NE(extracts.resolved_scene_color.texture, nullptr);
  EXPECT_EQ(extracts.resolved_scene_color.texture->GetDescriptor().format,
    oxygen::Format::kRGBA32Float);
  EXPECT_TRUE(std::ranges::any_of(
    graphics_->graphics_pipeline_log_.binds, [](const auto& bind) -> auto {
      const auto& formats = bind.desc.FramebufferLayout().color_target_formats;
      return !formats.empty()
        && formats.front() == oxygen::Format::kRGBA32Float;
    }));
}

} // namespace
