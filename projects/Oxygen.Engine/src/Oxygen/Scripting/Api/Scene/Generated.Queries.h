//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Queries.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Scene/Queries.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kSceneSceneQueryScope
  = FunctionNames<For<const oxygen::scripting::api::scene::SceneQuery &>(&oxygen::scripting::api::scene::Scope)> {
      .name = "scope",
      .full_name = "SceneQuery:scope",
      .parameters = { "self", "node" },
      .comment = "The same query, but only below `node`. More calls add more places. A node that is gone, or nil, has nothing below it.",
    };

inline constexpr auto kSceneSceneQueryHearing
  = FunctionNames<For<const oxygen::scripting::api::scene::SceneQuery &>(&oxygen::scripting::api::scene::Hearing)> {
      .name = "hearing",
      .full_name = "SceneQuery:hearing",
      .parameters = { "self", "message" },
      .comment = "The same query, but only for nodes with a script that hears this message, such as all that can be hit.",
    };

inline constexpr auto kSceneSceneQueryWithState
  = FunctionNames<For<const oxygen::scripting::api::scene::SceneQuery &>(&oxygen::scripting::api::scene::WithState)> {
      .name = "with_state",
      .full_name = "SceneQuery:with_state",
      .parameters = { "self", "state" },
      .comment = "The same query, but only for nodes with a script that has this state.",
    };

inline constexpr auto kSceneSceneQueryFirst
  = FunctionNames<For<const oxygen::scripting::api::scene::SceneQuery &>(&oxygen::scripting::api::scene::First)> {
      .name = "first",
      .full_name = "SceneQuery:first",
      .parameters = { "self" },
      .comment = "The first match, or nil.",
    };

inline constexpr auto kSceneSceneQueryAll
  = FunctionNames<For<const oxygen::scripting::api::scene::SceneQuery &>(&oxygen::scripting::api::scene::All)> {
      .name = "all",
      .full_name = "SceneQuery:all",
      .parameters = { "self" },
      .comment = "All matches.",
    };

inline constexpr auto kSceneSceneQueryCount
  = FunctionNames<For<const oxygen::scripting::api::scene::SceneQuery &>(&oxygen::scripting::api::scene::Count)> {
      .name = "count",
      .full_name = "SceneQuery:count",
      .parameters = { "self" },
      .comment = "How many matches there are.",
    };

inline constexpr auto kSceneSceneQueryAny
  = FunctionNames<For<const oxygen::scripting::api::scene::SceneQuery &>(&oxygen::scripting::api::scene::Any)> {
      .name = "any",
      .full_name = "SceneQuery:any",
      .parameters = { "self" },
      .comment = "Whether there is a match.",
    };

//! What `Queries.h` declares.
struct SceneQueries {
  static constexpr const char* kPath = "scene";
  static constexpr auto kMembers = std::tuple {
    Function<kSceneSceneQueryScope> {},
    Function<kSceneSceneQueryHearing> {},
    Function<kSceneSceneQueryWithState> {},
    Function<kSceneSceneQueryFirst> {},
    Function<kSceneSceneQueryAll> {},
    Function<kSceneSceneQueryCount> {},
    Function<kSceneSceneQueryAny> {},
  };
};

} // namespace oxygen::scripting::api
