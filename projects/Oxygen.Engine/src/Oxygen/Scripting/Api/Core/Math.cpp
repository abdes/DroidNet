//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cmath>
#include <concepts>
#include <optional>
#include <span>
#include <variant>

#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <lua.h>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scripting/Api/Core/Generated.Math.h>
#include <Oxygen/Scripting/Api/Core/Handles.h>
#include <Oxygen/Scripting/Api/Core/Math.h>
#include <Oxygen/Scripting/Bindings/Bridge/Mistakes.h>
#include <Oxygen/Scripting/Bindings/Bridge/StackValue.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::math {

namespace {

  namespace bridge = bindings::bridge;

  //! The numbers of which a value is made.
  auto PartsOf(const float& number) -> std::span<const float>
  {
    return { &number, 1 };
  }
  template <typename Value>
  auto PartsOf(const Value& value) -> std::span<const float>
  {
    return { glm::value_ptr(value), sizeof(Value) / sizeof(float) };
  }

  auto AreFinite(const std::span<const float> parts) -> bool
  {
    return std::ranges::all_of(
      parts, [](const float part) -> bool { return std::isfinite(part); });
  }

  auto TryIsFinite(lua_State* state) -> bool
  {
    const auto value = bridge::StackValue { state, 1 };
    const auto answer = [state](const bool is_finite) -> bool {
      lua_pushboolean(state, is_finite ? 1 : 0);
      return true;
    };
    if (value.Is(LUA_TNUMBER)) {
      return answer(std::isfinite(value.Number()));
    }
    if (value.Is(LUA_TVECTOR)) {
      return answer(AreFinite({ lua_tovector(state, 1), 3 }));
    }
    if (const auto vec4 = bridge::Handle<oxygen::Vec4>::Find(value)) {
      return answer(AreFinite(PartsOf(*vec4)));
    }
    if (const auto quat = bridge::Handle<oxygen::Quat>::Find(value)) {
      return answer(AreFinite(PartsOf(*quat)));
    }
    if (const auto mat4 = bridge::Handle<oxygen::Mat4>::Find(value)) {
      return answer(AreFinite(PartsOf(*mat4)));
    }
    bridge::PushMistake(state, kMathIsFinite.full_name,
      bridge::Within("value",
        bridge::WrongType(value, "a number, vector, Vec4, Quat or Mat4")));
    return false;
  }

  auto TryQuatMul(lua_State* state) -> bool
  {
    using QuatHandle = bridge::Handle<oxygen::Quat>;
    const auto left = bridge::StackValue { state, 1 };
    const auto right = bridge::StackValue { state, 2 };
    const auto rotation = QuatHandle::Find(left);
    if (rotation == nullptr) {
      bridge::PushMistake(state, kMathQuatMul.full_name,
        bridge::Within("a", bridge::WrongType(left, "a Quat")));
      return false;
    }
    if (const auto other = QuatHandle::Find(right)) {
      QuatHandle::Push(state, *rotation * *other);
      return true;
    }
    if (const auto* const parts = lua_tovector(state, 2)) {
      const auto turned = *rotation * glm::make_vec3(parts);
      lua_pushvector(state, turned.x, turned.y, turned.z);
      return true;
    }
    bridge::PushMistake(state, kMathQuatMul.full_name,
      bridge::Within("b", bridge::WrongType(right, "a Quat or a vector")));
    return false;
  }

} // namespace

//=== Numbers ===-----------------------------------------------------------//

auto NormalizeAngleRad(const Asking& /*now*/, const float radians) -> float
{
  return std::atan2(std::sin(radians), std::cos(radians));
}

auto NormalizeAngleDeg(const Asking& now, const float degrees) -> float
{
  return oxygen::math::RadToDeg
    * NormalizeAngleRad(now, oxygen::math::DegToRad * degrees);
}

auto IsFinite(lua_State* state) -> int
{
  return bridge::Raising<TryIsFinite, 1>(state);
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters): it is symmetric.
auto NearEqual(const Asking& /*now*/, const MathValue& a, const MathValue& b,
  const std::optional<float> epsilon) -> Result<bool, Mistake>
{
  const auto allowed = epsilon.value_or(oxygen::math::Epsilon);
  return std::visit(
    [allowed](const auto& left, const auto& right) -> Result<bool, Mistake> {
      if constexpr (std::same_as<decltype(left), decltype(right)>) {
        return Ok(std::ranges::equal(PartsOf(left), PartsOf(right),
          [allowed](const float one, const float other) -> bool {
            return std::fabs(one - other) <= allowed;
          }));
      } else {
        return Err(Mistake {
          .subject = "b",
          .message = "must have the type of 'a'",
        });
      }
    },
    a, b);
}

//=== Vectors ===-----------------------------------------------------------//

auto Vec4(const Asking& /*now*/, const float x, const float y, const float z,
  const float w) -> oxygen::Vec4
{
  return { x, y, z, w };
}

auto GetX(const Asking& /*now*/, const oxygen::Vec4& self) -> float
{
  return self.x;
}

auto GetY(const Asking& /*now*/, const oxygen::Vec4& self) -> float
{
  return self.y;
}

auto GetZ(const Asking& /*now*/, const oxygen::Vec4& self) -> float
{
  return self.z;
}

auto GetW(const Asking& /*now*/, const oxygen::Vec4& self) -> float
{
  return self.w;
}

//=== Rotations ===---------------------------------------------------------//

auto Quat(const Asking& /*now*/, const float x, const float y, const float z,
  const float w) -> oxygen::Quat
{
  return { w, x, y, z };
}

auto QuatNormalize(const Asking& /*now*/, const oxygen::Quat& q) -> oxygen::Quat
{
  return glm::normalize(q);
}

auto QuatMul(lua_State* state) -> int
{
  return bridge::Raising<TryQuatMul, 1>(state);
}

auto Negate(const Asking& /*now*/, const oxygen::Quat& self) -> oxygen::Quat
{
  return -self;
}

auto QuatFromEulerXyz(const Asking& /*now*/, const float x, const float y,
  const float z) -> oxygen::Quat
{
  return oxygen::Quat { oxygen::Vec3 { x, y, z } };
}

auto EulerXyzFromQuat(const Asking& /*now*/, const oxygen::Quat& q)
  -> oxygen::Vec3
{
  return glm::eulerAngles(q);
}

auto GetX(const Asking& /*now*/, const oxygen::Quat& self) -> float
{
  return self.x;
}

auto GetY(const Asking& /*now*/, const oxygen::Quat& self) -> float
{
  return self.y;
}

auto GetZ(const Asking& /*now*/, const oxygen::Quat& self) -> float
{
  return self.z;
}

auto GetW(const Asking& /*now*/, const oxygen::Quat& self) -> float
{
  return self.w;
}

//=== Matrices ===----------------------------------------------------------//

auto Mat4Identity(const Asking& /*now*/) -> oxygen::Mat4
{
  return oxygen::Mat4 { 1.0F };
}

auto Mat4Trs(const Asking& now, const std::optional<oxygen::Vec3>& translation,
  const std::optional<oxygen::Quat>& rotation,
  const std::optional<oxygen::Vec3>& scale) -> oxygen::Mat4
{
  const auto identity = Mat4Identity(now);
  const auto moved
    = glm::translate(identity, translation.value_or(oxygen::Vec3 { 0.0F }));
  const auto turned = glm::mat4_cast(
    rotation.value_or(oxygen::Quat { 1.0F, 0.0F, 0.0F, 0.0F }));
  const auto scaled
    = glm::scale(identity, scale.value_or(oxygen::Vec3 { 1.0F }));
  return moved * turned * scaled;
}

auto Mat4Mul(const Asking& /*now*/, const oxygen::Mat4& a,
  const oxygen::Mat4& b) -> oxygen::Mat4
{
  return a * b;
}

auto Mat4TransformPoint(const Asking& /*now*/, const oxygen::Mat4& m,
  const oxygen::Vec3& point) -> oxygen::Vec3
{
  return oxygen::Vec3 { m * oxygen::Vec4 { point, 1.0F } };
}

auto Mat4TransformDirection(const Asking& /*now*/, const oxygen::Mat4& m,
  const oxygen::Vec3& direction) -> oxygen::Vec3
{
  return oxygen::Vec3 { m * oxygen::Vec4 { direction, 0.0F } };
}

auto Mat4LookAtRh(const Asking& /*now*/, const oxygen::Vec3& eye,
  const oxygen::Vec3& target, const std::optional<oxygen::Vec3>& up)
  -> oxygen::Mat4
{
  return glm::lookAtRH(eye, target, up.value_or(space::move::Up));
}

} // namespace oxygen::scripting::api::math
