//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Queries.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Api/Scene/Generated.Queries.h>
#include <Oxygen/Scripting/Api/Scene/Handles.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsParameter<api::kSceneSceneQueryScope, 0>,
  "'self' of Scope is a SceneQuery, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneQueryScope, 1>,
  "'node' of Scope is a OrNil<SceneNode>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneQueryScope>,
  "Scope returns a SceneQuery, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneQueryHearing, 0>,
  "'self' of Hearing is a SceneQuery, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneQueryHearing, 1>,
  "'message' of Hearing is a std::string, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneQueryHearing>,
  "Hearing returns a SceneQuery, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneQueryWithState, 0>,
  "'self' of WithState is a SceneQuery, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneQueryWithState, 1>,
  "'state' of WithState is a std::string, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneQueryWithState>,
  "WithState returns a SceneQuery, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneQueryFirst, 0>,
  "'self' of First is a SceneQuery, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneQueryFirst>,
  "First returns a Result<std::optional<SceneNode>, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneQueryAll, 0>,
  "'self' of All is a SceneQuery, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneQueryAll>,
  "All returns a Result<std::vector<SceneNode>, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneQueryCount, 0>,
  "'self' of Count is a SceneQuery, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneQueryCount>,
  "Count returns a Result<std::uint32_t, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneSceneQueryAny, 0>,
  "'self' of Any is a SceneQuery, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneSceneQueryAny>,
  "Any returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeSceneQueries()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::SceneQueries>();
}

} // namespace oxygen::scripting::bindings
