//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Scene/Camera/CameraType.h>
#include <Oxygen/Scene/Camera/Orthographic.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/SceneNodeImpl.h>

namespace oxygen::scene::internal {

//! The kinds of a thing, of which a node has one at most.
template <typename... Ts> struct OneOf {
  static auto IsOn(const SceneNodeImpl& node) -> bool
  {
    return (node.HasComponent<Ts>() || ...);
  }

  //! Calls \p visit for the kind that the node has. False when it has none.
  template <typename Visit>
  static auto VisitOn(const SceneNodeImpl& node, const Visit& visit) -> bool
  {
    return ((node.HasComponent<Ts>() && (visit.template operator()<Ts>(), true))
      || ...);
  }
};

using LightKinds = OneOf<DirectionalLight, PointLight, SpotLight>;
using CameraKinds = OneOf<PerspectiveCamera, OrthographicCamera>;

//! The kinds that exclude each other with `T`.
template <typename T> struct KindsLike {
  using Kinds = OneOf<T>;
};
template <LightType T> struct KindsLike<T> {
  using Kinds = LightKinds;
};
template <CameraType T> struct KindsLike<T> {
  using Kinds = CameraKinds;
};

} // namespace oxygen::scene::internal
