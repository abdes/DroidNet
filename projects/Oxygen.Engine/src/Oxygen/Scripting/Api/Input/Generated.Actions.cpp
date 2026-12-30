//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Actions.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Api/Input/Generated.Actions.h>
#include <Oxygen/Scripting/Api/Input/Handles.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsParameter<api::kInputInputActionGetValue, 0>,
  "'self' of GetValue is a InputAction, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kInputInputActionGetValue>,
  "GetValue returns a oxygen::input::ActionValue, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputInputActionGetIsOngoing, 0>,
  "'self' of GetIsOngoing is a InputAction, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kInputInputActionGetIsOngoing>,
  "GetIsOngoing returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputInputActionGetElapsedSeconds, 0>,
  "'self' of GetElapsedSeconds is a InputAction, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kInputInputActionGetElapsedSeconds>,
  "GetElapsedSeconds returns a double, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputInputActionGetWasStarted, 0>,
  "'self' of GetWasStarted is a InputAction, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kInputInputActionGetWasStarted>,
  "GetWasStarted returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputInputActionGetWasTriggered, 0>,
  "'self' of GetWasTriggered is a InputAction, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kInputInputActionGetWasTriggered>,
  "GetWasTriggered returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputInputActionGetWasCompleted, 0>,
  "'self' of GetWasCompleted is a InputAction, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kInputInputActionGetWasCompleted>,
  "GetWasCompleted returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputInputActionGetWasCanceled, 0>,
  "'self' of GetWasCanceled is a InputAction, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kInputInputActionGetWasCanceled>,
  "GetWasCanceled returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputInputActionOn, 0>,
  "'self' of On is a InputAction, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputInputActionOn, 1>,
  "'edge' of On is a ActionEdge, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputInputActionOn, 2>,
  "'callback' of On is a Callback<oxygen::input::ActionValue>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputInputActionOn, 3>,
  "'options' of On is a std::optional<ListenOptions>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kInputInputActionOn>,
  "On returns a Result<events::EventConnection, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputInputActionOnce, 0>,
  "'self' of Once is a InputAction, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputInputActionOnce, 1>,
  "'edge' of Once is a ActionEdge, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputInputActionOnce, 2>,
  "'callback' of Once is a Callback<oxygen::input::ActionValue>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kInputInputActionOnce, 3>,
  "'options' of Once is a std::optional<ListenOptions>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kInputInputActionOnce>,
  "Once returns a Result<events::EventConnection, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeInputActions()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::InputActions>();
}

} // namespace oxygen::scripting::bindings
