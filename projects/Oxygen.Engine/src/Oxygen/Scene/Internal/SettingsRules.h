//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Data/Schema/PropertyRange.h>
#include <Oxygen/Scene/EditError.h>

namespace oxygen::scene::internal {

using FloatRange = data::schema::PropertyRange<float>;

inline constexpr auto kFinite = FloatRange {};
inline constexpr auto kNotNegative = FloatRange { .min = 0.0F };
inline constexpr auto kPositive
  = FloatRange { .min = 0.0F, .min_exclusive = true };
inline constexpr auto kUnit = FloatRange { .min = 0.0F, .max = 1.0F };

//! One setting, and whether it has a valid value.
struct SettingsRule {
  std::string_view field;
  bool holds;

  SettingsRule(const std::string_view name, const bool is_valid)
    : field(name)
    , holds(is_valid)
  {
  }
  template <typename T>
  SettingsRule(const std::string_view name, const T value,
    const data::schema::PropertyRange<T>& range)
    : SettingsRule(name, range.Contains(value))
  {
  }
  SettingsRule(
    const std::string_view name, const Vec3& value, const FloatRange& range)
    : SettingsRule(name,
        range.Contains(value.x) && range.Contains(value.y)
          && range.Contains(value.z))
  {
  }
};

//! An error for the first rule that does not hold.
inline auto CheckRules(const std::initializer_list<SettingsRule> rules)
  -> std::optional<EditError>
{
  for (const auto& rule : rules) {
    if (!rule.holds) {
      return EditError {
        .field = std::string(rule.field),
        .message = "The value is out of its range",
      };
    }
  }
  return std::nullopt;
}

} // namespace oxygen::scene::internal
