//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Mouse.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Api/Input/Generated.Mouse.h>
#include <Oxygen/Scripting/Api/Input/Handles.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsParameter<api::kInputMouseGetPosition, 0>,
  "'self' of GetPosition is a Mouse, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kInputMouseGetPosition>,
  "GetPosition returns a std::optional<Vec3>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputMouseGetRay, 0>,
  "'self' of GetRay is a Mouse, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kInputMouseGetRay>,
  "GetRay returns a std::optional<scene::Ray>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputMouseGetIsOverUi, 0>,
  "'self' of GetIsOverUi is a Mouse, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kInputMouseGetIsOverUi>,
  "GetIsOverUi returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeInputMouse()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::InputMouse>();
}

} // namespace oxygen::scripting::bindings
