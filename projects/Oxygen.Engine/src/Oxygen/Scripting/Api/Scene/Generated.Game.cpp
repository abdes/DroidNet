//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Game.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Api/Scene/Generated.Game.h>
#include <Oxygen/Scripting/Api/Scene/Handles.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsParameter<api::kGameWon, 0>,
  "'self' of Won is a Game, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kGameWon, 1>,
  "'values' of Won is a std::optional<scene::GivenParams>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kGameWon>,
  "Won returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kGameGetBrought, 0>,
  "'self' of GetBrought is a Game, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kGameGetBrought>,
  "GetBrought returns a scene::GivenParams, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeSceneGame()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::SceneGame>();
}

} // namespace oxygen::scripting::bindings
