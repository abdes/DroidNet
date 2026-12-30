//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Conventions.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Core/Conventions.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

template <> struct Fields<oxygen::scripting::api::conventions::Axes> {
  using Settings = oxygen::scripting::api::conventions::Axes;
  static constexpr const char* kName = "Axes";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::up> { "up", "" },
    Field<&Settings::forward> { "forward", "" },
    Field<&Settings::right> { "right", "" },
  };
};

template <> struct Fields<oxygen::scripting::api::conventions::ClipConventions> {
  using Settings = oxygen::scripting::api::conventions::ClipConventions;
  static constexpr const char* kName = "ClipConventions";
  static constexpr auto kAll = std::tuple {
    Field<&Settings::z_near> { "z_near",
      "The depth of what is nearest to the camera." },
    Field<&Settings::z_far> { "z_far",
      "The depth of what is farthest from the camera." },
    Field<&Settings::front_face_ccw> { "front_face_ccw",
      "Whether the corners of a triangle go counterclockwise on its front." },
  };
};

inline constexpr auto kConventionsHandedness
  = ConstantNames<&oxygen::scripting::api::conventions::kHandedness> {
      .name = "handedness",
      .comment = "Which way the axes of all frames turn.",
    };

inline constexpr auto kConventionsWorld
  = ConstantNames<&oxygen::scripting::api::conventions::kWorld> {
      .name = "world",
      .comment = "The world. Its right is that of somebody who looks along +Y, at the front of a node that is not turned.",
    };

inline constexpr auto kConventionsNode
  = ConstantNames<&oxygen::scripting::api::conventions::kNode> {
      .name = "node",
      .comment = "The local frame of every node, cameras included.",
    };

inline constexpr auto kConventionsView
  = ConstantNames<&oxygen::scripting::api::conventions::kView> {
      .name = "view",
      .comment = "The space of a view, which is the frame of no node.",
    };

inline constexpr auto kConventionsClip
  = ConstantNames<&oxygen::scripting::api::conventions::kClip> {
      .name = "clip",
      .comment = "The space in which the renderer clips.",
    };

//! What `Conventions.h` declares.
struct CoreConventions {
  static constexpr const char* kPath = "conventions";
  static constexpr auto kMembers = std::tuple {
    Constant<kConventionsHandedness> {},
    Constant<kConventionsWorld> {},
    Constant<kConventionsNode> {},
    Constant<kConventionsView> {},
    Constant<kConventionsClip> {},
  };
};

} // namespace oxygen::scripting::api
