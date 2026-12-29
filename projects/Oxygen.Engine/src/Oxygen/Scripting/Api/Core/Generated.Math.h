//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Written by ScriptApiCodeGen from Math.h. Do not edit.
// clang-format off

#pragma once

#include <array>
#include <tuple>

#include <Oxygen/Scripting/Api/Core/Math.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>

namespace oxygen::scripting::api {

inline constexpr auto kMathNormalizeAngleRad
  = FunctionNames<&oxygen::scripting::api::math::NormalizeAngleRad> {
      .name = "normalize_angle_rad",
      .full_name = "oxygen.math.normalize_angle_rad",
      .parameters = { "radians" },
      .comment = "The same direction as an angle from -pi to pi.",
    };

inline constexpr auto kMathNormalizeAngleDeg
  = FunctionNames<&oxygen::scripting::api::math::NormalizeAngleDeg> {
      .name = "normalize_angle_deg",
      .full_name = "oxygen.math.normalize_angle_deg",
      .parameters = { "degrees" },
      .comment = "The same direction as an angle from -180 to 180.",
    };

inline constexpr auto kMathIsFinite
  = LuauFunctionNames<&oxygen::scripting::api::math::IsFinite> {
      .name = "is_finite",
      .full_name = "oxygen.math.is_finite",
      .type = "(value: MathValue) -> boolean",
      .comment = "Whether no part of the value is infinite or not a number.",
    };

inline constexpr auto kMathNearEqual
  = FunctionNames<&oxygen::scripting::api::math::NearEqual> {
      .name = "near_equal",
      .full_name = "oxygen.math.near_equal",
      .parameters = { "a", "b", "epsilon" },
      .comment = "Whether two values of one type differ by no more than `epsilon`, in each of their parts.",
    };

inline constexpr auto kMathVec4
  = FunctionNames<&oxygen::scripting::api::math::Vec4> {
      .name = "vec4",
      .full_name = "oxygen.math.vec4",
      .parameters = { "x", "y", "z", "w" },
      .comment = "Four numbers, which are no vector of Luau.",
    };

inline constexpr auto kMathVec4GetX
  = FunctionNames<For<const glm::vec<4, float> &>(&oxygen::scripting::api::math::GetX)> {
      .name = "x",
      .full_name = "Vec4.x",
      .parameters = { "self" },
      .comment = "The first part.",
    };

inline constexpr auto kMathVec4GetY
  = FunctionNames<For<const glm::vec<4, float> &>(&oxygen::scripting::api::math::GetY)> {
      .name = "y",
      .full_name = "Vec4.y",
      .parameters = { "self" },
      .comment = "The second part.",
    };

inline constexpr auto kMathVec4GetZ
  = FunctionNames<For<const glm::vec<4, float> &>(&oxygen::scripting::api::math::GetZ)> {
      .name = "z",
      .full_name = "Vec4.z",
      .parameters = { "self" },
      .comment = "The third part.",
    };

inline constexpr auto kMathVec4GetW
  = FunctionNames<For<const glm::vec<4, float> &>(&oxygen::scripting::api::math::GetW)> {
      .name = "w",
      .full_name = "Vec4.w",
      .parameters = { "self" },
      .comment = "The fourth part.",
    };

inline constexpr auto kMathQuat
  = FunctionNames<&oxygen::scripting::api::math::Quat> {
      .name = "quat",
      .full_name = "oxygen.math.quat",
      .parameters = { "x", "y", "z", "w" },
      .comment = "A rotation from the parts of its quaternion. It has to have the length 1: see `quat_normalize`.",
    };

inline constexpr auto kMathQuatNormalize
  = FunctionNames<&oxygen::scripting::api::math::QuatNormalize> {
      .name = "quat_normalize",
      .full_name = "oxygen.math.quat_normalize",
      .parameters = { "q" },
      .comment = "The same rotation, with the length 1.",
    };

inline constexpr auto kMathQuatMul
  = LuauFunctionNames<&oxygen::scripting::api::math::QuatMul> {
      .name = "quat_mul",
      .full_name = "Quat.__mul",
      .type = "((a: Quat, b: Quat) -> Quat) & ((q: Quat, v: vector) -> vector)",
      .comment = "The rotation that turns by `b` and then by `a`. With a vector, it turns the vector.",
    };

inline constexpr auto kMathQuatNegate
  = FunctionNames<For<const glm::qua<float> &>(&oxygen::scripting::api::math::Negate)> {
      .name = "negate",
      .full_name = "Quat.__unm",
      .parameters = { "self" },
      .comment = "The same rotation from the other side: each part has the other sign.",
    };

inline constexpr auto kMathQuatFromEulerXyz
  = FunctionNames<&oxygen::scripting::api::math::QuatFromEulerXyz> {
      .name = "quat_from_euler_xyz",
      .full_name = "oxygen.math.quat_from_euler_xyz",
      .parameters = { "x", "y", "z" },
      .comment = "A rotation about X, then Y, then Z, with angles in radians.",
    };

inline constexpr auto kMathEulerXyzFromQuat
  = FunctionNames<&oxygen::scripting::api::math::EulerXyzFromQuat> {
      .name = "euler_xyz_from_quat",
      .full_name = "oxygen.math.euler_xyz_from_quat",
      .parameters = { "q" },
      .comment = "The angles about X, Y and Z, in radians.",
    };

inline constexpr auto kMathQuatGetX
  = FunctionNames<For<const glm::qua<float> &>(&oxygen::scripting::api::math::GetX)> {
      .name = "x",
      .full_name = "Quat.x",
      .parameters = { "self" },
      .comment = "The part along X.",
    };

inline constexpr auto kMathQuatGetY
  = FunctionNames<For<const glm::qua<float> &>(&oxygen::scripting::api::math::GetY)> {
      .name = "y",
      .full_name = "Quat.y",
      .parameters = { "self" },
      .comment = "The part along Y.",
    };

inline constexpr auto kMathQuatGetZ
  = FunctionNames<For<const glm::qua<float> &>(&oxygen::scripting::api::math::GetZ)> {
      .name = "z",
      .full_name = "Quat.z",
      .parameters = { "self" },
      .comment = "The part along Z.",
    };

inline constexpr auto kMathQuatGetW
  = FunctionNames<For<const glm::qua<float> &>(&oxygen::scripting::api::math::GetW)> {
      .name = "w",
      .full_name = "Quat.w",
      .parameters = { "self" },
      .comment = "The part that is along no axis.",
    };

inline constexpr auto kMathMat4Identity
  = FunctionNames<&oxygen::scripting::api::math::Mat4Identity> {
      .name = "mat4_identity",
      .full_name = "oxygen.math.mat4_identity",
      .parameters = {  },
      .comment = "A matrix that changes nothing.",
    };

inline constexpr auto kMathMat4Trs
  = FunctionNames<&oxygen::scripting::api::math::Mat4Trs> {
      .name = "mat4_trs",
      .full_name = "oxygen.math.mat4_trs",
      .parameters = { "translation", "rotation", "scale" },
      .comment = "A matrix that scales, then turns, then moves. What is left out changes nothing.",
    };

inline constexpr auto kMathMat4Mul
  = FunctionNames<&oxygen::scripting::api::math::Mat4Mul> {
      .name = "mat4_mul",
      .full_name = "Mat4.__mul",
      .parameters = { "a", "b" },
      .comment = "The matrix that does `b` and then `a`.",
    };

inline constexpr auto kMathMat4TransformPoint
  = FunctionNames<&oxygen::scripting::api::math::Mat4TransformPoint> {
      .name = "mat4_transform_point",
      .full_name = "oxygen.math.mat4_transform_point",
      .parameters = { "m", "point" },
      .comment = "Where a matrix brings a point.",
    };

inline constexpr auto kMathMat4TransformDirection
  = FunctionNames<&oxygen::scripting::api::math::Mat4TransformDirection> {
      .name = "mat4_transform_direction",
      .full_name = "oxygen.math.mat4_transform_direction",
      .parameters = { "m", "direction" },
      .comment = "Where a matrix turns a direction. It is not moved.",
    };

inline constexpr auto kMathMat4LookAtRh
  = FunctionNames<&oxygen::scripting::api::math::Mat4LookAtRh> {
      .name = "mat4_look_at_rh",
      .full_name = "oxygen.math.mat4_look_at_rh",
      .parameters = { "eye", "target", "up" },
      .comment = "The view of a camera at `eye` that looks at `target`. Without `up`, it is the one of the world.",
    };

//! What `Math.h` declares.
struct CoreMath {
  static constexpr const char* kPath = "math";
  static constexpr auto kMembers = std::tuple {
    Function<kMathNormalizeAngleRad> {},
    Function<kMathNormalizeAngleDeg> {},
    LuauFunction<kMathIsFinite> {},
    Function<kMathNearEqual> {},
    Function<kMathVec4> {},
    Property<kMathVec4GetX> {},
    Property<kMathVec4GetY> {},
    Property<kMathVec4GetZ> {},
    Property<kMathVec4GetW> {},
    Function<kMathQuat> {},
    Function<kMathQuatNormalize> {},
    Operator<kMathQuatMul, Quat> { "__mul" },
    Operator<kMathQuatNegate, glm::qua<float>> { "__unm" },
    Function<kMathQuatFromEulerXyz> {},
    Function<kMathEulerXyzFromQuat> {},
    Property<kMathQuatGetX> {},
    Property<kMathQuatGetY> {},
    Property<kMathQuatGetZ> {},
    Property<kMathQuatGetW> {},
    Function<kMathMat4Identity> {},
    Function<kMathMat4Trs> {},
    Operator<kMathMat4Mul, Mat4> { "__mul" },
    Function<kMathMat4TransformPoint> {},
    Function<kMathMat4TransformDirection> {},
    Function<kMathMat4LookAtRh> {},
  };
};

} // namespace oxygen::scripting::api
