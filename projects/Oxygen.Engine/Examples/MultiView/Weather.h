//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <glm/ext/vector_float3.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Vortex/CompositionView.h>

namespace oxygen {
class AsyncEngine;
} // namespace oxygen

namespace oxygen::examples::multiview {

//! What is in the air. Each kind is drawn by another part of the renderer.
struct Air {
  bool thick_haze { false }; //!< Of the atmosphere, eight times as much.
  bool height_fog { false };
  bool volumetric_fog { false };
  bool local_fog { false }; //!< A patch at one place.
};

//! Daylight with a sun and a sky, and what is in the air.
class Weather {
public:
  //! \param local_fog_at The middle of the patch.
  Weather(scene::Scene& scene, const glm::vec3& local_fog_at);

  auto Set(const Air& air) -> void;

  //! Adds a second sun with shadows, and one that is only a light.
  auto AddSuns() -> void;

  //! Has the view draw all that is in the air.
  auto DrawIn(vortex::CompositionView& view) const -> void;

private:
  auto AddSun() -> void;

  observer_ptr<scene::Scene> scene_;
  scene::SceneNode local_fog_;
  Air air_;
};

//! Local fog begins nearer to the camera than it does by itself.
auto LetLocalFogBeginNearby(AsyncEngine& engine) -> void;

} // namespace oxygen::examples::multiview
