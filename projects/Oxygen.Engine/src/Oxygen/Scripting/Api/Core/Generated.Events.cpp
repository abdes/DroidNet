//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Events.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Core/Generated.Events.h>
#include <Oxygen/Scripting/Api/Core/Handles.h>
#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsParameter<api::kEventsEventConnectionGetConnected, 0>,
  "'self' of GetConnected is a EventConnection, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kEventsEventConnectionGetConnected>,
  "GetConnected returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kEventsEventConnectionDisconnect, 0>,
  "'self' of Disconnect is a EventConnection, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kEventsEventConnectionDisconnect>,
  "Disconnect returns a void, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeCoreEvents()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::CoreEvents>();
}

} // namespace oxygen::scripting::bindings
