//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Contexts.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Api/Input/Generated.Contexts.h>
#include <Oxygen/Scripting/Api/Input/Handles.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsParameter<api::kInputInputContextGetIsActive, 0>,
  "'self' of GetIsActive is a InputContext, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kInputInputContextGetIsActive>,
  "GetIsActive returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputInputContextActivate, 0>,
  "'self' of Activate is a InputContext, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kInputInputContextActivate>,
  "Activate returns a Result<void, Refusal>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputInputContextDeactivate, 0>,
  "'self' of Deactivate is a InputContext, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kInputInputContextDeactivate>,
  "Deactivate returns a Result<void, Refusal>, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeInputContexts()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::InputContexts>();
}

} // namespace oxygen::scripting::bindings
