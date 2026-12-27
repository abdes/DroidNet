//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "MultiView/Cameras.h"
#include "MultiView/Exposures.h"
#include "MultiView/Panes.h"
#include "MultiView/SampleScene.h"
#include "MultiView/Scenario.h"
#include "MultiView/Scenarios/Offscreen.h"
#include "MultiView/Story.h"
#include "MultiView/Weather.h"

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Time/SimulationClock.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Graphics/Common/DeferredObjectRelease.h>
#include <Oxygen/Graphics/Common/Framebuffer.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/Color.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/Renderer.h>

namespace oxygen::examples::multiview {

Offscreen::Offscreen(ScenarioServices services, scene::Scene& scene)
  : Scenario(std::move(services))
  , shapes_(scene)
  , camera_(AddCamera(scene, "Window",
      { .from = { 4.0F, -7.0F, 1.7F }, .at = SampleScene::kMiddle }))
  , images_ {
    Image {
      .name = "Offscreen.Deferred",
      .title = "Deferred",
      .view_id = ViewId { 0x0FF5'0001U },
      .size = { .width = 512U, .height = 288U },
      .pipeline = vortex::Renderer::OffscreenPipelineInput::Deferred(),
      .camera = AddCamera(scene, "Deferred",
        { .from = { -3.2F, 2.2F, 4.8F }, .at = SampleScene::kMiddle }),
      .target = {},
    },
    Image {
      .name = "Offscreen.Forward",
      .title = "Forward",
      .view_id = ViewId { 0x0FF5'0002U },
      .size = { .width = 256U, .height = 256U },
      .pipeline = vortex::Renderer::OffscreenPipelineInput::Forward(),
      .camera = AddCamera(scene, "Forward",
        { .from = { 5.0F, 4.0F, 4.0F }, .at = SampleScene::kMiddle }),
      .target = {},
    },
  }
{
  shapes_.GetWeather().AddSuns();
}

//! The renderer keeps what the images remember until it is told. The frames
//! that the GPU still draws read the images themselves.
Offscreen::~Offscreen()
{
  if (const auto gfx = Services().gfx.lock()) {
    for (auto& image : images_) {
      graphics::DeferredObjectRelease(
        image.target, gfx->GetDeferredReclaimer());
    }
  }
  const auto renderer = Services().engine->GetModule<vortex::Renderer>();
  if (!renderer) {
    return;
  }
  for (const auto& image : images_) {
    if (!renderer->get().ReleaseOffscreenViewState(
          image.view_id, HistoryOf(image.view_id))) {
      LOG_F(WARNING, "{} could not release its state", image.name);
    }
  }
}

auto Offscreen::MakeViews(const ViewPort& area) const -> std::vector<TitledView>
{
  auto view = vortex::CompositionView::ForScene(
    Services().view_id("Offscreen.Window"), MakeView(area), camera_);
  view.name = "Offscreen.Window";
  view.with_atmosphere = true;
  view.render_settings.exposure = DaylightExposure();
  auto views = std::vector<TitledView> {};
  views.push_back({ .view = std::move(view), .title = "" });
  return views;
}

auto Offscreen::MakeTarget(Image& image) const -> void
{
  const auto gfx = Services().gfx.lock();
  CHECK_NOTNULL_F(gfx);
  auto desc = graphics::TextureDesc {};
  desc.width = image.size.width;
  desc.height = image.size.height;
  desc.format = Format::kRGBA8UNorm;
  desc.texture_type = TextureType::kTexture2D;
  desc.is_render_target = true;
  desc.is_shader_resource = true;
  desc.initial_state = graphics::ResourceStates::kCommon;
  desc.use_clear_value = true;
  desc.clear_value = graphics::Color { 0.02F, 0.02F, 0.025F, 1.0F };
  desc.debug_name = std::string { image.name };
  auto framebuffer = graphics::FramebufferDesc {};
  framebuffer.AddColorAttachment({ .texture = gfx->CreateTexture(desc) });
  image.target = gfx->CreateFramebuffer(framebuffer);
}

auto Offscreen::DrawImages(engine::FrameContext& context) -> void
{
  for (auto& image : images_) {
    if (image.target == nullptr) {
      MakeTarget(image);
    }
    Draw(image, context);
  }
}

auto Offscreen::Draw(const Image& image, engine::FrameContext& context) const
  -> void
{
  using vortex::Renderer;
  const auto scene = context.GetScene();
  const auto step = Seconds { context.GetGameDeltaTime().get() }.count();
  const auto place = MakeView(AreaOf(image.size));

  auto facade = Services().GetRenderer().ForOffscreenScene();
  facade.SetFrameSession({
    .frame_slot = context.GetFrameSlot(),
    .frame_sequence = context.GetFrameSequenceNumber(),
    .delta_time_seconds
    = std::max(step, time::SimulationClock::kMinDeltaTimeSeconds),
    .scene = scene,
  });
  facade.SetSceneSource(Renderer::SceneSourceInput { .scene = scene });
  facade.SetViewIntent(Renderer::OffscreenSceneViewInput::FromCamera(
    std::string { image.name }, image.view_id, place, image.camera)
      .SetViewStateHandle(HistoryOf(image.view_id))
      .SetWithAtmosphere(true)
      .SetExposureOverride(DaylightExposure()));
  facade.SetOutputTarget({
    .framebuffer = observer_ptr<graphics::Framebuffer> { image.target.get() },
  });
  facade.SetPipeline(image.pipeline);

  for (const auto& issue : facade.Validate().issues) {
    LOG_F(WARNING, "{}: {}: {}", image.name, issue.code, issue.message);
  }
  auto session = facade.Finalize();
  if (!session.has_value() || !session->ExecuteInsideFrame(context)) {
    LOG_F(WARNING, "{} was not drawn", image.name);
  }
}

//! In a row at the lower edge.
auto Offscreen::PlaceOf(const std::size_t image, const ViewPort& area) const
  -> ViewPort
{
  constexpr auto kMargin = 28.0F;
  auto left = area.top_left_x + kMargin;
  for (auto i = std::size_t { 0U }; i < image; ++i) {
    left += static_cast<float>(images_.at(i).size.width) + kMargin;
  }
  auto place = AreaOf(images_.at(image).size);
  place.top_left_x = left;
  place.top_left_y = std::max(
    area.top_left_y, area.top_left_y + area.height - place.height - kMargin);
  return place;
}

auto Offscreen::PlaceImages(const ViewPort& area) const
  -> std::vector<vortex::Renderer::RuntimeTextureCompositionLayer>
{
  auto layers
    = std::vector<vortex::Renderer::RuntimeTextureCompositionLayer> {};
  for (auto i = std::size_t { 0U }; i < images_.size(); ++i) {
    const auto& image = images_.at(i);
    if (image.target == nullptr) {
      continue;
    }
    layers.push_back({
      .source_texture
      = image.target->GetDescriptor().color_attachments.front().texture,
      .viewport = PlaceOf(i, area),
      .debug_name = std::string { image.name },
    });
  }
  return layers;
}

auto Offscreen::DrawLabels(const ViewPort& area) const -> void
{
  for (auto i = std::size_t { 0U }; i < images_.size(); ++i) {
    DrawFrame(PlaceOf(i, area), images_.at(i).title);
  }
}

} // namespace oxygen::examples::multiview
