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
#include <limits>
#include <memory>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "Fakes/Graphics.h"
#include <glm/ext/vector_uint2.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Config/RendererConfig.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/EngineTag.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Core/Time/SimulationClock.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Graphics/Common/CommandRecording.h>
#include <Oxygen/Graphics/Common/Framebuffer.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/PipelineState.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Graphics/Common/ResourceRegistry.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Environment/Fog.h>
#include <Oxygen/Scene/Environment/LocalFogVolume.h>
#include <Oxygen/Scene/Environment/SceneEnvironment.h>
#include <Oxygen/Scene/Environment/SkyAtmosphere.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/DirectionalLightResolver.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/RenderContext.h>
#include <Oxygen/Vortex/RendererCapability.h>
#include <Oxygen/Vortex/SceneRenderer/DepthPrePassPolicy.h>
#include <Oxygen/Vortex/SceneRenderer/Generated.SceneTextureBindings.h>
#include <Oxygen/Vortex/SceneRenderer/SceneRenderer.h>
#include <Oxygen/Vortex/SceneRenderer/SceneTextures.h>
#include <Oxygen/Vortex/SceneRenderer/ShadingMode.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Hzb/ScreenHzbModule.h>
#include <Oxygen/Vortex/Types/Generated.ExposureContracts.h>
#include <Oxygen/Vortex/Types/Generated.ViewContracts.h>
#include <Oxygen/Vortex/Types/ScreenHzbFrameBindings.h>
#include <Oxygen/Vortex/ViewExtension.h>
#include <Oxygen/Vortex/test/Fixtures/RendererPublicationProbe.h>

namespace oxygen::engine::internal {
struct EngineTagFactory {
  static auto Get() noexcept -> EngineTag { return EngineTag {}; }
};
} // namespace oxygen::engine::internal

namespace {

using oxygen::Format;
using oxygen::Graphics;
using oxygen::RendererConfig;
using oxygen::ResolvedView;
using oxygen::TextureType;
using oxygen::ViewId;
using oxygen::ViewPort;
using oxygen::co::testing::TestEventLoop;
using oxygen::engine::FrameContext;
using oxygen::graphics::Framebuffer;
using oxygen::graphics::FramebufferDesc;
using oxygen::graphics::QueueRole;
using oxygen::graphics::ResourceStates;
using oxygen::graphics::TextureDesc;
using oxygen::scene::Scene;
using oxygen::vortex::CapabilitySet;
using oxygen::vortex::CompositionView;
using oxygen::vortex::RenderContext;
using oxygen::vortex::Renderer;
using oxygen::vortex::RendererCapabilityFamily;
using oxygen::vortex::SceneRenderer;
using oxygen::vortex::SceneTexturesConfig;
using oxygen::vortex::ShadingMode;
using oxygen::vortex::ViewFrameBindings;
using oxygen::vortex::testing::FakeGraphics;
using oxygen::vortex::testing::RendererPublicationProbe;

auto DestroyRenderer(Renderer* renderer) -> void
{
  if (renderer != nullptr) {
    renderer->OnShutdown();
    std::default_delete<Renderer> {}(renderer);
  }
}

auto RunRenderAsync(std::shared_ptr<Renderer> renderer,
  FrameContext* frame_context, const std::function<void()> before_render = {})
  -> oxygen::co::Co<>
{
  const auto frame = oxygen::observer_ptr<FrameContext> { frame_context };
  co_await renderer->OnTransformPropagation(frame);
  if (before_render) {
    before_render();
  }
  co_await renderer->OnRender(frame);
}

auto MakeResolvedView(const float width, const float height,
  const float top_left_x = 0.0F, const float top_left_y = 0.0F) -> ResolvedView
{
  auto params = ResolvedView::Params {};
  params.view_config.viewport = ViewPort {
    .top_left_x = top_left_x,
    .top_left_y = top_left_y,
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

class SceneRendererPublicationTest : public ::testing::Test {
protected:
  void SetUp() override
  {
    graphics_ = std::make_shared<FakeGraphics>();
    graphics_->CreateCommandQueues(oxygen::graphics::SingleQueueStrategy());

    auto config = RendererConfig {};
    config.upload_queue_key
      = graphics_->QueueKeyFor(QueueRole::kGraphics).get();
    constexpr CapabilitySet kDeferredPublicationCapabilities
      = RendererCapabilityFamily::kScenePreparation
      | RendererCapabilityFamily::kDeferredShading
      | RendererCapabilityFamily::kLightingData
      | RendererCapabilityFamily::kEnvironmentLighting;
    renderer_ = {
      new Renderer(std::weak_ptr<Graphics>(graphics_), std::move(config),
        kDeferredPublicationCapabilities),
      DestroyRenderer,
    };
  }

  [[nodiscard]] auto MakeFramebuffer(std::string_view debug_name,
    const glm::uvec2 extent = {
      64U,
      64U,
    }) const -> std::shared_ptr<Framebuffer>
  {
    auto color_desc = TextureDesc {};
    color_desc.width = extent.x;
    color_desc.height = extent.y;
    color_desc.format = Format::kRGBA8UNorm;
    color_desc.texture_type = TextureType::kTexture2D;
    color_desc.is_render_target = true;
    color_desc.is_shader_resource = true;
    color_desc.initial_state = ResourceStates::kCommon;
    color_desc.debug_name = std::string(debug_name);

    auto color = graphics_->CreateTexture(color_desc);

    auto fb_desc = FramebufferDesc {};
    fb_desc.AddColorAttachment({
      .texture = color,
    });
    return graphics_->CreateFramebuffer(fb_desc);
  }

  static auto PrepareFrameContext(FrameContext& frame_context,
    const oxygen::frame::SequenceNumber frame_number,
    const oxygen::frame::Slot frame_slot) -> void
  {
    frame_context.SetCurrentPhase(oxygen::core::PhaseId::kFrameStart,
      oxygen::engine::internal::EngineTagFactory::Get());
    frame_context.SetFrameSequenceNumber(
      frame_number, oxygen::engine::internal::EngineTagFactory::Get());
    frame_context.SetFrameSlot(
      frame_slot, oxygen::engine::internal::EngineTagFactory::Get());

    auto timing = oxygen::engine::ModuleTimingData {};
    timing.game_delta_time = oxygen::time::SimulationClock::kMinDeltaTime;
    frame_context.SetModuleTimingData(
      timing, oxygen::engine::internal::EngineTagFactory::Get());
  }

  [[nodiscard]] static auto MakeView(
    const oxygen::observer_ptr<Framebuffer> framebuffer, const float width,
    const float height, const bool is_scene_view) -> oxygen::engine::ViewContext
  {
    auto view = oxygen::engine::ViewContext {};
    view.view.viewport = ViewPort {
      .top_left_x = 0.0F,
      .top_left_y = 0.0F,
      .width = width,
      .height = height,
      .min_depth = 0.0F,
      .max_depth = 1.0F,
    };
    view.metadata.name = is_scene_view ? "SceneView" : "OverlayView";
    view.metadata.purpose = is_scene_view ? "scene" : "overlay";
    view.metadata.is_scene_view = is_scene_view;
    view.render_target = framebuffer;
    return view;
  }

  [[nodiscard]] auto MakeSceneRenderContext(const std::shared_ptr<Scene>& scene,
    const ViewId view_id, const ResolvedView& resolved_view,
    const oxygen::observer_ptr<Framebuffer> framebuffer) const -> RenderContext
  {
    auto render_context = RenderContext {};
    render_context.scene = oxygen::observer_ptr<Scene> {
      scene.get(),
    };
    render_context.frame_slot = oxygen::frame::Slot {
      0U,
    };
    render_context.frame_sequence = oxygen::frame::SequenceNumber {
      1U,
    };
    render_context.active_view_index = std::size_t {
      0U,
    };
    {
      auto& view_entry = render_context.frame_views.emplace_back();
      view_entry.view_id = view_id;
      view_entry.is_scene_view = true;
      view_entry.resolved_view = oxygen::observer_ptr<const ResolvedView> {
        &resolved_view,
      };
      view_entry.primary_target = framebuffer;
    }
    render_context.current_view.view_id = view_id;
    render_context.current_view.exposure_view_id = view_id;
    render_context.current_view.resolved_view
      = oxygen::observer_ptr<const ResolvedView> {
          &resolved_view,
        };
    render_context.view_constants = {
      .buffer = graphics_->CreateBuffer({
        .size_bytes = 1024U,
        .usage = oxygen::graphics::BufferUsage::kConstant,
        .memory = oxygen::graphics::BufferMemory::kUpload,
        .debug_name = "SceneRendererPublicationTest.ViewConstants",
      }),
    };
    return render_context;
  }

  static auto AddEnvironmentWithLocalFog(Scene& scene) -> void
  {
    scene.SetEnvironment(std::make_unique<oxygen::scene::SceneEnvironment>());
    auto* environment = scene.GetEnvironment().get();
    ASSERT_NE(environment, nullptr);
    auto& atmosphere
      = environment->AddSystem<oxygen::scene::environment::SkyAtmosphere>();
    atmosphere.SetEnabled(true);
    auto& fog = environment->AddSystem<oxygen::scene::environment::Fog>();
    fog.SetEnabled(true);
    fog.SetEnableHeightFog(true);

    auto node = scene.CreateNode("SceneRendererPublicationTest.LocalFog");
    ASSERT_TRUE(node.IsAlive());
    const auto impl = node.GetImpl();
    if (!impl.has_value()) {
      FAIL() << "Expected impl to have a value";
    }
    impl->get().AddComponent<oxygen::scene::environment::LocalFogVolume>();
    auto& local_fog
      = impl->get().GetComponent<oxygen::scene::environment::LocalFogVolume>();
    local_fog.SetEnabled(true);
    local_fog.SetRadialFogExtinction(0.45F);
    local_fog.SetHeightFogExtinction(0.25F);
    local_fog.SetFogAlbedo({
      0.7F,
      0.8F,
      0.9F,
    });
    node.GetTransform().SetLocalScale({
      2.0F,
      2.0F,
      2.0F,
    });
    scene.Update();
  }

  //! Runs a frame. What \p before_render does comes too late for it.
  auto RunRendererFrame(FrameContext& frame_context,
    const std::function<void()>& before_render = {}) const -> void
  {
    renderer_->OnFrameStart(oxygen::observer_ptr<FrameContext> {
      &frame_context,
    });

    // View resolution belongs after OnFrameStart, which clears last frame's
    // views.
    for (const auto& view_ref : frame_context.GetViews()) {
      const auto& view_context = view_ref.get();
      if (view_context.metadata.is_scene_view) {
        const auto& viewport = view_context.view.viewport;
        renderer_->RegisterResolvedView(view_context.id,
          MakeResolvedView(viewport.width, viewport.height, viewport.top_left_x,
            viewport.top_left_y));
      }
    }
    auto loop = TestEventLoop {};
    oxygen::co::Run(
      loop, RunRenderAsync(renderer_, &frame_context, before_render));
    renderer_->OnFrameEnd(oxygen::observer_ptr<FrameContext> {
      &frame_context,
    });
  }

  std::shared_ptr<FakeGraphics> graphics_;
  std::shared_ptr<Renderer> renderer_;
};

NOLINT_TEST_F(SceneRendererPublicationTest,
  RendererOnRenderSkipsGracefullyWhenNoViewsAreRegistered)
{
  auto config = RendererConfig {};
  config.upload_queue_key = graphics_->QueueKeyFor(QueueRole::kGraphics).get();
  constexpr CapabilitySet kDeferredPublicationWithPostProcessCapabilities
    = RendererCapabilityFamily::kScenePreparation
    | RendererCapabilityFamily::kDeferredShading
    | RendererCapabilityFamily::kLightingData
    | RendererCapabilityFamily::kEnvironmentLighting
    | RendererCapabilityFamily::kFinalOutputComposition;
  auto renderer = std::shared_ptr<Renderer> {
    new Renderer(std::weak_ptr<Graphics>(graphics_), std::move(config),
      kDeferredPublicationWithPostProcessCapabilities),
    DestroyRenderer,
  };

  auto frame_context = FrameContext {};
  PrepareFrameContext(frame_context,
    oxygen::frame::SequenceNumber {
      1U,
    },
    oxygen::frame::Slot {
      0U,
    });
  auto scene = std::make_shared<Scene>("SceneRendererPublicationTest.NoViews");
  frame_context.SetScene(oxygen::observer_ptr<Scene> {
    scene.get(),
  });

  renderer->OnFrameStart(oxygen::observer_ptr<FrameContext> {
    &frame_context,
  });

  auto loop = TestEventLoop {};
  EXPECT_NO_THROW(
    oxygen::co::Run(loop, RunRenderAsync(renderer, &frame_context)));

  renderer->OnFrameEnd(oxygen::observer_ptr<FrameContext> {
    &frame_context,
  });
}

NOLINT_TEST_F(SceneRendererPublicationTest,
  RendererPublishesSceneTexturesThroughViewFrameBindingsAndViewConstants)
{
  auto frame_context = FrameContext {};
  PrepareFrameContext(frame_context,
    oxygen::frame::SequenceNumber {
      1U,
    },
    oxygen::frame::Slot {
      0U,
    });
  auto scene
    = std::make_shared<Scene>("SceneRendererPublicationTest.PublishedBindings");
  frame_context.SetScene(oxygen::observer_ptr<Scene> {
    scene.get(),
  });

  auto framebuffer = MakeFramebuffer("SceneRendererPublicationTest.SceneColor");
  std::ignore = frame_context.RegisterView(MakeView(
    oxygen::observer_ptr {
      framebuffer.get(),
    },
    64.0F, 64.0F, true));

  RunRendererFrame(frame_context);

  auto* scene_renderer = RendererPublicationProbe::GetSceneRenderer(*renderer_);
  ASSERT_NE(scene_renderer, nullptr);
  const auto& published_bindings
    = scene_renderer->GetPublishedViewFrameBindings();
  const auto& scene_texture_bindings
    = scene_renderer->GetSceneTextureBindings();

  EXPECT_EQ(RendererPublicationProbe::GetViewConstants(*renderer_)
              .GetBindlessViewFrameBindingsSlot()
              .value,
    scene_renderer->GetPublishedViewFrameBindingsSlot());
  EXPECT_NE(scene_renderer->GetPublishedViewFrameBindingsSlot(),
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(published_bindings.scene_texture_frame_slot,
    oxygen::kInvalidShaderVisibleIndex);
  // A resolved scene view publishes draw/history tables and attachment views
  // even when the scene has no meshes. Empty contents do not invalidate the
  // ABI.
  EXPECT_NE(
    published_bindings.history_frame_slot, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(
    published_bindings.draw_frame_slot, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(
    published_bindings.frame_exposure_slot, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(scene_renderer->GetPublishedViewId(), oxygen::kInvalidViewId);
  EXPECT_NE(
    scene_texture_bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(
    scene_texture_bindings.scene_color_uav, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(
    scene_texture_bindings.scene_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(scene_texture_bindings.partial_depth_srv,
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(
    scene_texture_bindings.velocity_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(scene_texture_bindings.gbuffer_srvs.at(0),
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(scene_texture_bindings.gbuffer_srvs.at(4),
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(scene_texture_bindings.gbuffer_srvs.at(5),
    oxygen::kInvalidShaderVisibleIndex);
}

NOLINT_TEST_F(SceneRendererPublicationTest,
  PostScenePublicationRetainsThePreSceneExposureRecord)
{
  class ExposureObserver final : public oxygen::vortex::IViewExtension {
  public:
    explicit ExposureObserver(Renderer& renderer)
      : renderer_(renderer)
    {
    }
    auto OnPreRenderViewGpu(
      const oxygen::vortex::ViewRenderGpuContext& /*unused*/) -> void override
    {
      const auto* scene = RendererPublicationProbe::GetSceneRenderer(renderer_);
      ASSERT_NE(scene, nullptr);
      before = scene->GetPublishedViewFrameBindings().frame_exposure_slot;
    }
    auto OnPostRenderViewGpu(
      const oxygen::vortex::ViewRenderGpuContext& /*unused*/) -> void override
    {
      const auto* scene = RendererPublicationProbe::GetSceneRenderer(renderer_);
      ASSERT_NE(scene, nullptr);
      after = scene->GetPublishedViewFrameBindings().frame_exposure_slot;
    }
    oxygen::ShaderVisibleIndex before {
      oxygen::kInvalidShaderVisibleIndex,
    };
    oxygen::ShaderVisibleIndex after {
      oxygen::kInvalidShaderVisibleIndex,
    };

  private:
    // This noncopyable test callback borrows fixture state that outlives
    // callback execution.
    // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
    Renderer& renderer_;
  };
  auto observer = std::make_shared<ExposureObserver>(*renderer_);
  renderer_->RegisterViewExtension(observer);
  auto frame = FrameContext {};
  PrepareFrameContext(frame,
    oxygen::frame::SequenceNumber {
      1U,
    },
    oxygen::frame::Slot {
      0U,
    });
  auto scene = std::make_shared<Scene>("PinnedExposure");
  frame.SetScene(oxygen::observer_ptr {
    scene.get(),
  });
  auto framebuffer = MakeFramebuffer("PinnedExposure.Color");
  std::ignore = frame.RegisterView(MakeView(
    oxygen::observer_ptr {
      framebuffer.get(),
    },
    64.0F, 64.0F, true));
  RunRendererFrame(frame);
  ASSERT_NE(observer->before, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(observer->after, observer->before);
  EXPECT_EQ(sizeof(oxygen::vortex::FrameExposureData), 16U);
  EXPECT_EQ(offsetof(ViewFrameBindings, frame_exposure_slot), 12U);
}

NOLINT_TEST_F(SceneRendererPublicationTest,
  RendererPublishesLightingBindingsThroughViewFrameBindings)
{
  auto frame_context = FrameContext {};
  PrepareFrameContext(frame_context,
    oxygen::frame::SequenceNumber {
      1U,
    },
    oxygen::frame::Slot {
      0U,
    });
  auto scene
    = std::make_shared<Scene>("SceneRendererPublicationTest.LightingBindings");
  frame_context.SetScene(oxygen::observer_ptr<Scene> {
    scene.get(),
  });

  auto framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.LightingBindings");
  std::ignore = frame_context.RegisterView(MakeView(
    oxygen::observer_ptr {
      framebuffer.get(),
    },
    64.0F, 64.0F, true));

  RunRendererFrame(frame_context);

  auto* scene_renderer = RendererPublicationProbe::GetSceneRenderer(*renderer_);
  ASSERT_NE(scene_renderer, nullptr);
  EXPECT_NE(scene_renderer->GetPublishedViewFrameBindings().lighting_frame_slot,
    oxygen::kInvalidShaderVisibleIndex);
}

//! A group with the sun and a lamp is hidden and shown. Each frame draws what
//! was changed before the scene was updated for it, and nothing that came
//! later.
NOLINT_TEST_F(
  SceneRendererPublicationTest, LightsFollowTheirGroupInTheSameFrame)
{
  using oxygen::scene::SceneNodeFlags;

  auto scene
    = std::make_shared<Scene>("SceneRendererPublicationTest.HiddenGroup");
  auto group = scene->CreateNode("Group");
  auto sun = scene->CreateChildNode(group, "Sun");
  auto lamp = scene->CreateChildNode(group, "Lamp");
  ASSERT_HAS_VALUE(sun);
  ASSERT_HAS_VALUE(lamp);
  auto sun_light = oxygen::scene::DirectionalLightSettings {};
  sun_light.atmosphere_light_slot
    = oxygen::scene::AtmosphereLightSlot::kPrimary;
  ASSERT_TRUE(
    sun->GetLight<oxygen::scene::DirectionalLight>().Attach(sun_light));
  ASSERT_TRUE(lamp->GetLight<oxygen::scene::PointLight>().Attach());
  auto framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.HiddenGroup");

  const auto show = [&](const bool shown) -> void {
    EXPECT_TRUE(
      group.GetFlags().SetLocalValue(SceneNodeFlags::kVisible, shown));
  };
  std::uint64_t number = 0U;
  const auto run_frame
    = [&](const std::function<void()>& before_render = {}) -> void {
    ++number;
    auto frame = FrameContext {};
    PrepareFrameContext(frame, oxygen::frame::SequenceNumber { number },
      oxygen::frame::Slot { static_cast<std::uint32_t>(number % 3U) });
    frame.SetScene(oxygen::observer_ptr<Scene> { scene.get() });
    std::ignore = frame.RegisterView(
      MakeView(oxygen::observer_ptr { framebuffer.get() }, 64.0F, 64.0F, true));
    RunRendererFrame(frame, before_render);
  };
  const auto expect_drawn = [&](const std::size_t lights_of_each_kind) -> void {
    const auto* scene_renderer
      = RendererPublicationProbe::GetSceneRenderer(*renderer_);
    ASSERT_NE(scene_renderer, nullptr);
    const auto& selection
      = RendererPublicationProbe::GetFrameLightSelection(*scene_renderer);
    EXPECT_EQ(selection.directional_lights.size(), lights_of_each_kind);
    EXPECT_EQ(selection.local_lights.size(), lights_of_each_kind);
    EXPECT_EQ(
      scene->GetDirectionalLightResolver().ResolvePrimarySun().has_value(),
      lights_of_each_kind != 0U);
  };

  run_frame();
  ASSERT_NO_FATAL_FAILURE(expect_drawn(1U));

  show(false);
  run_frame();
  ASSERT_NO_FATAL_FAILURE(expect_drawn(0U));

  show(true);
  run_frame();
  ASSERT_NO_FATAL_FAILURE(expect_drawn(1U));

  run_frame([&] -> void { show(false); });
  ASSERT_NO_FATAL_FAILURE(expect_drawn(1U));
  run_frame();
  ASSERT_NO_FATAL_FAILURE(expect_drawn(0U));
}

NOLINT_TEST_F(SceneRendererPublicationTest,
  FrameStartInvalidatesPublicationUntilRenderTimeResize)
{
  auto frame_context = FrameContext {};
  PrepareFrameContext(frame_context,
    oxygen::frame::SequenceNumber {
      1U,
    },
    oxygen::frame::Slot {
      0U,
    });
  auto scene = std::make_shared<Scene>("SceneRendererPublicationTest.Resize");
  frame_context.SetScene(oxygen::observer_ptr<Scene> {
    scene.get(),
  });

  auto framebuffer = MakeFramebuffer("SceneRendererPublicationTest.Resize");
  const auto view_id = frame_context.RegisterView(MakeView(
    oxygen::observer_ptr {
      framebuffer.get(),
    },
    64.0F, 64.0F, true));

  RunRendererFrame(frame_context);

  auto* scene_renderer = RendererPublicationProbe::GetSceneRenderer(*renderer_);
  ASSERT_NE(scene_renderer, nullptr);
  ASSERT_NE(scene_renderer->GetPublishedViewFrameBindingsSlot(),
    oxygen::kInvalidShaderVisibleIndex);

  PrepareFrameContext(frame_context,
    oxygen::frame::SequenceNumber {
      2U,
    },
    oxygen::frame::Slot {
      1U,
    });
  auto resized_framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.Resize.NewTarget",
      {
        128U,
        72U,
      });
  auto resized_view = MakeView(
    oxygen::observer_ptr {
      resized_framebuffer.get(),
    },
    128.0F, 72.0F, true);
  resized_view.id = view_id;
  frame_context.UpdateView(view_id, resized_view);

  renderer_->OnFrameStart(oxygen::observer_ptr<FrameContext> {
    &frame_context,
  });

  EXPECT_EQ(scene_renderer->GetSceneTextures().GetExtent(),
    (glm::uvec2 {
      64U,
      64U,
    }));
  EXPECT_EQ(scene_renderer->GetPublishedViewFrameBindingsSlot(),
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(scene_renderer->GetSceneTextureBindings().scene_color_srv,
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(scene_renderer->GetSceneTextureBindings().valid_flags, 0U);

  renderer_->RegisterResolvedView(view_id, MakeResolvedView(128.0F, 72.0F));
  auto loop = TestEventLoop {};
  oxygen::co::Run(loop, RunRenderAsync(renderer_, &frame_context));

  EXPECT_EQ(scene_renderer->GetSceneTextures().GetExtent(),
    (glm::uvec2 {
      128U,
      72U,
    }));
  EXPECT_NE(scene_renderer->GetPublishedViewFrameBindingsSlot(),
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(
    scene_renderer->GetPublishedViewFrameBindings().scene_texture_frame_slot,
    oxygen::kInvalidShaderVisibleIndex);
}

NOLINT_TEST_F(SceneRendererPublicationTest,
  RenderTimeResizeTracksTargetsUpdatedAfterFrameStart)
{
  auto scene
    = std::make_shared<Scene>("SceneRendererPublicationTest.LateResize");

  auto first_frame = FrameContext {};
  PrepareFrameContext(first_frame,
    oxygen::frame::SequenceNumber {
      1U,
    },
    oxygen::frame::Slot {
      0U,
    });
  first_frame.SetScene(oxygen::observer_ptr<Scene> {
    scene.get(),
  });
  auto initial_framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.LateResize.Initial",
      {
        96U,
        54U,
      });
  auto initial_view = MakeView(
    oxygen::observer_ptr {
      initial_framebuffer.get(),
    },
    96.0F, 54.0F, true);
  const auto view_id = first_frame.RegisterView(initial_view);
  renderer_->RegisterResolvedView(view_id, MakeResolvedView(96.0F, 54.0F));

  RunRendererFrame(first_frame);

  auto* scene_renderer = RendererPublicationProbe::GetSceneRenderer(*renderer_);
  ASSERT_NE(scene_renderer, nullptr);
  ASSERT_EQ(scene_renderer->GetSceneTextures().GetExtent(),
    (glm::uvec2 {
      96U,
      54U,
    }));

  auto resize_frame = FrameContext {};
  PrepareFrameContext(resize_frame,
    oxygen::frame::SequenceNumber {
      2U,
    },
    oxygen::frame::Slot {
      1U,
    });
  resize_frame.SetScene(oxygen::observer_ptr<Scene> {
    scene.get(),
  });
  auto old_framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.LateResize.Old",
      {
        96U,
        54U,
      });
  auto new_framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.LateResize.New",
      {
        192U,
        108U,
      });
  auto stale_view = MakeView(
    oxygen::observer_ptr {
      old_framebuffer.get(),
    },
    96.0F, 54.0F, true);
  const auto resize_view_id = resize_frame.RegisterView(stale_view);
  renderer_->RegisterResolvedView(
    resize_view_id, MakeResolvedView(96.0F, 54.0F));

  renderer_->OnFrameStart(oxygen::observer_ptr<FrameContext> {
    &resize_frame,
  });
  ASSERT_EQ(scene_renderer->GetSceneTextures().GetExtent(),
    (glm::uvec2 {
      96U,
      54U,
    }));

  auto resized_view = MakeView(
    oxygen::observer_ptr {
      new_framebuffer.get(),
    },
    96.0F, 54.0F, true);
  resized_view.id = resize_view_id;
  resize_frame.UpdateView(resize_view_id, resized_view);

  auto loop = TestEventLoop {};
  EXPECT_NO_THROW(
    oxygen::co::Run(loop, RunRenderAsync(renderer_, &resize_frame)));
  renderer_->OnFrameEnd(oxygen::observer_ptr<FrameContext> {
    &resize_frame,
  });

  EXPECT_EQ(scene_renderer->GetSceneTextures().GetExtent(),
    (glm::uvec2 {
      192U,
      108U,
    }));

  auto steady_frame = FrameContext {};
  PrepareFrameContext(steady_frame,
    oxygen::frame::SequenceNumber {
      3U,
    },
    oxygen::frame::Slot {
      0U,
    });
  steady_frame.SetScene(oxygen::observer_ptr<Scene> {
    scene.get(),
  });
  auto steady_view = MakeView(
    oxygen::observer_ptr {
      new_framebuffer.get(),
    },
    96.0F, 54.0F, true);
  const auto steady_view_id = steady_frame.RegisterView(steady_view);
  renderer_->RegisterResolvedView(
    steady_view_id, MakeResolvedView(96.0F, 54.0F));

  renderer_->OnFrameStart(oxygen::observer_ptr<FrameContext> {
    &steady_frame,
  });

  EXPECT_EQ(scene_renderer->GetSceneTextures().GetExtent(),
    (glm::uvec2 {
      192U,
      108U,
    }));
}

NOLINT_TEST_F(SceneRendererPublicationTest,
  ResolveAndCleanupPublishExplicitArtifactsInsteadOfLiveAttachments)
{
  auto config = SceneTexturesConfig {
    .extent = { 96U, 54U },
    .enable_velocity = false,
    .enable_custom_depth = false,
    .gbuffer_count = 4U,
    .msaa_sample_count = 1U,
  };
  auto scene_renderer
    = SceneRenderer(*renderer_, *graphics_, config, ShadingMode::kDeferred);
  auto frame_context = FrameContext {};
  PrepareFrameContext(frame_context,
    oxygen::frame::SequenceNumber {
      1U,
    },
    oxygen::frame::Slot {
      0U,
    });
  auto scene
    = std::make_shared<Scene>("SceneRendererPublicationTest.ResolveAndCleanup");
  frame_context.SetScene(oxygen::observer_ptr<Scene> {
    scene.get(),
  });
  auto framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.ResolveAndCleanup",
      {
        96U,
        54U,
      });
  const auto view_id = frame_context.RegisterView(MakeView(
    oxygen::observer_ptr {
      framebuffer.get(),
    },
    96.0F, 54.0F, true));
  auto resolved_view = MakeResolvedView(96.0F, 54.0F);

  auto render_context = RenderContext {};
  render_context.scene = oxygen::observer_ptr<Scene> {
    scene.get(),
  };
  render_context.frame_slot = oxygen::frame::Slot {
    0U,
  };
  render_context.frame_sequence = oxygen::frame::SequenceNumber {
    1U,
  };
  render_context.active_view_index = std::size_t {
    0U,
  };
  {
    auto& view_entry = render_context.frame_views.emplace_back();
    view_entry.view_id = view_id;
    view_entry.is_scene_view = true;
    view_entry.resolved_view = oxygen::observer_ptr<const ResolvedView> {
      &resolved_view,
    };
    view_entry.primary_target = oxygen::observer_ptr<Framebuffer> {
      framebuffer.get(),
    };
  }
  render_context.current_view.view_id = view_id;
  render_context.current_view.exposure_view_id = view_id;
  render_context.current_view.resolved_view
    = oxygen::observer_ptr<const ResolvedView> {
        &resolved_view,
      };
  render_context.view_constants = {
    .buffer = graphics_->CreateBuffer({
      .size_bytes = 1024U,
      .usage = oxygen::graphics::BufferUsage::kConstant,
      .memory = oxygen::graphics::BufferMemory::kUpload,
      .debug_name = "SceneRendererPublicationTest.ViewConstants",
    }),
  };

  scene_renderer.OnFrameStart(frame_context);
  graphics_->texture_copy_log_.copies.clear();
  scene_renderer.OnRender(render_context);

  const auto& bindings = scene_renderer.GetSceneTextureBindings();
  const auto& extracts = scene_renderer.GetSceneTextureExtracts();

  EXPECT_EQ(bindings.velocity_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.custom_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.custom_stencil_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.scene_color_uav, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.scene_color_uav, bindings.scene_color_srv);
  EXPECT_NE(bindings.scene_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_TRUE(extracts.resolved_scene_color.valid);
  EXPECT_NE(extracts.resolved_scene_color.texture,
    &scene_renderer.GetSceneTextures().GetSceneColor());
  EXPECT_TRUE(extracts.resolved_scene_depth.valid);
  EXPECT_NE(extracts.resolved_scene_depth.texture, nullptr);
  EXPECT_TRUE(std::ranges::any_of(graphics_->texture_copy_log_.copies,
    [&scene_renderer, &extracts](const auto& copy) -> bool {
      return copy.src
        == scene_renderer.GetSceneTextures().GetSceneColorResource().get()
        && copy.dst == extracts.resolved_scene_color.texture;
    }));
  EXPECT_TRUE(std::ranges::any_of(graphics_->texture_copy_log_.copies,
    [&scene_renderer, &extracts](const auto& copy) -> bool {
      return copy.src
        == scene_renderer.GetSceneTextures().GetSceneDepthResource().get()
        && copy.dst == extracts.resolved_scene_depth.texture;
    }));
  EXPECT_TRUE(extracts.prev_scene_depth.valid);
  EXPECT_EQ(
    extracts.prev_scene_depth.texture, extracts.resolved_scene_depth.texture);
  EXPECT_NE(extracts.resolved_scene_depth.texture,
    &scene_renderer.GetSceneTextures().GetSceneDepth());
  ASSERT_NE(extracts.resolved_scene_depth.retained_texture, nullptr);
  EXPECT_EQ(extracts.prev_scene_depth.retained_texture,
    extracts.resolved_scene_depth.retained_texture);
  EXPECT_FALSE(extracts.prev_scene_depth.retained_texture.owner_before(
    extracts.resolved_scene_depth.retained_texture));
  EXPECT_FALSE(extracts.resolved_scene_depth.retained_texture.owner_before(
    extracts.prev_scene_depth.retained_texture));
  EXPECT_TRUE(std::ranges::none_of(
    graphics_->texture_copy_log_.copies, [&extracts](const auto& copy) -> bool {
      return copy.src == extracts.resolved_scene_depth.texture
        || copy.src == copy.dst;
    }));
  EXPECT_FALSE(extracts.prev_velocity.valid);
  EXPECT_EQ(extracts.prev_velocity.texture, nullptr);
}

NOLINT_TEST_F(SceneRendererPublicationTest, CleanupRejectsUnusableResolvedDepth)
{
  auto config = SceneTexturesConfig {
    .extent = { 4U, 4U },
    .enable_velocity = false,
    .enable_custom_depth = false,
    .gbuffer_count = 4U,
    .msaa_sample_count = 1U,
  };
  auto scene_renderer
    = SceneRenderer(*renderer_, *graphics_, config, ShadingMode::kDeferred);
  auto depth_desc = TextureDesc {};
  depth_desc.width = 4U;
  depth_desc.height = 4U;
  depth_desc.format = Format::kDepth32Stencil8;
  depth_desc.debug_name = "CleanupResolvedDepth";
  depth_desc.is_shader_resource = true;
  depth_desc.initial_state = ResourceStates::kCommon;
  auto texture = graphics_->CreateTexture(depth_desc);
  ASSERT_NE(texture, nullptr);
  auto resolved = oxygen::vortex::SceneTextureExtractRef {};
  resolved.retained_texture = texture;
  resolved.texture = texture.get();
  resolved.valid = true;
  auto valid_null = resolved;
  valid_null.texture = nullptr;
  auto invalid_nonnull = resolved;
  invalid_nonnull.valid = false;
  const std::array unusable {
    valid_null,
    invalid_nonnull,
    oxygen::vortex::SceneTextureExtractRef {},
  };
  const auto copies_before = graphics_->texture_copy_log_.copies.size();
  for (std::size_t index = 0U; index < unusable.size(); ++index) {
    SCOPED_TRACE(index);
    // Prime an owned previous snapshot before each failure case, so clearing
    // cannot pass merely because an earlier case already left it empty.
    RendererPublicationProbe::CleanupWithResolvedDepth(
      scene_renderer, resolved);
    const auto& previous
      = scene_renderer.GetSceneTextureExtracts().prev_scene_depth;
    ASSERT_TRUE(previous.valid);
    ASSERT_EQ(previous.texture, resolved.texture);
    ASSERT_EQ(previous.retained_texture, resolved.retained_texture);
    EXPECT_FALSE(
      previous.retained_texture.owner_before(resolved.retained_texture));
    EXPECT_FALSE(
      resolved.retained_texture.owner_before(previous.retained_texture));

    RendererPublicationProbe::CleanupWithResolvedDepth(
      scene_renderer, unusable.at(index));
    EXPECT_FALSE(previous.valid);
    EXPECT_EQ(previous.texture, nullptr);
    EXPECT_EQ(previous.retained_texture, nullptr);
    EXPECT_EQ(previous.exposure, nullptr);
    EXPECT_EQ(previous.fallback, nullptr);
    EXPECT_EQ(previous.source_color, nullptr);
  }
  EXPECT_EQ(graphics_->texture_copy_log_.copies.size(), copies_before);
}

NOLINT_TEST_F(SceneRendererPublicationTest,
  DestructorReleasesExtractArtifactsWithoutAnotherFrameStart)
{
  auto& registry = graphics_->GetResourceRegistry();
  const auto baseline_registered = registry.GetRegisteredResourceCount();
  auto post_render_registered = baseline_registered;

  {
    auto config = SceneTexturesConfig {
      .extent = { 96U, 54U },
      .enable_velocity = true,
      .enable_custom_depth = false,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    };
    auto scene_renderer
      = SceneRenderer(*renderer_, *graphics_, config, ShadingMode::kDeferred);
    auto frame_context = FrameContext {};
    PrepareFrameContext(frame_context,
      oxygen::frame::SequenceNumber {
        1U,
      },
      oxygen::frame::Slot {
        0U,
      });
    auto scene = std::make_shared<Scene>(
      "SceneRendererPublicationTest.DestructorCleanup");
    frame_context.SetScene(oxygen::observer_ptr<Scene> {
      scene.get(),
    });
    auto framebuffer
      = MakeFramebuffer("SceneRendererPublicationTest.DestructorCleanup",
        {
          96U,
          54U,
        });
    const auto view_id = frame_context.RegisterView(MakeView(
      oxygen::observer_ptr {
        framebuffer.get(),
      },
      96.0F, 54.0F, true));
    auto resolved_view = MakeResolvedView(96.0F, 54.0F);

    auto render_context = RenderContext {};
    render_context.scene = oxygen::observer_ptr<Scene> {
      scene.get(),
    };
    render_context.frame_slot = oxygen::frame::Slot {
      0U,
    };
    render_context.frame_sequence = oxygen::frame::SequenceNumber {
      1U,
    };
    render_context.active_view_index = std::size_t {
      0U,
    };
    {
      auto& view_entry = render_context.frame_views.emplace_back();
      view_entry.view_id = view_id;
      view_entry.is_scene_view = true;
      view_entry.resolved_view = oxygen::observer_ptr<const ResolvedView> {
        &resolved_view,
      };
      view_entry.primary_target = oxygen::observer_ptr<Framebuffer> {
        framebuffer.get(),
      };
    }
    render_context.current_view.view_id = view_id;
    render_context.current_view.exposure_view_id = view_id;
    render_context.current_view.resolved_view
      = oxygen::observer_ptr<const ResolvedView> {
          &resolved_view,
        };
    render_context.view_constants = {
      .buffer = graphics_->CreateBuffer({
        .size_bytes = 1024U,
        .usage = oxygen::graphics::BufferUsage::kConstant,
        .memory = oxygen::graphics::BufferMemory::kUpload,
        .debug_name
        = "SceneRendererPublicationTest.DestructorCleanup.ViewConstants",
      }),
    };

    scene_renderer.OnFrameStart(frame_context);
    graphics_->texture_copy_log_.copies.clear();
    scene_renderer.OnRender(render_context);

    const auto& extracts = scene_renderer.GetSceneTextureExtracts();
    EXPECT_TRUE(extracts.resolved_scene_color.valid);
    EXPECT_TRUE(extracts.resolved_scene_depth.valid);
    EXPECT_TRUE(extracts.prev_scene_depth.valid);
    EXPECT_TRUE(extracts.prev_velocity.valid);
    EXPECT_EQ(
      extracts.prev_scene_depth.texture, extracts.resolved_scene_depth.texture);
    EXPECT_NE(extracts.resolved_scene_depth.texture,
      &scene_renderer.GetSceneTextures().GetSceneDepth());
    ASSERT_NE(extracts.resolved_scene_depth.retained_texture, nullptr);
    EXPECT_EQ(extracts.prev_scene_depth.retained_texture,
      extracts.resolved_scene_depth.retained_texture);
    EXPECT_FALSE(extracts.prev_scene_depth.retained_texture.owner_before(
      extracts.resolved_scene_depth.retained_texture));
    EXPECT_FALSE(extracts.resolved_scene_depth.retained_texture.owner_before(
      extracts.prev_scene_depth.retained_texture));
    EXPECT_TRUE(std::ranges::none_of(graphics_->texture_copy_log_.copies,
      [&extracts](const auto& copy) -> bool {
        return copy.src == extracts.resolved_scene_depth.texture
          || copy.src == copy.dst;
      }));
    EXPECT_TRUE(std::ranges::any_of(graphics_->texture_copy_log_.copies,
      [&scene_renderer, &extracts](const auto& copy) -> bool {
        return copy.src == scene_renderer.GetSceneTextures().GetVelocity()
          && copy.dst == extracts.prev_velocity.texture;
      }));
    post_render_registered = registry.GetRegisteredResourceCount();
    EXPECT_GT(post_render_registered, baseline_registered);
  }

  // Extract artifacts are SceneRenderer-owned and must be released on
  // destruction. Renderer-owned publication state may legitimately persist
  // across SceneRenderer instances, so the count must drop but not necessarily
  // return exactly to the baseline.
  EXPECT_GE(registry.GetRegisteredResourceCount(), baseline_registered);
  EXPECT_LT(registry.GetRegisteredResourceCount(), post_render_registered);
}

NOLINT_TEST_F(SceneRendererPublicationTest,
  Stage3PublicationKeepsSceneColorAndGBuffersInvalidUntilStage10)
{
  auto config = SceneTexturesConfig {
    .extent = { 96U, 54U },
    .enable_velocity = true,
    .enable_custom_depth = true,
    .gbuffer_count = 4U,
    .msaa_sample_count = 1U,
  };
  auto scene_renderer
    = SceneRenderer(*renderer_, *graphics_, config, ShadingMode::kDeferred);
  auto stage10_scene
    = std::make_shared<Scene>("SceneRendererPublicationTest.Stage3ToStage10");
  auto stage10_framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.Stage3ToStage10");
  auto stage10_view = MakeResolvedView(96.0F, 54.0F);
  auto stage10_context = MakeSceneRenderContext(stage10_scene,
    ViewId {
      7U,
    },
    stage10_view,
    oxygen::observer_ptr {
      stage10_framebuffer.get(),
    });

  scene_renderer.PublishDepthPrepassProducts();
  auto bindings = scene_renderer.GetSceneTextureBindings();
  EXPECT_NE(bindings.scene_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.partial_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.velocity_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(0), oxygen::kInvalidShaderVisibleIndex);

  scene_renderer.PublishBasePassVelocity();
  bindings = scene_renderer.GetSceneTextureBindings();
  EXPECT_EQ(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.scene_color_uav, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(0), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(1), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(2), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(3), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(4), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(5), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.scene_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.partial_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.velocity_srv, oxygen::kInvalidShaderVisibleIndex);

  // Stage 10 republishes on the view's pre-scene record.

  scene_renderer.PublishViewFrameBindings(

    stage10_context.current_view.view_id, ViewFrameBindings {},

    oxygen::kInvalidShaderVisibleIndex);

  ASSERT_TRUE(
    scene_renderer.PublishDeferredBasePassSceneTextures(stage10_context));
  bindings = scene_renderer.GetSceneTextureBindings();
  EXPECT_NE(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.stencil_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.gbuffer_srvs.at(0), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.gbuffer_srvs.at(1), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.gbuffer_srvs.at(2), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.gbuffer_srvs.at(3), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(4), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(5), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.scene_color_uav, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.scene_color_uav, bindings.scene_color_srv);
  EXPECT_NE(
    scene_renderer.GetPublishedViewFrameBindings().scene_texture_frame_slot,
    oxygen::kInvalidShaderVisibleIndex);

  scene_renderer.PublishCustomDepthProducts();
  bindings = scene_renderer.GetSceneTextureBindings();
  EXPECT_NE(bindings.custom_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.custom_stencil_srv, oxygen::kInvalidShaderVisibleIndex);
}

NOLINT_TEST_F(SceneRendererPublicationTest,
  Stage10PublicationPromotesSceneColorGBuffersAndKeepsVelocityAlive)
{
  auto scene_renderer = SceneRenderer(*renderer_, *graphics_,
    SceneTexturesConfig {
      .extent = { 64U, 64U },
      .enable_velocity = true,
      .enable_custom_depth = false,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    },
    ShadingMode::kDeferred);
  auto stage10_scene = std::make_shared<Scene>(
    "SceneRendererPublicationTest.Stage10Publication");
  auto stage10_framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.Stage10Publication");
  auto stage10_view = MakeResolvedView(64.0F, 64.0F);
  auto stage10_context = MakeSceneRenderContext(stage10_scene,
    ViewId {
      11U,
    },
    stage10_view,
    oxygen::observer_ptr {
      stage10_framebuffer.get(),
    });

  scene_renderer.PublishBasePassVelocity();

  auto bindings = scene_renderer.GetSceneTextureBindings();
  EXPECT_NE(bindings.velocity_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(0), oxygen::kInvalidShaderVisibleIndex);

  // Stage 10 republishes on the view's pre-scene record.

  scene_renderer.PublishViewFrameBindings(

    stage10_context.current_view.view_id, ViewFrameBindings {},

    oxygen::kInvalidShaderVisibleIndex);

  ASSERT_TRUE(
    scene_renderer.PublishDeferredBasePassSceneTextures(stage10_context));

  bindings = scene_renderer.GetSceneTextureBindings();
  EXPECT_NE(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.gbuffer_srvs.at(0), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.velocity_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(
    scene_renderer.GetPublishedViewFrameBindings().scene_texture_frame_slot,
    oxygen::kInvalidShaderVisibleIndex);
}

NOLINT_TEST_F(SceneRendererPublicationTest,
  SceneTexturesRebuildHelperAloneDoesNotPublishStage10Products)
{
  auto scene_renderer = SceneRenderer(*renderer_, *graphics_,
    SceneTexturesConfig {
      .extent = { 64U, 64U },
      .enable_velocity = true,
      .enable_custom_depth = false,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    },
    ShadingMode::kDeferred);
  auto stage10_scene
    = std::make_shared<Scene>("SceneRendererPublicationTest.RebuildHelper");
  auto stage10_framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.RebuildHelper");
  auto stage10_view = MakeResolvedView(64.0F, 64.0F);
  auto stage10_context = MakeSceneRenderContext(stage10_scene,
    ViewId {
      8U,
    },
    stage10_view,
    oxygen::observer_ptr {
      stage10_framebuffer.get(),
    });

  scene_renderer.PublishDepthPrepassProducts();
  scene_renderer.PublishBasePassVelocity();

  scene_renderer.GetSceneTextures().RebuildWithGBuffers();

  auto bindings = scene_renderer.GetSceneTextureBindings();
  EXPECT_NE(bindings.scene_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.partial_depth_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.velocity_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.scene_color_uav, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.stencil_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(0), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(1), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(2), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(3), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(4), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(5), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(
    scene_renderer.GetPublishedViewFrameBindings().scene_texture_frame_slot,
    oxygen::kInvalidShaderVisibleIndex);

  // Stage 10 republishes on the view's pre-scene record.

  scene_renderer.PublishViewFrameBindings(

    stage10_context.current_view.view_id, ViewFrameBindings {},

    oxygen::kInvalidShaderVisibleIndex);

  ASSERT_TRUE(
    scene_renderer.PublishDeferredBasePassSceneTextures(stage10_context));

  bindings = scene_renderer.GetSceneTextureBindings();
  EXPECT_NE(bindings.scene_color_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.scene_color_uav, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.stencil_srv, oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.gbuffer_srvs.at(0), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.gbuffer_srvs.at(1), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.gbuffer_srvs.at(2), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(bindings.gbuffer_srvs.at(3), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(4), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_EQ(bindings.gbuffer_srvs.at(5), oxygen::kInvalidShaderVisibleIndex);
  EXPECT_NE(
    scene_renderer.GetPublishedViewFrameBindings().scene_texture_frame_slot,
    oxygen::kInvalidShaderVisibleIndex);
}

NOLINT_TEST_F(SceneRendererPublicationTest,
  RenderContextViewStateMaterializesAllEligibleViewsWithoutSelectingTheCursor)
{
  auto frame_context = FrameContext {};
  PrepareFrameContext(frame_context,
    oxygen::frame::SequenceNumber {
      1U,
    },
    oxygen::frame::Slot {
      0U,
    });

  auto overlay_fb = MakeFramebuffer("SceneRendererPublicationTest.Overlay");
  auto scene_fb_small
    = MakeFramebuffer("SceneRendererPublicationTest.SceneSmall");
  auto scene_fb_large
    = MakeFramebuffer("SceneRendererPublicationTest.SceneLarge",
      {
        128U,
        72U,
      });

  std::ignore = frame_context.RegisterView(MakeView(
    oxygen::observer_ptr {
      overlay_fb.get(),
    },
    48.0F, 48.0F, false));
  const auto first_scene_id = frame_context.RegisterView(MakeView(
    oxygen::observer_ptr {
      scene_fb_small.get(),
    },
    64.0F, 64.0F, true));
  std::ignore = frame_context.RegisterView(MakeView(
    oxygen::observer_ptr {
      scene_fb_large.get(),
    },
    128.0F, 72.0F, true));

  auto render_context = RenderContext {};
  RendererPublicationProbe::PopulateRenderContextViewState(
    *renderer_, render_context, frame_context, false);

  ASSERT_EQ(render_context.frame_views.size(), 3U);
  EXPECT_EQ(render_context.GetActiveViewEntry(), nullptr);
  EXPECT_EQ(render_context.current_view.view_id, oxygen::kInvalidViewId);
  EXPECT_EQ(render_context.current_view.prepared_frame.get(), nullptr);
  EXPECT_EQ(
    render_context.active_view_index, std::numeric_limits<std::size_t>::max());
  EXPECT_EQ(render_context.frame_views.at(1).view_id, first_scene_id);
  EXPECT_TRUE(render_context.frame_views.at(1).is_scene_view);
  EXPECT_EQ(render_context.pass_target.get(),
    render_context.frame_views.front().primary_target.get());
}

NOLINT_TEST_F(SceneRendererPublicationTest,
  RuntimeCameraPublicationPreservesAuthoredScissor)
{
  auto frame = FrameContext {};
  PrepareFrameContext(frame,
    oxygen::frame::SequenceNumber {
      1U,
    },
    oxygen::frame::Slot {
      0U,
    });
  auto scene = std::make_shared<oxygen::scene::Scene>("ScissorPublication");
  auto camera = scene->CreateNode("Camera");
  ASSERT_TRUE(
    camera.AttachCamera(std::make_unique<oxygen::scene::PerspectiveCamera>()));
  frame.SetScene(oxygen::observer_ptr {
    scene.get(),
  });
  auto config = oxygen::View {};
  config.viewport = ViewPort {
    .width = 64.0F,
    .height = 64.0F,
  };
  config.scissor = {
    .left = 7,
    .top = 9,
    .right = 51,
    .bottom = 55,
  };
  auto intent = CompositionView::ForScene(
    ViewId {
      821U,
    },
    config, camera);
  auto target = MakeFramebuffer("ScissorPublication");
  ASSERT_NE(renderer_->PublishRuntimeCompositionView(frame,
              { .composition_view = intent,
                .render_target = oxygen::observer_ptr { target.get(), }, }),
    oxygen::kInvalidViewId);
  auto context = RenderContext {};
  RendererPublicationProbe::PopulateRenderContextViewState(
    *renderer_, context, frame, false);
  ASSERT_EQ(context.frame_views.size(), 1U);
  ASSERT_NE(context.frame_views.at(0).resolved_view, nullptr);
  const auto scissor = context.frame_views.at(0).resolved_view->Scissor();
  EXPECT_EQ(scissor.left, 7);
  EXPECT_EQ(scissor.top, 9);
  EXPECT_EQ(scissor.right, 51);
  EXPECT_EQ(scissor.bottom, 55);
}

NOLINT_TEST_F(SceneRendererPublicationTest,
  RuntimeAuxiliaryDependencyOrdersProducerBeforeConsumer)
{
  auto frame_context = FrameContext {};
  PrepareFrameContext(frame_context,
    oxygen::frame::SequenceNumber {
      1U,
    },
    oxygen::frame::Slot {
      0U,
    });

  auto consumer_fb
    = MakeFramebuffer("SceneRendererPublicationTest.AuxConsumer");
  auto producer_fb
    = MakeFramebuffer("SceneRendererPublicationTest.AuxProducer");

  auto make_composition_view
    = [](const ViewId id, std::string_view name) -> CompositionView {
    auto view = CompositionView {};
    view.name = name;
    view.id = id;
    view.view.viewport = ViewPort {
      .top_left_x = 0.0F,
      .top_left_y = 0.0F,
      .width = 64.0F,
      .height = 64.0F,
      .min_depth = 0.0F,
      .max_depth = 1.0F,
    };
    return view;
  };

  auto consumer = make_composition_view(
    ViewId {
      501U,
    },
    "AuxConsumer");
  consumer.consumed_aux_outputs.push_back(CompositionView::AuxInputDesc {
    .id = CompositionView::AuxOutputId { 7001U, },
    .kind = CompositionView::AuxOutputKind::kColorTexture,
    .required = true,
  });
  auto producer = make_composition_view(
    ViewId {
      502U,
    },
    "AuxProducer");
  producer.view_kind = CompositionView::ViewKind::kAuxiliary;
  producer.produced_aux_outputs.push_back(CompositionView::AuxOutputDesc {
    .id = CompositionView::AuxOutputId { 7001U, },
    .kind = CompositionView::AuxOutputKind::kColorTexture,
    .debug_name = "AuxProducer.Color",
  });

  const auto published_consumer_id
    = renderer_->PublishRuntimeCompositionView(frame_context,
      Renderer::RuntimeViewPublishInput {
        .composition_view = consumer,
        .render_target = oxygen::observer_ptr { consumer_fb.get(), },
        .composite_source = oxygen::observer_ptr { consumer_fb.get(), },
      });
  const auto published_producer_id
    = renderer_->PublishRuntimeCompositionView(frame_context,
      Renderer::RuntimeViewPublishInput {
        .composition_view = producer,
        .render_target = oxygen::observer_ptr { producer_fb.get(), },
        .composite_source = oxygen::observer_ptr { producer_fb.get(), },
      });

  auto render_context = RenderContext {};
  RendererPublicationProbe::PopulateRenderContextViewState(
    *renderer_, render_context, frame_context, false);

  ASSERT_EQ(render_context.frame_views.size(), 2U);
  EXPECT_EQ(render_context.frame_views.at(0).view_id, published_producer_id);
  EXPECT_EQ(render_context.frame_views.at(0).view_kind,
    CompositionView::ViewKind::kAuxiliary);
  EXPECT_EQ(render_context.frame_views.at(1).view_id, published_consumer_id);
  ASSERT_EQ(render_context.frame_views.at(1).resolved_aux_inputs.size(), 1U);
  const auto& resolved
    = render_context.frame_views.at(1).resolved_aux_inputs.at(0);
  EXPECT_TRUE(resolved.valid);
  EXPECT_EQ(resolved.input.id,
    (CompositionView::AuxOutputId {
      7001U,
    }));
  EXPECT_EQ(resolved.kind, CompositionView::AuxOutputKind::kColorTexture);
  EXPECT_EQ(resolved.producer_view_id, published_producer_id);
  EXPECT_EQ(resolved.debug_name, "AuxProducer.Color");
  EXPECT_EQ(render_context.pass_target.get(), producer_fb.get());
}

NOLINT_TEST_F(SceneRendererPublicationTest,
  Stage5PublishesRealScreenHzbProductsForDeferredViews)
{
  auto scene_renderer = SceneRenderer(*renderer_, *graphics_,
    SceneTexturesConfig {
      .extent = { 96U, 54U },
      .enable_velocity = true,
      .enable_custom_depth = false,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    },
    ShadingMode::kDeferred);

  auto frame_context = FrameContext {};
  PrepareFrameContext(frame_context,
    oxygen::frame::SequenceNumber {
      1U,
    },
    oxygen::frame::Slot {
      0U,
    });
  auto scene
    = std::make_shared<Scene>("SceneRendererPublicationTest.Stage5ScreenHzb");
  frame_context.SetScene(oxygen::observer_ptr<Scene> {
    scene.get(),
  });

  auto framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.Stage5ScreenHzb",
      {
        96U,
        54U,
      });
  const auto view_id = ViewId {
    11U,
  };
  auto resolved_view = MakeResolvedView(96.0F, 54.0F);
  auto render_context = MakeSceneRenderContext(scene, view_id, resolved_view,
    oxygen::observer_ptr {
      framebuffer.get(),
    });

  scene_renderer.OnFrameStart(frame_context);
  graphics_->dispatch_log_.dispatches.clear();
  graphics_->compute_pipeline_log_.binds.clear();
  graphics_->texture_copy_log_.copies.clear();
  // DepthWrite -> DepthRead -> ShaderResource must remain legal across
  // the prepass and HZB stages in their shared command recording.
  ASSERT_TRUE(scene_renderer.OnRender(render_context));

  const auto& screen_hzb = scene_renderer.GetPublishedScreenHzbBindings();
  EXPECT_NE(
    scene_renderer.GetPublishedViewFrameBindings().screen_hzb_frame_slot,
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_TRUE(
    (screen_hzb.flags & oxygen::vortex::kScreenHzbFrameBindingsFlagAvailable)
    != 0U);
  EXPECT_TRUE(
    (screen_hzb.flags & oxygen::vortex::kScreenHzbFrameBindingsFlagClosestValid)
    != 0U);
  EXPECT_TRUE((screen_hzb.flags
                & oxygen::vortex::kScreenHzbFrameBindingsFlagFurthestValid)
    != 0U);
  EXPECT_TRUE(screen_hzb.closest_srv.IsValid());
  EXPECT_TRUE(screen_hzb.furthest_srv.IsValid());
  EXPECT_EQ(screen_hzb.width, 64U);
  EXPECT_EQ(screen_hzb.height, 32U);
  EXPECT_EQ(screen_hzb.mip_count, 6U);
  EXPECT_TRUE(render_context.current_view.screen_hzb_available);
  ASSERT_NE(
    render_context.current_view.screen_hzb_closest_texture.get(), nullptr);
  ASSERT_NE(
    render_context.current_view.screen_hzb_furthest_texture.get(), nullptr);
  EXPECT_EQ(render_context.current_view.screen_hzb_width, screen_hzb.width);
  EXPECT_EQ(render_context.current_view.screen_hzb_height, screen_hzb.height);
  EXPECT_EQ(
    render_context.current_view.screen_hzb_mip_count, screen_hzb.mip_count);
  EXPECT_EQ(
    render_context.current_view.screen_hzb_closest_texture->GetDescriptor()
      .width,
    screen_hzb.width);
  EXPECT_EQ(
    render_context.current_view.screen_hzb_closest_texture->GetDescriptor()
      .height,
    screen_hzb.height);
  EXPECT_EQ(
    render_context.current_view.screen_hzb_closest_texture->GetDescriptor()
      .mip_levels,
    screen_hzb.mip_count);
  EXPECT_EQ(
    render_context.current_view.screen_hzb_furthest_texture->GetDescriptor()
      .width,
    screen_hzb.width);
  EXPECT_EQ(
    render_context.current_view.screen_hzb_furthest_texture->GetDescriptor()
      .height,
    screen_hzb.height);
  EXPECT_EQ(
    render_context.current_view.screen_hzb_furthest_texture->GetDescriptor()
      .mip_levels,
    screen_hzb.mip_count);
  EXPECT_FALSE(graphics_->dispatch_log_.dispatches.empty());
  EXPECT_TRUE(std::ranges::any_of(
    graphics_->compute_pipeline_log_.binds, [](const auto& bind) -> bool {
      return bind.desc.GetName() == "Vortex.Stage5.ScreenHzbBuild"
        && bind.desc.ComputeShader().source_path
        == "Vortex/Stages/Occlusion/ScreenHzbBuild.hlsl"
        && bind.desc.ComputeShader().entry_point == "VortexScreenHzbBuildCS";
    }));
  // The build writes every mip through its own UAV; nothing copies into the
  // published pyramids.
  EXPECT_TRUE(std::ranges::none_of(
    graphics_->texture_copy_log_.copies, [&](const auto& copy) -> bool {
      return copy.dst
        == render_context.current_view.screen_hzb_closest_texture.get()
        || copy.dst
        == render_context.current_view.screen_hzb_furthest_texture.get();
    }));
}

NOLINT_TEST_F(
  SceneRendererPublicationTest, Stage5HzbConstantsReserveOneRangePerViewInFrame)
{
  const auto config = SceneTexturesConfig {
    .extent = { 128U, 72U },
    .enable_velocity = true,
    .enable_custom_depth = false,
    .gbuffer_count = 4U,
    .msaa_sample_count = 1U,
  };
  auto scene_textures = oxygen::vortex::SceneTextures(*graphics_, config);
  auto screen_hzb = oxygen::vortex::ScreenHzbModule(*renderer_, config);
  auto scene = std::make_shared<Scene>(
    "SceneRendererPublicationTest.Stage5HzbConstants");
  auto framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.Stage5HzbConstants",
      {
        128U,
        72U,
      });

  auto first_view = MakeResolvedView(128.0F, 72.0F);
  auto first_context = MakeSceneRenderContext(scene,
    ViewId {
      31U,
    },
    first_view,
    oxygen::observer_ptr {
      framebuffer.get(),
    });
  first_context.current_view.screen_hzb_request.current_closest = true;
  first_context.current_view.screen_hzb_request.current_furthest = true;
  auto second_view = MakeResolvedView(64.0F, 36.0F);
  auto second_context = MakeSceneRenderContext(scene,
    ViewId {
      32U,
    },
    second_view,
    oxygen::observer_ptr {
      framebuffer.get(),
    });
  second_context.current_view.screen_hzb_request.current_closest = true;
  second_context.current_view.screen_hzb_request.current_furthest = true;

  // Size of the HZB build constants (HzbBuildPassConstants).
  constexpr auto kHzbBuildConstantsBytes = std::size_t { 176U };
  struct Snapshot {
    oxygen::ShaderVisibleIndex slot;
    const std::byte* data;
    std::array<std::byte, kHzbBuildConstantsBytes> bytes;
  };
  std::vector<Snapshot> first_payloads;
  graphics_->buffer_view_log_.events.clear();
  screen_hzb.OnFrameStart();
  screen_hzb.Execute(first_context,
    *graphics_->AcquireCommandRecorder(
      graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test HZB", oxygen::graphics::SubmissionPolicy::kOnScopeExit),
    scene_textures);
  ASSERT_FALSE(graphics_->buffer_view_log_.events.empty());
  for (const auto& event : graphics_->buffer_view_log_.events) {
    ASSERT_EQ(event.stride, kHzbBuildConstantsBytes);
    ASSERT_GE(event.size, kHzbBuildConstantsBytes);
    Snapshot copy {
      .slot = event.slot,
      .data = event.data,
      .bytes = {},
    };
    std::memcpy(copy.bytes.data(), event.data, copy.bytes.size());
    first_payloads.push_back(copy);
  }
  graphics_->buffer_view_log_.events.clear();
  screen_hzb.Execute(second_context,
    *graphics_->AcquireCommandRecorder(
      graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test HZB", oxygen::graphics::SubmissionPolicy::kOnScopeExit),
    scene_textures);
  ASSERT_FALSE(graphics_->buffer_view_log_.events.empty());
  for (const auto& first : first_payloads) {
    EXPECT_EQ(
      std::memcmp(first.data, first.bytes.data(), first.bytes.size()), 0);
    for (const auto& second : graphics_->buffer_view_log_.events) {
      EXPECT_NE(first.slot, second.slot);
    }
  }
  // A repeated setup in the same frame cannot overwrite already queued data.
  screen_hzb.OnFrameStart();
  screen_hzb.Execute(first_context,
    *graphics_->AcquireCommandRecorder(
      graphics_->QueueKeyFor(oxygen::graphics::QueueRole::kGraphics),
      "Test HZB", oxygen::graphics::SubmissionPolicy::kOnScopeExit),
    scene_textures);
  for (const auto& first : first_payloads) {
    EXPECT_EQ(
      std::memcmp(first.data, first.bytes.data(), first.bytes.size()), 0);
  }
}

NOLINT_TEST_F(
  SceneRendererPublicationTest, Stage5SubViewportHzbCarriesViewRectMapping)
{
  auto scene_renderer = SceneRenderer(*renderer_, *graphics_,
    SceneTexturesConfig {
      .extent = { 192U, 108U },
      .enable_velocity = true,
      .enable_custom_depth = false,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    },
    ShadingMode::kDeferred);

  auto frame_context = FrameContext {};
  PrepareFrameContext(frame_context,
    oxygen::frame::SequenceNumber {
      3U,
    },
    oxygen::frame::Slot {
      0U,
    });
  auto scene
    = std::make_shared<Scene>("SceneRendererPublicationTest.Stage5SubViewport");
  frame_context.SetScene(oxygen::observer_ptr<Scene> {
    scene.get(),
  });

  auto framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.Stage5SubViewport",
      {
        192U,
        108U,
      });
  const auto view_id = ViewId {
    21U,
  };
  auto resolved_view = MakeResolvedView(128.0F, 72.0F, 32.0F, 16.0F);
  auto render_context = MakeSceneRenderContext(scene, view_id, resolved_view,
    oxygen::observer_ptr {
      framebuffer.get(),
    });
  render_context.frame_sequence = oxygen::frame::SequenceNumber {
    3U,
  };
  render_context.frame_slot = oxygen::frame::Slot {
    0U,
  };

  scene_renderer.OnFrameStart(frame_context);
  scene_renderer.OnRender(render_context);

  const auto& screen_hzb = scene_renderer.GetPublishedScreenHzbBindings();
  EXPECT_TRUE(render_context.current_view.screen_hzb_available);
  EXPECT_EQ(screen_hzb.width, 64U);
  EXPECT_EQ(screen_hzb.height, 64U);
  EXPECT_EQ(screen_hzb.mip_count, 6U);
  EXPECT_TRUE(
    (screen_hzb.flags & oxygen::vortex::kScreenHzbFrameBindingsFlagAvailable)
    != 0U);
  EXPECT_TRUE(
    (screen_hzb.flags & oxygen::vortex::kScreenHzbFrameBindingsFlagClosestValid)
    != 0U);
  EXPECT_TRUE((screen_hzb.flags
                & oxygen::vortex::kScreenHzbFrameBindingsFlagFurthestValid)
    != 0U);
  EXPECT_FLOAT_EQ(screen_hzb.hzb_size_x, 64.0F);
  EXPECT_FLOAT_EQ(screen_hzb.hzb_size_y, 64.0F);
  EXPECT_FLOAT_EQ(screen_hzb.hzb_view_size_x, 128.0F);
  EXPECT_FLOAT_EQ(screen_hzb.hzb_view_size_y, 72.0F);
  EXPECT_EQ(screen_hzb.hzb_view_rect_min_x, 0);
  EXPECT_EQ(screen_hzb.hzb_view_rect_min_y, 0);
  EXPECT_EQ(screen_hzb.hzb_view_rect_width, 128);
  EXPECT_EQ(screen_hzb.hzb_view_rect_height, 72);
  EXPECT_FLOAT_EQ(screen_hzb.viewport_uv_to_hzb_buffer_uv_x, 1.0F);
  EXPECT_FLOAT_EQ(screen_hzb.viewport_uv_to_hzb_buffer_uv_y, 72.0F / 128.0F);
  EXPECT_FLOAT_EQ(screen_hzb.hzb_uv_factor_x, 1.0F);
  EXPECT_FLOAT_EQ(screen_hzb.hzb_uv_factor_y, 72.0F / 128.0F);
  EXPECT_FLOAT_EQ(screen_hzb.hzb_uv_inv_factor_x, 1.0F);
  EXPECT_FLOAT_EQ(screen_hzb.hzb_uv_inv_factor_y, 16.0F / 9.0F);
  EXPECT_NEAR(screen_hzb.hzb_uv_to_screen_uv_scale_x, 2.0F / 3.0F, 1.0e-6F);
  EXPECT_NEAR(screen_hzb.hzb_uv_to_screen_uv_scale_y, 32.0F / 27.0F, 1.0e-6F);
  EXPECT_NEAR(screen_hzb.hzb_uv_to_screen_uv_bias_x, 1.0F / 6.0F, 1.0e-6F);
  EXPECT_NEAR(screen_hzb.hzb_uv_to_screen_uv_bias_y, 4.0F / 27.0F, 1.0e-6F);
  EXPECT_FLOAT_EQ(screen_hzb.hzb_base_texel_size_x, 1.0F / 64.0F);
  EXPECT_FLOAT_EQ(screen_hzb.hzb_base_texel_size_y, 1.0F / 64.0F);
  EXPECT_FLOAT_EQ(screen_hzb.sample_pixel_to_hzb_uv_x, 1.0F / 128.0F);
  EXPECT_FLOAT_EQ(screen_hzb.sample_pixel_to_hzb_uv_y, 1.0F / 128.0F);
  EXPECT_FLOAT_EQ(screen_hzb.screen_pos_to_hzb_uv_scale_x, 0.0F);
  EXPECT_FLOAT_EQ(screen_hzb.screen_pos_to_hzb_uv_scale_y, 0.0F);
  EXPECT_FLOAT_EQ(screen_hzb.screen_pos_to_hzb_uv_bias_x, 0.0F);
  EXPECT_FLOAT_EQ(screen_hzb.screen_pos_to_hzb_uv_bias_y, 0.0F);
}

NOLINT_TEST_F(
  SceneRendererPublicationTest, Stage5BuildsFromValidIncompleteDepthProducts)
{
  auto scene_renderer = SceneRenderer(*renderer_, *graphics_,
    SceneTexturesConfig {
      .extent = { 64U, 64U },
      .enable_velocity = true,
      .enable_custom_depth = false,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    },
    ShadingMode::kDeferred);

  auto frame_context = FrameContext {};
  PrepareFrameContext(frame_context,
    oxygen::frame::SequenceNumber {
      4U,
    },
    oxygen::frame::Slot {
      0U,
    });

  auto framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.Stage5IncompleteDepth");
  const auto view_id = ViewId {
    22U,
  };
  auto resolved_view = MakeResolvedView(64.0F, 64.0F);
  auto render_context
    = MakeSceneRenderContext(std::shared_ptr<Scene> {}, view_id, resolved_view,
      oxygen::observer_ptr {
        framebuffer.get(),
      });
  render_context.frame_sequence = oxygen::frame::SequenceNumber {
    4U,
  };
  render_context.frame_slot = oxygen::frame::Slot {
    0U,
  };

  scene_renderer.OnFrameStart(frame_context);
  scene_renderer.OnRender(render_context);

  const auto& screen_hzb = scene_renderer.GetPublishedScreenHzbBindings();
  EXPECT_EQ(render_context.current_view.depth_prepass_completeness,
    oxygen::vortex::DepthPrePassCompleteness::kIncomplete);
  EXPECT_TRUE(render_context.current_view.scene_depth_product_valid);
  EXPECT_TRUE(render_context.current_view.CanBuildScreenHzb());
  EXPECT_TRUE(render_context.current_view.screen_hzb_available);
  EXPECT_TRUE(screen_hzb.furthest_srv.IsValid());
  EXPECT_TRUE(
    (screen_hzb.flags & oxygen::vortex::kScreenHzbFrameBindingsFlagAvailable)
    != 0U);
}

NOLINT_TEST_F(SceneRendererPublicationTest,
  Stage5PreviousFrameHzbIsPublishedAfterTheSecondFrame)
{
  auto scene_renderer = SceneRenderer(*renderer_, *graphics_,
    SceneTexturesConfig {
      .extent = { 96U, 54U },
      .enable_velocity = true,
      .enable_custom_depth = false,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    },
    ShadingMode::kDeferred);

  auto frame_context = FrameContext {};
  auto scene = std::make_shared<Scene>(
    "SceneRendererPublicationTest.Stage5PreviousFrame");
  frame_context.SetScene(oxygen::observer_ptr<Scene> {
    scene.get(),
  });
  auto framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.Stage5PreviousFrame",
      {
        96U,
        54U,
      });
  const auto view_id = ViewId {
    23U,
  };
  auto resolved_view = MakeResolvedView(96.0F, 54.0F);
  auto render_context = MakeSceneRenderContext(scene, view_id, resolved_view,
    oxygen::observer_ptr {
      framebuffer.get(),
    });

  render_context.current_view.view_state_handle
    = CompositionView::ViewStateHandle {
        23U,
      };
  render_context.frame_views.front().view_state_handle
    = CompositionView::ViewStateHandle {
        23U,
      };

  PrepareFrameContext(frame_context,
    oxygen::frame::SequenceNumber {
      5U,
    },
    oxygen::frame::Slot {
      0U,
    });
  render_context.frame_sequence = oxygen::frame::SequenceNumber {
    5U,
  };
  render_context.frame_slot = oxygen::frame::Slot {
    0U,
  };
  scene_renderer.OnFrameStart(frame_context);
  scene_renderer.OnRender(render_context);

  const auto* first_current
    = render_context.current_view.screen_hzb_furthest_texture.get();
  ASSERT_NE(first_current, nullptr);
  EXPECT_FALSE(render_context.current_view.screen_hzb_has_previous);
  EXPECT_EQ(
    render_context.current_view.screen_hzb_previous_furthest_texture.get(),
    nullptr);

  PrepareFrameContext(frame_context,
    oxygen::frame::SequenceNumber {
      6U,
    },
    oxygen::frame::Slot {
      1U,
    });
  render_context.frame_sequence = oxygen::frame::SequenceNumber {
    6U,
  };
  render_context.frame_slot = oxygen::frame::Slot {
    1U,
  };
  scene_renderer.OnFrameStart(frame_context);
  scene_renderer.OnRender(render_context);

  ASSERT_NE(
    render_context.current_view.screen_hzb_furthest_texture.get(), nullptr);
  EXPECT_TRUE(render_context.current_view.screen_hzb_available);
  EXPECT_TRUE(render_context.current_view.screen_hzb_has_previous);
  EXPECT_NE(
    render_context.current_view.screen_hzb_previous_furthest_texture.get(),
    nullptr);
  EXPECT_TRUE(
    render_context.current_view.screen_hzb_previous_furthest_srv.IsValid());
  EXPECT_NE(render_context.current_view.screen_hzb_furthest_texture.get(),
    first_current);
  EXPECT_EQ(
    render_context.current_view.screen_hzb_previous_furthest_texture.get(),
    first_current);
}

NOLINT_TEST_F(
  SceneRendererPublicationTest, Stage15RunsThroughEnvironmentLightingService)
{
  auto scene_renderer = SceneRenderer(*renderer_, *graphics_,
    SceneTexturesConfig {
      .extent = { 96U, 54U },
      .enable_velocity = true,
      .enable_custom_depth = false,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    },
    ShadingMode::kDeferred);

  auto frame_context = FrameContext {};
  PrepareFrameContext(frame_context,
    oxygen::frame::SequenceNumber {
      1U,
    },
    oxygen::frame::Slot {
      0U,
    });
  auto scene = std::make_shared<Scene>(
    "SceneRendererPublicationTest.Stage15Environment");
  frame_context.SetScene(oxygen::observer_ptr<Scene> {
    scene.get(),
  });
  scene->SetEnvironment(std::make_unique<oxygen::scene::SceneEnvironment>());
  auto* environment = scene->GetEnvironment().get();
  ASSERT_NE(environment, nullptr);
  auto& atmosphere
    = environment->AddSystem<oxygen::scene::environment::SkyAtmosphere>();
  atmosphere.SetEnabled(true);
  auto& fog = environment->AddSystem<oxygen::scene::environment::Fog>();
  fog.SetEnabled(true);
  scene->Update();

  auto framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.Stage15Environment",
      {
        96U,
        54U,
      });
  const auto view_id = frame_context.RegisterView(MakeView(
    oxygen::observer_ptr {
      framebuffer.get(),
    },
    96.0F, 54.0F, true));
  auto resolved_view = MakeResolvedView(96.0F, 54.0F);
  auto render_context = MakeSceneRenderContext(scene, view_id, resolved_view,
    oxygen::observer_ptr {
      framebuffer.get(),
    });
  auto composition_view = CompositionView {};
  composition_view.id = view_id;
  composition_view.with_atmosphere = true;
  composition_view.with_height_fog = true;
  render_context.frame_views.front().composition_view
    = oxygen::observer_ptr<const CompositionView> {
        &composition_view,
      };
  render_context.current_view.composition_view
    = oxygen::observer_ptr<const CompositionView> {
        &composition_view,
      };
  render_context.current_view.with_atmosphere
    = composition_view.with_atmosphere;
  render_context.current_view.with_height_fog
    = composition_view.with_height_fog;
  render_context.current_view.with_local_fog = composition_view.with_local_fog;

  scene_renderer.OnFrameStart(frame_context);
  graphics_->draw_log_.draws.clear();
  graphics_->graphics_pipeline_log_.binds.clear();
  scene_renderer.OnRender(render_context);

  EXPECT_NE(
    scene_renderer.GetPublishedViewFrameBindings().environment_frame_slot,
    oxygen::kInvalidShaderVisibleIndex);
  const auto& environment_state
    = scene_renderer.GetLastEnvironmentLightingState();
  EXPECT_TRUE(environment_state.owned_by_environment_service);
  EXPECT_TRUE(environment_state.atmosphere_requested);
  EXPECT_TRUE(environment_state.atmosphere_executed);
  EXPECT_EQ(environment_state.sky_draw_count, 1U);
  EXPECT_EQ(environment_state.atmosphere_draw_count, 1U);
  EXPECT_EQ(environment_state.fog_draw_count, 1U);
  EXPECT_EQ(environment_state.total_draw_count, 3U);
  EXPECT_TRUE(environment_state.published_bindings);
  EXPECT_EQ(environment_state.published_environment_frame_slot,
    scene_renderer.GetPublishedViewFrameBindings().environment_frame_slot);
  EXPECT_GE(
    graphics_->draw_log_.draws.size(), environment_state.total_draw_count);
  EXPECT_EQ(environment_state.indirect_draw_count, 0U);

  const auto has_pipeline
    = [this](const std::string_view pipeline_name,
        const std::string_view source_path, const std::string_view entry_point,
        const bool expect_alpha_blend) -> bool {
    for (const auto& bind : graphics_->graphics_pipeline_log_.binds) {
      const auto& pixel_shader = bind.desc.PixelShader();
      if (pixel_shader.has_value() && bind.desc.GetName() == pipeline_name
        && pixel_shader->source_path == source_path
        && pixel_shader->entry_point == entry_point) {
        const auto& blend_state = bind.desc.BlendState();
        if (!expect_alpha_blend) {
          return blend_state.empty()
            || std::ranges::all_of(blend_state,
              [](const auto& target) -> auto { return !target.blend_enable; });
        }
        const auto expected_src_blend = oxygen::graphics::BlendFactor::kOne;
        // Both fog and AP export opacity with premultiplied RGB.
        // Both passes therefore retain destination * (1 - output alpha).
        return !blend_state.empty()
          && std::ranges::all_of(blend_state, [&](const auto& target) -> auto {
               return target.blend_enable
                 && target.src_blend == expected_src_blend
                 && target.dest_blend
                 == oxygen::graphics::BlendFactor::kInvSrcAlpha;
             });
      }
    }
    return false;
  };

  EXPECT_TRUE(has_pipeline("Vortex.Environment.Sky",
    "Vortex/Services/Environment/Sky.hlsl", "VortexSkyPassPS", true));
  EXPECT_TRUE(has_pipeline("Vortex.Environment.Atmosphere",
    "Vortex/Services/Environment/AtmosphereCompose.hlsl",
    "VortexAtmosphereComposePS", true));
  EXPECT_TRUE(has_pipeline("Vortex.Environment.Fog",
    "Vortex/Services/Environment/Fog.hlsl", "VortexFogPassPS", true));
}

NOLINT_TEST_F(SceneRendererPublicationTest,
  Stage14EnvironmentStateIsVisibleThroughSceneRendererBoundary)
{
  auto scene_renderer = SceneRenderer(*renderer_, *graphics_,
    SceneTexturesConfig {
      .extent = { 96U, 54U },
      .enable_velocity = true,
      .enable_custom_depth = false,
      .gbuffer_count = 4U,
      .msaa_sample_count = 1U,
    },
    ShadingMode::kDeferred);

  auto frame_context = FrameContext {};
  PrepareFrameContext(frame_context,
    oxygen::frame::SequenceNumber {
      2U,
    },
    oxygen::frame::Slot {
      0U,
    });
  auto scene = std::make_shared<Scene>(
    "SceneRendererPublicationTest.Stage14Environment");
  AddEnvironmentWithLocalFog(*scene);
  frame_context.SetScene(oxygen::observer_ptr<Scene> {
    scene.get(),
  });

  auto framebuffer
    = MakeFramebuffer("SceneRendererPublicationTest.Stage14Environment",
      {
        96U,
        54U,
      });
  const auto view_id = frame_context.RegisterView(MakeView(
    oxygen::observer_ptr {
      framebuffer.get(),
    },
    96.0F, 54.0F, true));
  auto resolved_view = MakeResolvedView(96.0F, 54.0F);
  auto render_context = MakeSceneRenderContext(scene, view_id, resolved_view,
    oxygen::observer_ptr {
      framebuffer.get(),
    });
  render_context.frame_sequence = frame_context.GetFrameSequenceNumber();
  render_context.frame_slot = frame_context.GetFrameSlot();
  auto composition_view = CompositionView {};
  composition_view.id = view_id;
  composition_view.with_atmosphere = true;
  composition_view.with_height_fog = true;
  composition_view.with_local_fog = true;
  render_context.frame_views.front().composition_view
    = oxygen::observer_ptr<const CompositionView> {
        &composition_view,
      };
  render_context.current_view.composition_view
    = oxygen::observer_ptr<const CompositionView> {
        &composition_view,
      };
  render_context.current_view.with_atmosphere = true;
  render_context.current_view.with_height_fog = true;
  render_context.current_view.with_local_fog = true;

  scene_renderer.OnFrameStart(frame_context);
  graphics_->dispatch_log_.dispatches.clear();
  scene_renderer.OnRender(render_context);

  const auto& environment_state
    = scene_renderer.GetLastEnvironmentLightingState();
  EXPECT_TRUE(environment_state.owned_by_environment_service);
  EXPECT_TRUE(environment_state.published_bindings);
  EXPECT_TRUE(environment_state.stage14_requested);
  EXPECT_TRUE(environment_state.stage14_local_fog_requested);
  EXPECT_TRUE(environment_state.stage14_local_fog_executed);
  EXPECT_TRUE(environment_state.stage14_local_fog_hzb_consumed);
  EXPECT_FALSE(environment_state.stage14_local_fog_hzb_unavailable);
  EXPECT_TRUE(environment_state.stage14_local_fog_buffer_ready);
  EXPECT_FALSE(environment_state.stage14_local_fog_skipped);
  EXPECT_EQ(environment_state.stage14_local_fog_instance_count, 1U);
  EXPECT_GE(environment_state.stage14_local_fog_dispatch_count_x, 1U);
  EXPECT_GE(environment_state.stage14_local_fog_dispatch_count_y, 1U);
  EXPECT_EQ(environment_state.stage14_local_fog_dispatch_count_z, 1U);
  EXPECT_TRUE(render_context.current_view.screen_hzb_available);
  EXPECT_NE(
    scene_renderer.GetPublishedViewFrameBindings().environment_frame_slot,
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_GE(graphics_->dispatch_log_.dispatches.size(), 1U);
}

} // namespace
