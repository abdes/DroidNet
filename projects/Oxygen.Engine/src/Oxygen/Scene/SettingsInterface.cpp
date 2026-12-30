//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <concepts>
#include <string_view>
#include <utility>

#include <fmt/format.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Scene/Camera/Orthographic.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Detail/SceneNode_safecall_impl.h> // IWYU pragma: keep
#include <Oxygen/Scene/Detail/Scene_safecall_impl.h> // IWYU pragma: keep
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/Background.h>
#include <Oxygen/Scene/Environment/EnvironmentInterfaces.h>
#include <Oxygen/Scene/Environment/Fog.h>
#include <Oxygen/Scene/Environment/LocalFogVolume.h>
#include <Oxygen/Scene/Environment/PostProcessVolume.h>
#include <Oxygen/Scene/Environment/SkyAtmosphere.h>
#include <Oxygen/Scene/Environment/SkyLight.h>
#include <Oxygen/Scene/Environment/SkySphere.h>
#include <Oxygen/Scene/Environment/VolumetricClouds.h>
#include <Oxygen/Scene/HighlightComponent.h>
#include <Oxygen/Scene/Internal/ComponentKinds.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h> // IWYU pragma: keep
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SettingsInterface.h>

namespace oxygen::scene {

using internal::KindsLike;

auto detail::RefuseEdit(const std::string_view owner, EditError why,
  EditError* const error) noexcept -> bool
{
  LOG_F(WARNING, "Edit of '{}' refused: {}: {}", owner, why.field, why.message);
  if (error != nullptr) {
    *error = std::move(why);
  }
  return false;
}

template <typename Derived, typename Owner, typename T>
auto SettingsInterface<Derived, Owner, T>::IsFree(
  [[maybe_unused]] const Settings& settings,
  [[maybe_unused]] EditError* const error) const noexcept -> bool
{
  if constexpr (std::same_as<T, DirectionalLight>) {
    const auto slot = settings.atmosphere_light_slot;
    if (slot == AtmosphereLightSlot::kNone) {
      return true;
    }
    const auto* const node = this->owner_;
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
      return this->Refuse(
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

template <typename Derived, typename Owner, typename T>
auto SettingsInterface<Derived, Owner, T>::Set(
  const Settings& settings, EditError* const error) noexcept -> bool
{
  if (!IsFree(settings, error)) {
    return false;
  }
  return this->TryWrite(
    this->owner_->template MustHave<T>(), error, &T::Set, settings);
}

template <typename Derived, typename Owner, typename T>
auto SettingsInterface<Derived, Owner, T>::Attach(
  const Settings& settings, EditError* const error) noexcept -> bool
{
  const auto attach = [&](const SafeCallState& state) -> bool {
    if (KindsLike<T>::Kinds::IsOn(state.GetHolder())) {
      return this->Refuse(
        { .field = "type", .message = "There is one already" }, error);
    }
    return Replace(settings, error);
  };
  return this->SafeCall(this->owner_->MustExist(), attach, error);
}

template <typename Derived, typename Owner, typename T>
auto SettingsInterface<Derived, Owner, T>::Ensure() noexcept -> bool
{
  return this->SafeCall(
    this->owner_->MustExist(), [&](const SafeCallState& state) -> bool {
      return state.GetHolder().template HasComponent<T>() || Replace({});
    });
}

/*!
 The new one is checked first, so that nothing is lost when it is refused.
*/
template <typename Derived, typename Owner, typename T>
auto SettingsInterface<Derived, Owner, T>::Replace(
  const Settings& settings, EditError* const error) noexcept -> bool
{
  if (auto why = ValidateSettings(settings)) {
    return this->Refuse(*std::move(why), error);
  }
  if (!IsFree(settings, error)) {
    return false;
  }
  const auto exchange = [&](const SafeCallState& state) -> bool {
    auto& holder = state.GetHolder();
    if (holder.template HasComponent<T>()) {
      return Set(settings, error);
    }
    const bool exchanged
      = KindsLike<T>::Kinds::VisitOn(holder, [&]<typename Old> -> void {
          if constexpr (!std::same_as<Old, T>) {
            this->template ReplaceComponent<Old, T>(holder, settings);
          }
        });
    if (!exchanged) {
      this->template AttachComponent<T>(holder, settings);
    }
    return true;
  };
  return this->SafeCall(this->owner_->MustExist(), exchange, error);
}

template <typename Derived, typename Owner, typename T>
auto SettingsInterface<Derived, Owner, T>::Detach() noexcept -> bool
{
  return this->template TryDetach<T>();
}

template class SettingsInterface<SceneNode::Light<DirectionalLight>, SceneNode,
  DirectionalLight>;
template class SettingsInterface<SceneNode::Light<PointLight>, SceneNode,
  PointLight>;
template class SettingsInterface<SceneNode::Light<SpotLight>, SceneNode,
  SpotLight>;
template class SettingsInterface<SceneNode::Camera<PerspectiveCamera>,
  SceneNode, PerspectiveCamera>;
template class SettingsInterface<SceneNode::Camera<OrthographicCamera>,
  SceneNode, OrthographicCamera>;
template class SettingsInterface<SceneNode::LocalFog, SceneNode,
  environment::LocalFogVolume>;
template class SettingsInterface<SceneNode::Highlight, SceneNode,
  HighlightComponent>;
template class SettingsInterface<BackgroundInterface, Scene,
  environment::Background>;
template class SettingsInterface<FogInterface, Scene, environment::Fog>;
template class SettingsInterface<PostProcessVolumeInterface, Scene,
  environment::PostProcessVolume>;
template class SettingsInterface<SkyAtmosphereInterface, Scene,
  environment::SkyAtmosphere>;
template class SettingsInterface<SkyLightInterface, Scene,
  environment::SkyLight>;
template class SettingsInterface<SkySphereInterface, Scene,
  environment::SkySphere>;
template class SettingsInterface<VolumetricCloudsInterface, Scene,
  environment::VolumetricClouds>;

} // namespace oxygen::scene
