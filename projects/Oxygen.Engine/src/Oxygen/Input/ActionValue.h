//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cmath>
#include <cstdint>
#include <string_view>
#include <type_traits>
#include <variant>

#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Input/api_export.h>

namespace oxygen::input {

enum class ActionValueType : uint8_t {
// NOLINTNEXTLINE(*-macro-*)
#define OXNPUT_ACTION_VALUE_TYPE(name, value) name = value,
#include <Oxygen/Core/Meta/Input/ActionValue.inc>
#undef OXNPUT_ACTION_VALUE_TYPE // NOLINT
};

OXGN_NPUT_NDAPI auto to_string(ActionValueType value) noexcept
  -> std::string_view;

class ActionValue {
public:
  ActionValue() = default;

  explicit ActionValue(bool value)
    : value_(value)
  {
  }
  explicit ActionValue(Axis1D value)
    : value_(value)
  {
  }
  explicit ActionValue(Axis2D value)
    : value_(value)
  {
  }

  void Set(bool value) { value_ = value; }
  void Set(Axis1D value) { value_ = value; }
  void Set(Axis2D value) { value_ = value; }

  // Update with a boolean: set concrete representation accordingly.
  void Update(bool update)
  {
    std::visit(
      [&](auto& cur) noexcept -> void {
        using T = std::remove_cvref_t<decltype(cur)>;
        if constexpr (std::is_same_v<T, bool>) {
          cur = update;
        } else if constexpr (std::is_same_v<T, Axis1D>
          || std::is_same_v<T, Axis2D>) {
          cur.x = update ? 1.0F : 0.0F;
        }
      },
      value_);
  }

  // Update from Axis1D: translate into the concrete type stored in the variant.
  void Update(const Axis1D& update)
  {
    std::visit(
      [&](auto& cur) noexcept -> void {
        using T = std::remove_cvref_t<decltype(cur)>;
        if constexpr (std::is_same_v<T, bool>) {
          cur = (std::abs(update.x) > 0.0F);
        } else if constexpr (std::is_same_v<T, Axis1D>
          || std::is_same_v<T, Axis2D>) {
          cur.x = update.x;
        }
      },
      value_);
  }

  // Update from Axis2D: translate into the concrete type stored in the variant.
  void Update(const Axis2D& update)
  {
    std::visit(
      [&](auto& cur) noexcept -> void {
        using T = std::remove_cvref_t<decltype(cur)>;
        if constexpr (std::is_same_v<T, bool>) {
          cur = (std::abs(update.x) > 0.0F || std::abs(update.y) > 0.0F);
        } else if constexpr (std::is_same_v<T, Axis1D>) {
          cur.x = update.x;
        } else if constexpr (std::is_same_v<T, Axis2D>) {
          cur.x = update.x;
          cur.y = update.y;
        }
      },
      value_);
  }

  template <typename T> [[nodiscard]] auto GetAs() const -> const T&
  {
    return std::get<T>(value_);
  }

  //! The type of the value it holds, which selects the `GetAs` type.
  [[nodiscard]] auto GetType() const noexcept -> ActionValueType
  {
    if (std::holds_alternative<bool>(value_)) {
      return ActionValueType::kBool;
    }
    return std::holds_alternative<Axis1D>(value_) ? ActionValueType::kAxis1D
                                                  : ActionValueType::kAxis2D;
  }

  //! Whether a component is at the threshold or beyond it. What is zero is
  //! never actuated.
  [[nodiscard]] auto IsActuated(float threshold) const -> bool
  {
    const auto reaches = [threshold](const float component) -> bool {
      return component != 0.0F && std::abs(component) >= threshold;
    };
    return std::visit(
      [&](const auto& cur) noexcept -> bool {
        using T = std::remove_cvref_t<decltype(cur)>;
        if constexpr (std::is_same_v<T, bool>) {
          return reaches(cur ? 1.0F : 0.0F);
        } else if constexpr (std::is_same_v<T, Axis1D>) {
          return reaches(cur.x);
        } else /* Axis2D */ {
          return reaches(cur.x) || reaches(cur.y);
        }
      },
      value_);
  }

private:
  using ValueType = std::variant<bool, Axis1D, Axis2D>;
  // Default to false to keep a well-defined initial state.
  ValueType value_ { false };
};

} // namespace oxygen::input
