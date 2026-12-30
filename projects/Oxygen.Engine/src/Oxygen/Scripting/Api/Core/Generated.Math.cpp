//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Math.h. Do not edit.
// clang-format off

#include <Oxygen/Scripting/Api/Core/Generated.Math.h>
#include <Oxygen/Scripting/Api/Core/Handles.h>
#include <Oxygen/Scripting/Api/Generated.ScriptApi.h>
#include <Oxygen/Scripting/Bindings/Bridge/Description.h>

namespace oxygen::scripting::bindings {

static_assert(bridge::IsParameter<api::kMathNormalizeAngleRad, 0>,
  "'radians' of NormalizeAngleRad is a float, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathNormalizeAngleRad>,
  "NormalizeAngleRad returns a float, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathNormalizeAngleDeg, 0>,
  "'degrees' of NormalizeAngleDeg is a float, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathNormalizeAngleDeg>,
  "NormalizeAngleDeg returns a float, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathNearEqual, 0>,
  "'a' of NearEqual is a MathValue, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathNearEqual, 1>,
  "'b' of NearEqual is a MathValue, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathNearEqual, 2>,
  "'epsilon' of NearEqual is a std::optional<float>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathNearEqual>,
  "NearEqual returns a Result<bool, Mistake>, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathVec4, 0>,
  "'x' of Vec4 is a float, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathVec4, 1>,
  "'y' of Vec4 is a float, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathVec4, 2>,
  "'z' of Vec4 is a float, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathVec4, 3>,
  "'w' of Vec4 is a float, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathVec4>,
  "Vec4 returns a oxygen::Vec4, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathVec4GetX, 0>,
  "'self' of GetX is a oxygen::Vec4, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathVec4GetX>,
  "GetX returns a float, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathVec4GetY, 0>,
  "'self' of GetY is a oxygen::Vec4, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathVec4GetY>,
  "GetY returns a float, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathVec4GetZ, 0>,
  "'self' of GetZ is a oxygen::Vec4, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathVec4GetZ>,
  "GetZ returns a float, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathVec4GetW, 0>,
  "'self' of GetW is a oxygen::Vec4, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathVec4GetW>,
  "GetW returns a float, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathQuat, 0>,
  "'x' of Quat is a float, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathQuat, 1>,
  "'y' of Quat is a float, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathQuat, 2>,
  "'z' of Quat is a float, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathQuat, 3>,
  "'w' of Quat is a float, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathQuat>,
  "Quat returns a oxygen::Quat, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathQuatNormalize, 0>,
  "'q' of QuatNormalize is a oxygen::Quat, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathQuatNormalize>,
  "QuatNormalize returns a oxygen::Quat, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathQuatNegate, 0>,
  "'self' of Negate is a oxygen::Quat, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathQuatNegate>,
  "Negate returns a oxygen::Quat, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathQuatFromEulerXyz, 0>,
  "'x' of QuatFromEulerXyz is a float, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathQuatFromEulerXyz, 1>,
  "'y' of QuatFromEulerXyz is a float, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathQuatFromEulerXyz, 2>,
  "'z' of QuatFromEulerXyz is a float, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathQuatFromEulerXyz>,
  "QuatFromEulerXyz returns a oxygen::Quat, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathEulerXyzFromQuat, 0>,
  "'q' of EulerXyzFromQuat is a oxygen::Quat, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathEulerXyzFromQuat>,
  "EulerXyzFromQuat returns a oxygen::Vec3, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathQuatGetX, 0>,
  "'self' of GetX is a oxygen::Quat, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathQuatGetX>,
  "GetX returns a float, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathQuatGetY, 0>,
  "'self' of GetY is a oxygen::Quat, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathQuatGetY>,
  "GetY returns a float, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathQuatGetZ, 0>,
  "'self' of GetZ is a oxygen::Quat, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathQuatGetZ>,
  "GetZ returns a float, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathQuatGetW, 0>,
  "'self' of GetW is a oxygen::Quat, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathQuatGetW>,
  "GetW returns a float, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathMat4Identity>,
  "Mat4Identity returns a oxygen::Mat4, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathMat4Trs, 0>,
  "'translation' of Mat4Trs is a std::optional<oxygen::Vec3>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathMat4Trs, 1>,
  "'rotation' of Mat4Trs is a std::optional<oxygen::Quat>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathMat4Trs, 2>,
  "'scale' of Mat4Trs is a std::optional<oxygen::Vec3>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathMat4Trs>,
  "Mat4Trs returns a oxygen::Mat4, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathMat4Mul, 0>,
  "'a' of Mat4Mul is a oxygen::Mat4, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathMat4Mul, 1>,
  "'b' of Mat4Mul is a oxygen::Mat4, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathMat4Mul>,
  "Mat4Mul returns a oxygen::Mat4, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathMat4TransformPoint, 0>,
  "'m' of Mat4TransformPoint is a oxygen::Mat4, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathMat4TransformPoint, 1>,
  "'point' of Mat4TransformPoint is a oxygen::Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathMat4TransformPoint>,
  "Mat4TransformPoint returns a oxygen::Vec3, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathMat4TransformDirection, 0>,
  "'m' of Mat4TransformDirection is a oxygen::Mat4, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathMat4TransformDirection, 1>,
  "'direction' of Mat4TransformDirection is a oxygen::Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathMat4TransformDirection>,
  "Mat4TransformDirection returns a oxygen::Vec3, which scripts cannot get. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathMat4LookAtRh, 0>,
  "'eye' of Mat4LookAtRh is a oxygen::Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathMat4LookAtRh, 1>,
  "'target' of Mat4LookAtRh is a oxygen::Vec3, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsParameter<api::kMathMat4LookAtRh, 2>,
  "'up' of Mat4LookAtRh is a std::optional<oxygen::Vec3>, which scripts cannot give. Use a type that has a conversion, or write one");
static_assert(bridge::IsAnswer<api::kMathMat4LookAtRh>,
  "Mat4LookAtRh returns a oxygen::Mat4, which scripts cannot get. Use a type that has a conversion, or write one");

auto DescribeCoreMath()
  -> std::span<const BindingNamespaceDescription>
{
  return bridge::Describe<api::CoreMath>();
}

} // namespace oxygen::scripting::bindings
