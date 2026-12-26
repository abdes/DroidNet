//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <concepts>
#include <optional>
#include <string>
#include <utility>

#include <fmt/format.h>

#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Light/LightValidation.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h> // IWYU pragma: keep
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::scene {

namespace {

  template <typename State>
  auto FindNode(SceneNode& node, State& state) -> std::optional<std::string>
  {
    const auto impl = node.GetImpl();
    if (!impl.has_value()) {
      return "The node is no longer in its scene";
    }
    state.node_impl = &impl->get();
    return std::nullopt;
  }

} // namespace

template <LightType T>
auto SceneNode::Light<T>::CanHaveSlot([[maybe_unused]] const Settings& settings,
  [[maybe_unused]] EditError* const error) const noexcept -> bool
{
  if constexpr (std::same_as<T, DirectionalLight>) {
    const auto slot = settings.atmosphere_light_slot;
    if (slot == AtmosphereLightSlot::kNone) {
      return true;
    }
    const auto* const node = this->node_;
    if (const auto light = node->template GetLightAs<DirectionalLight>();
      light && light->get().GetAtmosphereLightSlot() == slot) {
      return true;
    }
    const auto scene = node->scene_weak_.lock();
    if (!scene) {
      return true;
    }
    if (const auto owner
      = scene->FindAtmosphereLightOwner(slot, node->GetHandle())) {
      return node->Refuse(
        {
          .field = "atmosphere_light_slot",
          .message = fmt::format("Atmosphere slot is already owned by '{}'",
            scene->GetNodeImplRef(*owner).GetName()),
          .conflicting_node = *owner,
        },
        error);
    }
  }
  return true;
}

template <LightType T>
auto SceneNode::Light<T>::Set(
  const Settings& settings, EditError* const error) noexcept -> bool
{
  if (!CanHaveSlot(settings, error)) {
    return false;
  }
  const auto has_light
    = [node = this->node_](SafeCallState& state) -> std::optional<std::string> {
    if (auto why = FindNode(*node, state)) {
      return why;
    }
    if (!state.node_impl->template HasComponent<T>()) {
      return "The node has no light of this type";
    }
    return std::nullopt;
  };
  return this->TryWrite(has_light, error, &T::Set, settings);
}

template <LightType T>
auto SceneNode::Light<T>::Attach(
  const Settings& settings, EditError* const error) noexcept -> bool
{
  if (this->node_->HasLight()) {
    return this->node_->Refuse(
      { .field = "type", .message = "The node already owns a light" }, error);
  }
  return Replace(settings, error);
}

/*!
 The new light is checked first, so that nothing is lost when it is refused.
*/
template <LightType T>
auto SceneNode::Light<T>::Replace(
  const Settings& settings, EditError* const error) noexcept -> bool
{
  if (error != nullptr) {
    *error = {};
  }
  if (auto why = ValidateLight(settings)) {
    return this->node_->Refuse(*std::move(why), error);
  }
  if (!CanHaveSlot(settings, error)) {
    return false;
  }
  const auto in_scene
    = [&](SafeCallState& state) -> std::optional<std::string> {
    auto why = FindNode(*this->node_, state);
    if (why && error != nullptr) {
      *error = { .field = "node", .message = *why };
    }
    return why;
  };
  return this->SafeCall(in_scene, [&](const SafeCallState& state) -> bool {
    auto& impl = *state.node_impl;
    if (impl.template HasComponent<T>()) {
      return Set(settings, error);
    }
    if (impl.template HasComponent<DirectionalLight>()) {
      this->template ReplaceComponent<DirectionalLight, T>(impl, settings);
    } else if (impl.template HasComponent<PointLight>()) {
      this->template ReplaceComponent<PointLight, T>(impl, settings);
    } else if (impl.template HasComponent<SpotLight>()) {
      this->template ReplaceComponent<SpotLight, T>(impl, settings);
    } else {
      this->template AttachComponent<T>(impl, settings);
    }
    return true;
  });
}

template <LightType T> auto SceneNode::Light<T>::Detach() noexcept -> bool
{
  const auto in_scene
    = [node = this->node_](SafeCallState& state) -> std::optional<std::string> {
    return FindNode(*node, state);
  };
  return this->SafeCall(in_scene, [&](const SafeCallState& state) -> bool {
    if (!state.node_impl->template HasComponent<T>()) {
      return false;
    }
    this->template DetachComponent<T>(*state.node_impl);
    return true;
  });
}

template class SceneNode::Light<DirectionalLight>;
template class SceneNode::Light<PointLight>;
template class SceneNode::Light<SpotLight>;

} // namespace oxygen::scene
