//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Uuid.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Core/Generated.Uuid.h>
#include <Oxygen/Scripting/Api/Core/Handles.h>
#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsAnswer<api::kUuidNew>,
  "New returns a Uuid, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kUuidFromString, 0>,
  "'text' of FromString is a std::string, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kUuidFromString>,
  "FromString returns a std::optional<Uuid>, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeCoreUuid()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::CoreUuid>();
}

} // namespace oxygen::scripting::bindings
