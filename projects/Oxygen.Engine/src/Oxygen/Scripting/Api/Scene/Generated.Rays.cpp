//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Rays.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Api/Scene/Generated.Rays.h>
#include <Oxygen/Scripting/Api/Scene/Handles.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsParameter<api::kSceneRayGetOrigin, 0>,
  "'self' of GetOrigin is a Ray, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneRayGetOrigin>,
  "GetOrigin returns a Vec3, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneRayGetDirection, 0>,
  "'self' of GetDirection is a Ray, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneRayGetDirection>,
  "GetDirection returns a Vec3, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneRayHitPlane, 0>,
  "'self' of HitPlane is a Ray, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneRayHitPlane, 1>,
  "'point' of HitPlane is a Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kSceneRayHitPlane, 2>,
  "'normal' of HitPlane is a Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kSceneRayHitPlane>,
  "HitPlane returns a std::optional<Vec3>, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeSceneRays()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::SceneRays>();
}

} // namespace oxygen::scripting::bindings
