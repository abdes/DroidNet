//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from App.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Core/Generated.App.h>
#include <Oxygen/Scripting/Api/Core/Handles.h>
#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsParameter<api::kAppGetName, 0>,
  "'self' of GetName is a App, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kAppGetName>,
  "GetName returns a std::string, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kAppGetVersion, 0>,
  "'self' of GetVersion is a App, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kAppGetVersion>,
  "GetVersion returns a std::uint32_t, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kAppGetTargetFps, 0>,
  "'self' of GetTargetFps is a App, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kAppGetTargetFps>,
  "GetTargetFps returns a std::uint32_t, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kAppGetMaxTargetFps, 0>,
  "'self' of GetMaxTargetFps is a App, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kAppGetMaxTargetFps>,
  "GetMaxTargetFps returns a std::uint32_t, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kAppGetFrameCountLimit, 0>,
  "'self' of GetFrameCountLimit is a App, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kAppGetFrameCountLimit>,
  "GetFrameCountLimit returns a std::uint32_t, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kAppGetAssetLoaderEnabled, 0>,
  "'self' of GetAssetLoaderEnabled is a App, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kAppGetAssetLoaderEnabled>,
  "GetAssetLoaderEnabled returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kAppGetIsRunning, 0>,
  "'self' of GetIsRunning is a App, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kAppGetIsRunning>,
  "GetIsRunning returns a bool, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kAppRequestStop, 0>,
  "'self' of RequestStop is a App, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kAppRequestStop>,
  "RequestStop returns a void, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeCoreApp()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::CoreApp>();
}

} // namespace oxygen::scripting::bindings
