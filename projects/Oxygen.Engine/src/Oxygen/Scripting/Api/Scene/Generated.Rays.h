//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Rays.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Scene/Rays.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kSceneRayGetOrigin
  = FunctionNames<For<const oxygen::scripting::api::scene::Ray &>(&oxygen::scripting::api::scene::GetOrigin)> {
      .name = "origin",
      .full_name = "Ray.origin",
      .parameters = { "self" },
      .comment = "Where the ray begins.",
    };

inline constexpr auto kSceneRayGetDirection
  = FunctionNames<For<const oxygen::scripting::api::scene::Ray &>(&oxygen::scripting::api::scene::GetDirection)> {
      .name = "direction",
      .full_name = "Ray.direction",
      .parameters = { "self" },
      .comment = "Where the ray goes. Its length is 1.",
    };

inline constexpr auto kSceneRayHitPlane
  = FunctionNames<For<const oxygen::scripting::api::scene::Ray &>(&oxygen::scripting::api::scene::HitPlane)> {
      .name = "hit_plane",
      .full_name = "Ray:hit_plane",
      .parameters = { "self", "point", "normal" },
      .comment = "Where the ray meets the plane through `point` that faces along `normal`, from either side. Nil when it runs beside the plane, or away from it. The ground is `ray:hit_plane(vector.zero, vector.create(0, 0, 1))`.",
    };

//! What `Rays.h` declares.
struct SceneRays {
  static constexpr const char* kPath = "scene";
  static constexpr auto kMembers = std::tuple {
    Property<kSceneRayGetOrigin> {},
    Property<kSceneRayGetDirection> {},
    Function<kSceneRayHitPlane> {},
  };
};

} // namespace oxygen::scripting::api
