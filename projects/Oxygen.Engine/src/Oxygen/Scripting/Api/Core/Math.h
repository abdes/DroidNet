//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <variant>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

struct lua_State;

//! Some functions have the name of a type, such as `Vec3`. So the types are
//! written with their namespace here.
namespace oxygen::scripting::api::math {

using MathValue
  = std::variant<float, oxygen::Vec3, oxygen::Vec4, oxygen::Quat, oxygen::Mat4>;

//=== Numbers ===-----------------------------------------------------------//

//! The same direction as an angle from -pi to pi.
auto NormalizeAngleRad(const Asking& now, float radians) -> float;

//! The same direction as an angle from -180 to 180.
auto NormalizeAngleDeg(const Asking& now, float degrees) -> float;

//! Whether no part of the value is infinite or not a number.
//! \luau (value: MathValue) -> boolean
auto IsFinite(lua_State* state) -> int;

//! Whether two values of one type differ by no more than `epsilon`, in each of
//! their parts.
auto NearEqual(const Asking& now, const MathValue& a, const MathValue& b,
  std::optional<float> epsilon) -> Result<bool, Mistake>;

//=== Vectors ===-----------------------------------------------------------//

//! Four numbers, which are no vector of Luau.
auto Vec4(const Asking& now, float x, float y, float z, float w)
  -> oxygen::Vec4;

//! The first part.
auto GetX(const Asking& now, const oxygen::Vec4& self) -> float;
//! The second part.
auto GetY(const Asking& now, const oxygen::Vec4& self) -> float;
//! The third part.
auto GetZ(const Asking& now, const oxygen::Vec4& self) -> float;
//! The fourth part.
auto GetW(const Asking& now, const oxygen::Vec4& self) -> float;

//=== Rotations ===---------------------------------------------------------//

//! A rotation from the parts of its quaternion. It has to have the length 1:
//! see `quat_normalize`.
auto Quat(const Asking& now, float x, float y, float z, float w)
  -> oxygen::Quat;

//! The same rotation, with the length 1.
auto QuatNormalize(const Asking& now, const oxygen::Quat& q) -> oxygen::Quat;

//! The rotation that turns by `b` and then by `a`. With a vector, it turns the
//! vector.
//! \luau ((a: Quat, b: Quat) -> Quat) & ((q: Quat, v: vector) -> vector)
//! \operator Quat.__mul
auto QuatMul(lua_State* state) -> int;

//! The same rotation from the other side: each part has the other sign.
//! \operator Quat.__unm
auto Negate(const Asking& now, const oxygen::Quat& self) -> oxygen::Quat;

//! A rotation about X, then Y, then Z, with angles in radians.
auto QuatFromEulerXyz(const Asking& now, float x, float y, float z)
  -> oxygen::Quat;

//! The angles about X, Y and Z, in radians.
auto EulerXyzFromQuat(const Asking& now, const oxygen::Quat& q) -> oxygen::Vec3;

//! The part along X.
auto GetX(const Asking& now, const oxygen::Quat& self) -> float;
//! The part along Y.
auto GetY(const Asking& now, const oxygen::Quat& self) -> float;
//! The part along Z.
auto GetZ(const Asking& now, const oxygen::Quat& self) -> float;
//! The part that is along no axis.
auto GetW(const Asking& now, const oxygen::Quat& self) -> float;

//=== Matrices ===----------------------------------------------------------//

//! A matrix that changes nothing.
auto Mat4Identity(const Asking& now) -> oxygen::Mat4;

//! A matrix that scales, then turns, then moves. What is left out changes
//! nothing.
auto Mat4Trs(const Asking& now, const std::optional<oxygen::Vec3>& translation,
  const std::optional<oxygen::Quat>& rotation,
  const std::optional<oxygen::Vec3>& scale) -> oxygen::Mat4;

//! The matrix that does `b` and then `a`.
//! \operator Mat4.__mul
auto Mat4Mul(const Asking& now, const oxygen::Mat4& a, const oxygen::Mat4& b)
  -> oxygen::Mat4;

//! Where a matrix brings a point.
auto Mat4TransformPoint(const Asking& now, const oxygen::Mat4& m,
  const oxygen::Vec3& point) -> oxygen::Vec3;

//! Where a matrix turns a direction. It is not moved.
auto Mat4TransformDirection(const Asking& now, const oxygen::Mat4& m,
  const oxygen::Vec3& direction) -> oxygen::Vec3;

//! The view of a camera at `eye` that looks at `target`. Without `up`, it is
//! the one of the world.
auto Mat4LookAtRh(const Asking& now, const oxygen::Vec3& eye,
  const oxygen::Vec3& target, const std::optional<oxygen::Vec3>& up)
  -> oxygen::Mat4;

} // namespace oxygen::scripting::api::math

namespace oxygen::scripting::api {

template <> struct ScriptView<math::MathValue> {
  static constexpr const char* kName = "MathValue";
};

} // namespace oxygen::scripting::api
