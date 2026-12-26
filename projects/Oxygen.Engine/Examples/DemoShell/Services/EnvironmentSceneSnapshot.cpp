//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "DemoShell/Services/EnvironmentSceneSnapshot.h"

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Scene/Environment/EnvironmentInterfaces.h>
#include <Oxygen/Scene/Environment/Fog.h>
#include <Oxygen/Scene/Environment/LocalFogVolume.h>
#include <Oxygen/Scene/Environment/SkyAtmosphere.h>
#include <Oxygen/Scene/Environment/SkyLight.h>
#include <Oxygen/Scene/Environment/SkySphere.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/Types/NodeHandle.h>

namespace oxygen::examples {

namespace {

  template <typename Callback>
  auto VisitNodes(scene::Scene& scene, Callback callback) -> void
  {
    auto stack = scene.GetRootNodes();
    while (!stack.empty()) {
      auto node = stack.back();
      stack.pop_back();
      callback(node);
      for (auto child = node.GetFirstChild(); child.has_value();
        child = child->GetNextSibling()) {
        stack.push_back(*child);
      }
    }
  }

  template <typename Interface, typename Settings>
  auto RestoreSystem(Interface system, const std::optional<Settings>& saved)
    -> void
  {
    if (!saved.has_value()) {
      system.Detach();
    } else {
      CHECK_F(system.Replace(*saved), "failed to restore the environment");
    }
  }

} // namespace

struct EnvironmentSceneSnapshot::State {
  struct DirectionalState {
    scene::NodeHandle node;
    scene::DirectionalLightSettings light;
    glm::quat local_rotation;
  };

  struct LocalFogState {
    scene::NodeHandle node;
    scene::environment::LocalFogVolumeSettings fog;
  };

  std::weak_ptr<scene::Scene> owner_scene;
  std::optional<scene::environment::SkyAtmosphereSettings> atmosphere;
  std::optional<scene::environment::SkySphereSettings> sky_sphere;
  std::optional<scene::environment::SkyLightSettings> sky_light;
  std::optional<scene::environment::FogSettings> fog;
  std::vector<DirectionalState> directional_lights;
  std::vector<LocalFogState> local_fog_volumes;
};

EnvironmentSceneSnapshot::EnvironmentSceneSnapshot() = default;
EnvironmentSceneSnapshot::~EnvironmentSceneSnapshot() = default;

auto EnvironmentSceneSnapshot::Capture(scene::Scene& scene) -> void
{
  auto state = std::make_unique<State>();
  state->owner_scene = scene.weak_from_this();
  CHECK_F(!state->owner_scene.expired(),
    "environment snapshots require a shared-owned scene");
  state->atmosphere = scene.GetSkyAtmosphere().GetSettings();
  state->sky_sphere = scene.GetSkySphere().GetSettings();
  state->sky_light = scene.GetSkyLight().GetSettings();
  state->fog = scene.GetFog().GetSettings();

  VisitNodes(scene, [&](scene::SceneNode& node) {
    if (const auto light = node.GetLightAs<scene::DirectionalLight>()) {
      const auto rotation = node.GetTransform().GetLocalRotation();
      CHECK_F(rotation.has_value(),
        "directional light node must have a local rotation");
      state->directional_lights.push_back(State::DirectionalState {
        .node = node.GetHandle(),
        .light = light->get().GetSettings(),
        .local_rotation = *rotation,
      });
    }
    const auto impl = node.GetImpl();
    if (impl.has_value()
      && impl->get().HasComponent<scene::environment::LocalFogVolume>()) {
      state->local_fog_volumes.push_back(State::LocalFogState {
        .node = node.GetHandle(),
        .fog = impl->get()
          .GetComponent<scene::environment::LocalFogVolume>()
          .GetSettings(),
      });
    }
  });
  state_ = std::move(state);
}

auto EnvironmentSceneSnapshot::Restore(scene::Scene& scene) const -> void
{
  if (!state_) {
    return;
  }
  const auto owner = state_->owner_scene.lock();
  if (owner.get() != &scene) {
    return;
  }

  RestoreSystem(scene.GetSkyAtmosphere(), state_->atmosphere);
  RestoreSystem(scene.GetSkySphere(), state_->sky_sphere);
  RestoreSystem(scene.GetSkyLight(), state_->sky_light);
  RestoreSystem(scene.GetFog(), state_->fog);

  for (const auto& saved : state_->directional_lights) {
    if (auto node = scene.GetNode(saved.node)) {
      CHECK_F(node->GetLight<scene::DirectionalLight>().Replace(saved.light),
        "failed to restore authored directional light");
      CHECK_F(node->GetTransform().SetLocalRotation(saved.local_rotation),
        "failed to restore authored directional light rotation");
    }
  }

  VisitNodes(scene, [&](scene::SceneNode& node) {
    const auto saved = std::ranges::find_if(
      state_->local_fog_volumes, [&](const State::LocalFogState& entry) {
        return entry.node == node.GetHandle();
      });
    if (saved == state_->local_fog_volumes.end()) {
      node.GetLocalFog().Detach();
    } else {
      CHECK_F(node.GetLocalFog().Replace(saved->fog),
        "failed to restore the local fog volume");
    }
  });

  scene.Update();
  scene.SyncObservers();
}

auto EnvironmentSceneSnapshot::Reset() -> void { state_.reset(); }

} // namespace oxygen::examples
