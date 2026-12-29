//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Script.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Core/Generated.Script.h>
#include <Oxygen/Scripting/Api/Core/Handles.h>
#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

auto DescribeCoreScript()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::CoreScript>();
}

} // namespace oxygen::scripting::bindings
