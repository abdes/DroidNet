//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "MultiView/Cameras.h"
#include "MultiView/Exposures.h"
#include "MultiView/Panes.h"
#include "MultiView/SampleScene.h"
#include "MultiView/Scenario.h"
#include "MultiView/Scenarios/ViewModes.h"

#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/ShaderDebugMode.h>

namespace oxygen::examples::multiview {

ViewModes::ViewModes(ScenarioServices services, scene::Scene& scene)
  : Scenario(std::move(services))
  , shapes_(scene)
  , camera_(AddCamera(scene, "Camera",
      { .from = { 4.0F, -7.0F, 1.7F }, .at = SampleScene::kMiddle }))
{
}

auto ViewModes::MakeViews(const ViewPort& area) const -> std::vector<TitledView>
{
  using vortex::CompositionView;
  using Feature = CompositionView::ViewFeatureMask;
  const auto panes = PaneGrid { area, { .columns = 2U, .rows = 2U } };
  auto views = std::vector<TitledView> {};
  const auto add
    = [&](const std::string_view name, std::string title) -> CompositionView& {
    auto view = CompositionView::ForScene(
      Services().view_id(name), MakeView(panes.At(views.size())), camera_);
    view.name = name;
    view.render_settings.exposure = DaylightExposure();
    return views
      .emplace_back(
        TitledView { .view = std::move(view), .title = std::move(title) })
      .view;
  };

  add("ViewModes.Lit", "Lit").with_atmosphere = true;

  auto& wires = add("ViewModes.Wires", "Wires");
  wires.force_wireframe = true;
  wires.feature_mask.bits = CompositionView::ViewFeatureBits {
    Feature::kSceneLighting | Feature::kDiagnostics,
  };

  add("ViewModes.Normals", "Normals in the world")
    .render_settings.shader_debug_mode = vortex::ShaderDebugMode::kWorldNormals;

  auto& shadows
    = add("ViewModes.SunShadows", "Shadow of the sun: white is lit");
  shadows.render_settings.shader_debug_mode
    = vortex::ShaderDebugMode::kDirectionalShadowMask;
  shadows.feature_mask.bits = CompositionView::ViewFeatureBits {
    Feature::kSceneLighting | Feature::kShadows | Feature::kDiagnostics,
  };
  return views;
}

} // namespace oxygen::examples::multiview
