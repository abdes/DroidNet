//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "MultiView/Cameras.h"
#include "MultiView/Exposures.h"
#include "MultiView/Panes.h"
#include "MultiView/SampleScene.h"
#include "MultiView/Scenario.h"
#include "MultiView/Scenarios/ViewFeatures.h"

#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/ViewFeatureProfile.h>

namespace oxygen::examples::multiview {

ViewFeatures::ViewFeatures(ScenarioServices services, scene::Scene& scene)
  : Scenario(std::move(services))
  , shapes_(scene)
  , camera_(AddCamera(scene, "Camera",
      { .from = { 4.0F, -7.0F, 1.7F }, .at = SampleScene::kMiddle }))
{
  shapes_.GetWeather().Set({ .height_fog = true, .volumetric_fog = true });
}

auto ViewFeatures::MakeViews(const ViewPort& area) const
  -> std::vector<TitledView>
{
  using vortex::CompositionView;
  using Profile = CompositionView::ViewFeatureProfile;
  struct Variant {
    std::string_view name;
    std::string_view title;
    Profile profile { Profile::kDefault };
  };
  constexpr auto kVariants = std::array {
    Variant { .name = "ViewFeatures.All", .title = "Everything" },
    Variant {
      .name = "ViewFeatures.NoEnvironment",
      .title = "No environment: no sky and no fog",
      .profile = Profile::kNoEnvironment,
    },
    Variant {
      .name = "ViewFeatures.NoShadows",
      .title = "No shadows",
      .profile = Profile::kNoShadowing,
    },
    Variant {
      .name = "ViewFeatures.NoVolumetrics",
      .title = "No volumetric fog",
      .profile = Profile::kNoVolumetrics,
    },
    Variant {
      .name = "ViewFeatures.DepthOnly",
      .title = "Only depth: black is right",
      .profile = Profile::kDepthOnly,
    },
    Variant {
      .name = "ViewFeatures.ShadowOnly",
      .title = "Only shadow maps: black is right",
      .profile = Profile::kShadowOnly,
    },
    Variant {
      .name = "ViewFeatures.DiagnosticsOnly",
      .title = "Only diagnostics: black is right",
      .profile = Profile::kDiagnosticsOnly,
    },
  };

  const auto panes = PaneGrid { area, { .columns = 4U, .rows = 2U } };
  auto views = std::vector<TitledView> {};
  for (const auto& variant : kVariants) {
    auto view = CompositionView::ForScene(Services().view_id(variant.name),
      MakeView(panes.At(views.size())), camera_);
    view.name = variant.name;
    view.feature_profile = variant.profile;
    view.feature_mask
      = vortex::ResolveViewFeatureProfileSpec(variant.profile).feature_mask;
    shapes_.GetWeather().DrawIn(view);
    view.render_settings.exposure = DaylightExposure();
    views.push_back({
      .view = std::move(view),
      .title = std::string { variant.title },
    });
  }
  return views;
}

} // namespace oxygen::examples::multiview
