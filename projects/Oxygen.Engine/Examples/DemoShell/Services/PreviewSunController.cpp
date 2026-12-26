//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

#include "DemoShell/Services/DefaultSceneLighting.h"
#include "DemoShell/Services/PreviewSunController.h"

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/DirectionalLightResolver.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>

namespace oxygen::examples {
namespace {

  //! The directional light of a node known to hold one.
  auto DirectionalLightOf(scene::SceneNode& node)
    -> const scene::DirectionalLight&
  {
    const auto light = node.GetLightAs<scene::DirectionalLight>();
    CHECK_F(
      light.has_value(), "node '{}' has no directional light", node.GetName());
    return light->get();
  }

  auto CollectDirectionals(scene::Scene& scene) -> std::vector<scene::SceneNode>
  {
    auto result = std::vector<scene::SceneNode> {};
    auto stack = scene.GetRootNodes();
    std::ranges::reverse(stack);
    while (!stack.empty()) {
      auto node = stack.back();
      stack.pop_back();
      auto children = std::vector<scene::SceneNode> {};
      for (auto child = node.GetFirstChild(); child.has_value();
        child = child->GetNextSibling()) {
        children.push_back(*child);
      }
      stack.insert(stack.end(), children.rbegin(), children.rend());
      if (node.GetLightAs<scene::DirectionalLight>().has_value()) {
        result.push_back(node);
      }
    }
    return result;
  }

  auto ApplyPreviewRole(scene::Scene& scene, scene::SceneNode& node) -> void
  {
    const auto& light = DirectionalLightOf(node);
    if (!light.Common().affects_world
      || light.GetAtmosphereLightSlot()
        != scene::AtmosphereLightSlot::kPrimary) {
      auto candidate = light.GetSettings();
      candidate.common.affects_world = true;
      candidate.atmosphere_light_slot = scene::AtmosphereLightSlot::kPrimary;
      CHECK_F(node.GetLight<scene::DirectionalLight>().Set(candidate),
        "Failed to assign preview atmosphere light");
      scene.SyncObservers();
    }
  }

} // namespace

auto PreviewSunController::InspectSources(scene::Scene& scene) const
  -> PreviewSunSources
{
  auto result = PreviewSunSources {};
  auto first_directional = scene::SceneNode {};
  auto first_visible = scene::SceneNode {};
  for (auto node : CollectDirectionals(scene)) {
    if (bound_scene_ == &scene && node.GetHandle() == sun_.GetHandle()) {
      if (!injected_) {
        result.candidate = node;
      }
      continue;
    }
    const auto& light = DirectionalLightOf(node);
    if (!result.authored_sun.IsAlive()
      && light.GetAtmosphereLightSlot() != scene::AtmosphereLightSlot::kNone) {
      result.authored_sun = node;
    }
    if (light.GetAtmosphereLightSlot() != scene::AtmosphereLightSlot::kNone) {
      continue;
    }
    if (!first_directional.IsAlive()) {
      first_directional = node;
    }
    if (!first_visible.IsAlive()) {
      const auto flags = node.GetFlags().Get();
      if (flags.has_value()
        && flags->GetEffectiveValue(scene::SceneNodeFlags::kVisible)) {
        first_visible = node;
      }
    }
  }
  if (!result.candidate.IsAlive()) {
    result.candidate
      = first_visible.IsAlive() ? first_visible : first_directional;
  }
  return result;
}

auto PreviewSunController::CanEnable(scene::Scene& scene) const -> bool
{
  return !InspectSources(scene).authored_sun.IsAlive();
}

auto PreviewSunController::Update(scene::Scene& scene, const bool enabled,
  const std::string_view preferred_node_name) -> void
{
  if (bound_scene_ != &scene) {
    Reset();
    bound_scene_ = &scene;
  }
  if (!enabled) {
    ReleaseSun(scene);
    status_ = PreviewSunStatus::kDisabled;
    return;
  }
  const auto sources = InspectSources(scene);
  if (sources.authored_sun.IsAlive()) {
    ReleaseSun(scene);
    status_ = PreviewSunStatus::kBlockedByAuthoredSun;
    return;
  }
  if (preferred_node_name_ != preferred_node_name) {
    ReleaseSun(scene);
  }
  if (sun_.IsAlive() && sun_.GetLightAs<scene::DirectionalLight>().has_value()
    && (!injected_ || !sources.candidate.IsAlive())) {
    ApplyPreviewRole(scene, sun_);
    yielded_ = false;
    status_ = injected_ ? PreviewSunStatus::kInjected
                        : PreviewSunStatus::kReusedDirectional;
    return;
  }
  ReleaseSun(scene);
  preferred_node_name_ = preferred_node_name;

  auto candidate = scene::SceneNode {};
  if (!preferred_node_name.empty()) {
    auto directionals = CollectDirectionals(scene);
    std::erase_if(directionals, [preferred_node_name](auto node) {
      return node.GetName() != preferred_node_name
        || DirectionalLightOf(node).GetAtmosphereLightSlot()
        != scene::AtmosphereLightSlot::kNone;
    });
    if (directionals.size() != 1U) {
      status_ = PreviewSunStatus::kSourceUnavailable;
      return;
    }
    candidate = directionals.front();
  } else {
    candidate = InspectSources(scene).candidate;
  }
  if (!candidate.IsAlive()) {
    sun_ = CreatePreviewSun(
      scene, DefaultSceneLightingDesc { .sun_node_name = "Preview Sun" });
    injected_ = true;
    status_ = PreviewSunStatus::kInjected;
    return;
  }

  sun_ = std::move(candidate);
  const auto& light = DirectionalLightOf(sun_);
  authored_state_ = AuthoredDirectionalState {
    .affects_world = light.Common().affects_world,
    .atmosphere_slot = light.GetAtmosphereLightSlot(),
  };
  ApplyPreviewRole(scene, sun_);
  status_ = PreviewSunStatus::kReusedDirectional;
}

auto PreviewSunController::YieldToAuthoredSun(scene::Scene& scene) -> void
{
  if (bound_scene_ != &scene || !sun_.IsAlive() || yielded_
    || !InspectSources(scene).authored_sun.IsAlive()) {
    return;
  }
  if (injected_) {
    if (const auto light = sun_.GetLightAs<scene::DirectionalLight>()) {
      auto dark = light->get().GetSettings();
      dark.common.affects_world = false;
      dark.atmosphere_light_slot = scene::AtmosphereLightSlot::kNone;
      static_cast<void>(sun_.GetLight<scene::DirectionalLight>().Set(dark));
    }
    yielded_ = true;
  } else {
    // A borrowed node needs only scalar restoration; ReleaseSun does not
    // destroy or sync in this branch.
    ReleaseSun(scene, false);
  }
  status_ = PreviewSunStatus::kBlockedByAuthoredSun;
}

auto PreviewSunController::Reset() noexcept -> void
{
  bound_scene_ = nullptr;
  sun_ = {};
  authored_state_.reset();
  preferred_node_name_.clear();
  injected_ = false;
  yielded_ = false;
  status_ = PreviewSunStatus::kDisabled;
}

auto PreviewSunController::ReleaseSun(scene::Scene& scene, bool synchronize)
  -> void
{
  if (sun_.IsAlive()) {
    if (injected_) {
      CHECK_F(
        scene.DestroyNode(sun_), "failed to destroy the owned preview sun");
      scene.SyncObservers();
    } else if (const auto light = sun_.GetLightAs<scene::DirectionalLight>();
      light.has_value() && authored_state_.has_value()) {
      const auto authored = *authored_state_;
      auto directional = light->get().GetSettings();
      directional.common.affects_world = authored.affects_world;
      directional.atmosphere_light_slot = authored.atmosphere_slot;
      static_cast<void>(
        sun_.GetLight<scene::DirectionalLight>().Set(directional));
      if (synchronize) {
        scene.SyncObservers();
      }
    }
  }
  sun_ = {};
  authored_state_.reset();
  preferred_node_name_.clear();
  injected_ = false;
  yielded_ = false;
}

} // namespace oxygen::examples
