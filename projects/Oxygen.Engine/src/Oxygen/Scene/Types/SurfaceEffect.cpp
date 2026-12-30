//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>

#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Internal/SettingsRules.h>
#include <Oxygen/Scene/Types/SurfaceEffect.h>

namespace oxygen::scene {

auto ValidateEffect(const SurfaceEffect& effect) -> std::optional<EditError>
{
  using internal::kNotNegative;
  using internal::kUnit;
  using internal::SettingsRule;

  if (!SettingsRule { "tint", effect.tint, kUnit }.holds) {
    return EditError {
      .field = "tint",
      .message = "each part must be from 0 to 1",
    };
  }
  if (!SettingsRule { "opacity", effect.opacity, kUnit }.holds) {
    return EditError {
      .field = "opacity",
      .message = "must be from 0 to 1",
    };
  }
  if (!SettingsRule { "glow", effect.glow, kNotNegative }.holds) {
    return EditError {
      .field = "glow",
      .message = "each part must be 0 or more",
    };
  }
  return std::nullopt;
}

} // namespace oxygen::scene
