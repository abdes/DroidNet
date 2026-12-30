//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Replay.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Core/Generated.Replay.h>
#include <Oxygen/Scripting/Api/Core/Handles.h>
#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsParameter<api::kReplayWatch, 0>,
  "'self' of Watch is a Replay, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kReplayWatch>,
  "Watch returns a Result<void, Refusal>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kReplayTakeOver, 0>,
  "'self' of TakeOver is a Replay, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kReplayTakeOver>,
  "TakeOver returns a Result<void, Refusal>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kReplayGetIsWatching, 0>,
  "'self' of GetIsWatching is a Replay, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kReplayGetIsWatching>,
  "GetIsWatching returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeCoreReplay()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::CoreReplay>();
}

} // namespace oxygen::scripting::bindings
