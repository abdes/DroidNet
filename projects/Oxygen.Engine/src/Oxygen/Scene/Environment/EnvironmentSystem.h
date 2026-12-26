//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <concepts>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Scene/Detail/SettingsOwner.h>
#include <Oxygen/Scene/Detail/WriteKey.h>

namespace oxygen::scene::environment {

//! Base of the systems that make up the environment of a scene, such as its
//! fog.
/*!
 A system has only the values that somebody chose. What the renderer makes of
 them belongs to the renderer. A system is read here, and changed through the
 interface that `Scene` has for it.

 @tparam System The class itself.
*/
template <typename System, typename SettingsT>
class EnvironmentSystem
  : public Component,
    public detail::SettingsOwner<SettingsT, detail::SystemChange<System>> {
  using Owner = detail::SettingsOwner<SettingsT, detail::SystemChange<System>>;

public:
  ~EnvironmentSystem() override = default;

  OXYGEN_MAKE_NON_COPYABLE(EnvironmentSystem)
  OXYGEN_MAKE_NON_MOVABLE(EnvironmentSystem)

  [[nodiscard]] auto IsEnabled() const noexcept -> bool
  {
    return this->GetSettings().enabled;
  }

private:
  friend System;

  EnvironmentSystem() = default;
  explicit EnvironmentSystem(const SettingsT& settings)
    : Owner(settings)
  {
  }
};

} // namespace oxygen::scene::environment

namespace oxygen::scene {

//! What can be a part of the environment of a scene.
template <typename T>
concept EnvironmentSystemType = std::derived_from<T, Component>
  && std::derived_from<typename T::Change, detail::EnvironmentChange>;

} // namespace oxygen::scene
