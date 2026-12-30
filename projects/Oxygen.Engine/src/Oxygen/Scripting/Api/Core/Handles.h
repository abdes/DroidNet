//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <bit>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include <fmt/format.h>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/geometric.hpp>
#include <lua.h>

#include <Oxygen/Base/Uuid.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scripting/Api/Core/App.h>
#include <Oxygen/Scripting/Api/Core/Events.h>
#include <Oxygen/Scripting/Api/Core/Hash.h>
#include <Oxygen/Scripting/Api/Core/Replay.h>
#include <Oxygen/Scripting/Api/Core/Time.h>
#include <Oxygen/Scripting/Bindings/Bridge/Handle.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>

//! \file
//! How scripts hold the types of this module. All of them are values.

namespace oxygen::scripting::bindings::bridge {

//! For a value with a part that is infinite or not a number.
constexpr auto kNotFinite = std::string_view { "must be finite" };

//! Zero times a number is zero, but not for an infinite one, or for one that is
//! none. So one comparison is enough for all parts, in a call that takes a few
//! nanoseconds.
inline auto IsFinite(const Vec4& value) -> bool
{
  return glm::dot(value, Vec4 { 0.0F }) == 0.0F;
}

template <> struct Handle<Vec4> : OwnedHandle<Vec4, kTagVec4> {
  static constexpr const char* kName = "Vec4";
  static constexpr const char* kMetatable = "oxygen.vec4";

  static auto ToText(const Vec4& value) -> std::string
  {
    return fmt::format(
      "Vec4({:f}, {:f}, {:f}, {:f})", value.x, value.y, value.z, value.w);
  }

  static auto Fault(const Vec4& value) -> std::string_view
  {
    return IsFinite(value) ? std::string_view {} : kNotFinite;
  }
};

template <> struct Handle<Quat> : OwnedHandle<Quat, kTagQuat> {
  static constexpr const char* kName = "Quat";
  static constexpr const char* kMetatable = "oxygen.quat";

  static auto ToText(const Quat& value) -> std::string
  {
    return fmt::format(
      "Quat({:f}, {:f}, {:f}, {:f})", value.x, value.y, value.z, value.w);
  }

  //! Four zeros turn nothing to nowhere.
  static auto Fault(const Quat& value) -> std::string_view
  {
    if (!IsFinite(Vec4 { value.x, value.y, value.z, value.w })) {
      return kNotFinite;
    }
    return glm::dot(value, value) > 0.0F
      ? std::string_view {}
      : std::string_view { "must not be zero in all its parts" };
  }
};

template <> struct Handle<Mat4> : OwnedHandle<Mat4, kTagMat4> {
  static constexpr const char* kName = "Mat4";
  static constexpr const char* kMetatable = "oxygen.mat4";

  // NOLINTNEXTLINE(modernize-use-string-view): the others have to make it.
  static auto ToText(const Mat4& /*value*/) -> std::string
  {
    return "Mat4(...)";
  }

  static auto Fault(const Mat4& value) -> std::string_view
  {
    const auto zeros = value * Vec4 { 0.0F };
    return zeros == Vec4 { 0.0F } ? std::string_view {} : kNotFinite;
  }
};

template <> struct Handle<Uuid> : OwnedHandle<Uuid, kTagUuid> {
  static constexpr const char* kName = "Uuid";
  static constexpr const char* kMetatable = "oxygen.uuid";

  static auto PushIdentity(lua_State* state, const Uuid& value) -> void
  {
    const auto bytes = std::as_bytes(std::span(value));
    lua_pushlstring(
      state, reinterpret_cast<const char*>(bytes.data()), bytes.size());
  }

  static auto ToText(const Uuid& value) -> std::string
  {
    return oxygen::to_string(value);
  }
};

template <>
struct Handle<api::hash::Hash> : OwnedHandle<api::hash::Hash, kTagHash> {
  static constexpr const char* kName = "Hash";
  static constexpr const char* kMetatable = "oxygen.hash";

  static auto PushIdentity(lua_State* state, const api::hash::Hash& value)
    -> void
  {
    // Luau keeps the number in the place of an address, and never follows it.
    lua_pushlightuserdata(state, std::bit_cast<void*>(value.Value()));
  }

  static auto ToText(const api::hash::Hash& value) -> std::string
  {
    return std::to_string(value.Value());
  }
};

template <>
struct Handle<api::events::EventConnection>
  : OwnedHandle<api::events::EventConnection, kTagEventConnection> {
  static constexpr const char* kName = "EventConnection";
  static constexpr const char* kMetatable = "oxygen.events.connection";
};

template <> struct Handle<api::Time> : OwnedHandle<api::Time, kTagTime> {
  static constexpr const char* kName = "Time";
  static constexpr const char* kMetatable = "oxygen.time";
};

template <> struct Handle<api::Replay> : OwnedHandle<api::Replay, kTagReplay> {
  static constexpr const char* kName = "Replay";
  static constexpr const char* kMetatable = "oxygen.replay";
};

template <> struct Handle<api::App> : OwnedHandle<api::App, kTagApp> {
  static constexpr const char* kName = "App";
  static constexpr const char* kMetatable = "oxygen.app";
};

} // namespace oxygen::scripting::bindings::bridge
