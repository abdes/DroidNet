//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "MultiView/Panes.h"
#include "MultiView/Story.h"

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/Renderer.h>

namespace oxygen {
class AsyncEngine;
class Graphics;
} // namespace oxygen

namespace oxygen::engine {
class FrameContext;
} // namespace oxygen::engine

namespace oxygen::examples::multiview {

//! What a scenario needs of the example that runs it.
struct ScenarioServices {
  std::shared_ptr<AsyncEngine> engine;
  std::weak_ptr<Graphics> gfx;
  //! A name always has the same id.
  std::function<ViewId(std::string_view)> view_id;

  //! The renderer must have been registered.
  [[nodiscard]] auto GetRenderer() const -> vortex::Renderer&;
};

//! A view, and what the person in front of it should know.
struct TitledView {
  vortex::CompositionView view;
  std::string title;
};

//! Something that a person can try, to see whether it is right.
struct Experiment {
  std::string_view what_to_do;
  std::string_view what_is_right;
};

//! Something that several views show together.
/*!
 It has all of it: the scene, the cameras, the views, what happens, and what is
 written over it. The example only runs it.

 Its constructor builds the scene. The scene is shown from the next frame on,
 and ends with the scenario.
*/
class Scenario {
public:
  virtual ~Scenario() = default;

  OXYGEN_MAKE_NON_COPYABLE(Scenario)
  OXYGEN_MAKE_NON_MOVABLE(Scenario)

  //! The one that a person moves with the camera controls. The view that it
  //! draws is the main view.
  [[nodiscard]] virtual auto MainCamera() const -> scene::SceneNode = 0;

  //! The views of this frame.
  /*!
   \param area What the user interface leaves of the window.
  */
  [[nodiscard]] virtual auto MakeViews(const ViewPort& area) const
    -> std::vector<TitledView> = 0;

  //! None when nothing happens step by step.
  [[nodiscard]] virtual auto GetStory() -> observer_ptr<Story>
  {
    return nullptr;
  }
  //! What happens once when a step begins. What lasts is in `MakeViews`.
  virtual auto BeginStep(std::size_t /*index*/) -> void { }

  //! Moves what always moves.
  virtual auto Animate(Seconds /*step*/) -> void { }

  //! Writes more than the titles of the views.
  virtual auto DrawLabels(const ViewPort& /*area*/) const -> void { }

  //! Whether a view that is not drawn now remembers its brightness.
  [[nodiscard]] virtual auto KeepsHistoryOf(ViewId /*view*/) const -> bool
  {
    return false;
  }

  //! Draws images that no view shows, before the views.
  virtual auto DrawImages(engine::FrameContext& /*context*/) -> void { }
  //! Where such images are in the window.
  [[nodiscard]] virtual auto PlaceImages(const ViewPort& /*area*/) const
    -> std::vector<vortex::Renderer::RuntimeTextureCompositionLayer>
  {
    return {};
  }

protected:
  explicit Scenario(ScenarioServices services);

  [[nodiscard]] auto Services() const -> const ScenarioServices&
  {
    return services_;
  }

private:
  ScenarioServices services_;
};

//! What a view remembers from frame to frame. It lasts as long as the view.
[[nodiscard]] auto HistoryOf(ViewId view)
  -> vortex::CompositionView::ViewStateHandle;

} // namespace oxygen::examples::multiview
