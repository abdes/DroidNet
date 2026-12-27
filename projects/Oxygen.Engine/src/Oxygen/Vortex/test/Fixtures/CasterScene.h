//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

#include <glm/vec4.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/Shadows/ShadowService.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Types/ChangedShapes.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/test/Fixtures/TestLights.h>

namespace oxygen::vortex::testing {

//! Shapes that cast shadows, as scene preparation tells of them.
/*!
 A test moves them by hand. What it did since the last `Prepare` is what changed
 in the frame.
*/
class CasterScene {
public:
  CasterScene() = default;

  auto Add(const glm::vec4& sphere) -> ShapeIndex
  {
    const auto shape
      = ShapeIndex { static_cast<std::uint32_t>(shapes_.size()) };
    shapes_.push_back({ .sphere = sphere, .casts_shadow = true });
    changed_.Add({
      .index = shape,
      .caster_now = sceneprep::CasterOf(shapes_.back()),
    });
    return shape;
  }
  auto MoveTo(const ShapeIndex shape, const glm::vec4& sphere) -> void
  {
    auto& kept = shapes_.at(shape.get());
    const auto before = sceneprep::CasterOf(kept);
    kept.has_moved = kept.has_moved || kept.sphere != sphere;
    kept.sphere = sphere;
    changed_.Add({
      .index = shape,
      .caster_before = before,
      .caster_now = sceneprep::CasterOf(kept),
    });
  }
  auto Remove(const ShapeIndex shape) -> void
  {
    changed_.Add({
      .index = shape,
      .caster_before = sceneprep::CasterOf(shapes_.at(shape.get())),
    });
    shapes_.at(shape.get()) = {};
  }
  //! It looks different, at the same place.
  auto Repaint(const ShapeIndex shape) -> void
  {
    MoveTo(shape, shapes_.at(shape.get()).sphere);
  }
  //! All other shapes are shown at LOD 0.
  auto ShowLod(
    const ViewId view, const ShapeIndex shape, const std::uint8_t lod) -> void
  {
    auto& lods = lods_[view];
    lods.resize(shapes_.size());
    lods.at(shape.get()) = lod;
  }

  //! A frame goes by in which nobody asks for shadows.
  auto SkipFrame() -> void { static_cast<void>(changed_.StartAnew()); }

  //! What the shadows of these views depend on now.
  /*!
   \return It points into this scene and into `lights`.
  */
  auto MakeInputs(
    TestLights& lights, const std::span<const PreparedViewShadowInput> views)
    -> SceneLocalShadowInputs
  {
    lights.scene_generation = scene_->GetLifetimeId().get();
    views_.clear();
    for (const auto& view : views) {
      auto& lods = lods_[view.view_id];
      lods.resize(shapes_.size());
      views_.push_back({
        .view_id = view.view_id,
        .camera = view.resolved_view,
        .lods = lods,
      });
    }
    return {
      .scene = observer_ptr<const scene::Scene> { scene_.get() },
      .lights = lights.Local(),
      .shapes = shapes_,
      .changed_shapes = observer_ptr<const ChangedShapes> { &changed_ },
      .views = views_,
    };
  }

  //! Prepares the shadows of these views, with these lights.
  auto Prepare(ShadowService& service, TestLights& lights,
    const std::span<const PreparedViewShadowInput> views) -> void
  {
    service.PrepareLocalShadows(MakeInputs(lights, views));
    SkipFrame();
  }

  //! Prepares the shadows of the views, and draws them.
  auto Render(ShadowService& service, TestLights& lights,
    const std::span<const PreparedViewShadowInput> views) -> void
  {
    Prepare(service, lights, views);
    service.RenderShadowDepths({
      .frame_light_set = &lights,
      .local_lights = lights.Local(),
      .active_views = views,
    });
  }

  [[nodiscard]] auto Shapes() const -> std::span<const sceneprep::ShapeOnCpu>
  {
    return shapes_;
  }
  [[nodiscard]] auto LodOf(const ViewId view, const ShapeIndex shape) const
    -> std::uint8_t
  {
    return lods_.at(view).at(shape.get());
  }
  [[nodiscard]] auto Get() const -> const std::shared_ptr<scene::Scene>&
  {
    return scene_;
  }

  //! The scene ends, and nobody is told.
  auto End() -> void { scene_.reset(); }

private:
  std::shared_ptr<scene::Scene> scene_
    = std::make_shared<scene::Scene>("Casters");
  std::vector<sceneprep::ShapeOnCpu> shapes_;
  ChangedShapes changed_;
  std::unordered_map<ViewId, std::vector<std::uint8_t>> lods_;
  std::vector<SceneLocalShadowView> views_;
};

} // namespace oxygen::vortex::testing
