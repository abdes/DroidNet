//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <utility>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/Composition.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/Environment/EnvironmentSystem.h>

namespace oxygen::scene {

//! The environment of a scene: its sky, fog, light from the sky and so on.
/*!
 It has at most one system of each type. It is read here, and changed through
 the interfaces of `Scene`, such as `Scene::GetFog()`.
*/
class SceneEnvironment final : public Composition {
public:
  SceneEnvironment() = default;
  ~SceneEnvironment() override = default;

  OXYGEN_MAKE_NON_COPYABLE(SceneEnvironment)
  OXYGEN_MAKE_NON_MOVABLE(SceneEnvironment)

  template <EnvironmentSystemType T>
  [[nodiscard]] auto HasSystem() const -> bool
  {
    return HasComponent<T>();
  }

  //! The system, or null when there is none of this type.
  template <EnvironmentSystemType T>
  [[nodiscard]] auto TryGetSystem() const noexcept -> observer_ptr<const T>
  {
    return HasComponent<T>() ? observer_ptr { &GetComponent<T>() } : nullptr;
  }

  //=== Only for the scene and its interfaces ===-----------------------------//

  template <EnvironmentSystemType T, typename... Args>
  auto AddComponent(detail::WriteKey /*key*/, Args&&... args) -> T&
  {
    return Composition::AddComponent<T>(std::forward<Args>(args)...);
  }

  template <EnvironmentSystemType T>
  auto RemoveComponent(detail::WriteKey /*key*/) -> void
  {
    Composition::RemoveComponent<T>();
  }
};

} // namespace oxygen::scene
