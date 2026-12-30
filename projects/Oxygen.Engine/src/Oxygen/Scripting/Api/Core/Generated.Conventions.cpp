//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Conventions.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Core/Generated.Conventions.h>
#include <Oxygen/Scripting/Api/Core/Handles.h>
#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::conventions::Axes::up)>,
  "Axes::up is a Vec3, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::conventions::Axes::forward)>,
  "Axes::forward is a Vec3, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::conventions::Axes::right)>,
  "Axes::right is a Vec3, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::conventions::ClipConventions::z_near)>,
  "ClipConventions::z_near is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::conventions::ClipConventions::z_far)>,
  "ClipConventions::z_far is a float, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");
static_assert(bridge::IsSetting<decltype(oxygen::scripting::api::conventions::ClipConventions::front_face_ccw)>,
  "ClipConventions::front_face_ccw is a bool, which scripts cannot have. Use a type that has a conversion, write one, or hide the field in a ScriptView");

auto DescribeCoreConventions()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::CoreConventions>();
}

} // namespace oxygen::scripting::bindings
