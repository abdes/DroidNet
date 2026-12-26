//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <concepts>
#include <utility>

#include <fmt/format.h>

#include <Oxygen/Scene/Camera/Orthographic.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Detail/SceneNode_safecall_impl.h> // IWYU pragma: keep
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/LocalFogVolume.h>
#include <Oxygen/Scene/Internal/ComponentKinds.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h> // IWYU pragma: keep
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::scene {

using internal::KindsLike;

template <typename Derived, typename T>
auto SettingsInterface<Derived, T>::IsFree(
  [[maybe_unused]] const Settings& settings,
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

template <typename Derived, typename T>
auto SettingsInterface<Derived, T>::Set(
  const Settings& settings, EditError* const error) noexcept -> bool
{
  if (!IsFree(settings, error)) {
    return false;
  }
  return this->TryWrite(
    this->node_->template NodeHas<T>(), error, &T::Set, settings);
}

template <typename Derived, typename T>
auto SettingsInterface<Derived, T>::Attach(
  const Settings& settings, EditError* const error) noexcept -> bool
{
  if (const auto impl = this->node_->FindImpl();
    impl != nullptr && KindsLike<T>::Kinds::IsOn(*impl)) {
    return this->node_->Refuse(
      { .field = "type", .message = "The node has one already" }, error);
  }
  return Replace(settings, error);
}

/*!
 The new one is checked first, so that nothing is lost when it is refused.
*/
template <typename Derived, typename T>
auto SettingsInterface<Derived, T>::Replace(
  const Settings& settings, EditError* const error) noexcept -> bool
{
  if (auto why = ValidateSettings(settings)) {
    return this->node_->Refuse(*std::move(why), error);
  }
  if (!IsFree(settings, error)) {
    return false;
  }
  const auto exchange = [&](const SafeCallState& state) -> bool {
    auto& impl = *state.node_impl;
    if (impl.template HasComponent<T>()) {
      return Set(settings, error);
    }
    const bool exchanged
      = KindsLike<T>::Kinds::VisitOn(impl, [&]<typename Old> -> void {
          this->template ReplaceComponent<Old, T>(impl, settings);
        });
    if (!exchanged) {
      this->template AttachComponent<T>(impl, settings);
    }
    return true;
  };
  return this->SafeCall(this->node_->NodeIsValidAndInScene(), exchange, error);
}

template <typename Derived, typename T>
auto SettingsInterface<Derived, T>::Detach() noexcept -> bool
{
  return this->template TryDetach<T>();
}

template class SettingsInterface<SceneNode::Light<DirectionalLight>,
  DirectionalLight>;
template class SettingsInterface<SceneNode::Light<PointLight>, PointLight>;
template class SettingsInterface<SceneNode::Light<SpotLight>, SpotLight>;
template class SettingsInterface<SceneNode::Camera<PerspectiveCamera>,
  PerspectiveCamera>;
template class SettingsInterface<SceneNode::Camera<OrthographicCamera>,
  OrthographicCamera>;
template class SettingsInterface<SceneNode::LocalFog,
  environment::LocalFogVolume>;

} // namespace oxygen::scene
