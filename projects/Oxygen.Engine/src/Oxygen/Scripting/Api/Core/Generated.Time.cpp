//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Time.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Core/Generated.Time.h>
#include <Oxygen/Scripting/Api/Core/Handles.h>
#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsParameter<api::kTimeGetDeltaSeconds, 0>,
  "'self' of GetDeltaSeconds is a Time, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kTimeGetDeltaSeconds>,
  "GetDeltaSeconds returns a Result<float, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kTimeGetFixedDeltaSeconds, 0>,
  "'self' of GetFixedDeltaSeconds is a Time, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kTimeGetFixedDeltaSeconds>,
  "GetFixedDeltaSeconds returns a Result<float, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kTimeGetFrameSequenceNumber, 0>,
  "'self' of GetFrameSequenceNumber is a Time, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kTimeGetFrameSequenceNumber>,
  "GetFrameSequenceNumber returns a Result<double, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kTimeGetTimeScale, 0>,
  "'self' of GetTimeScale is a Time, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kTimeGetTimeScale>,
  "GetTimeScale returns a Result<float, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kTimeGetIsPaused, 0>,
  "'self' of GetIsPaused is a Time, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kTimeGetIsPaused>,
  "GetIsPaused returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kTimeGetInterpolationAlpha, 0>,
  "'self' of GetInterpolationAlpha is a Time, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kTimeGetInterpolationAlpha>,
  "GetInterpolationAlpha returns a Result<float, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kTimeGetCurrentFps, 0>,
  "'self' of GetCurrentFps is a Time, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kTimeGetCurrentFps>,
  "GetCurrentFps returns a Result<float, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeCoreTime()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::CoreTime>();
}

} // namespace oxygen::scripting::bindings
