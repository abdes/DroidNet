//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Hash.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Core/Generated.Hash.h>
#include <Oxygen/Scripting/Api/Core/Handles.h>
#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsParameter<api::kHashHash64, 0>,
  "'text' of Hash64 is a std::string, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kHashHash64>,
  "Hash64 returns a Hash, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kHashCombine64, 0>,
  "'seed' of Combine64 is a Part, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kHashCombine64, 1>,
  "'value' of Combine64 is a Part, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kHashCombine64>,
  "Combine64 returns a Result<Hash, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeCoreHash()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::CoreHash>();
}

} // namespace oxygen::scripting::bindings
