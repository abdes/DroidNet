//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/EnvironmentSystem.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene::environment {

struct BackgroundSettings {
  bool enabled = true;
  //! Linear SDR RGB, from 0 to 1.
  Vec3 color_rgb { 0.0F };

  auto operator==(const BackgroundSettings&) const -> bool = default;
};

OXGN_SCN_NDAPI auto ValidateSettings(const BackgroundSettings& settings)
  -> std::optional<EditError>;

//! A solid background behind the scene.
/*!
 Exposure and tone mapping do not change it. An enabled procedural atmosphere
 takes precedence. It gives no light and no reflections.
*/
class Background final
  : public EnvironmentSystem<Background, BackgroundSettings> {
  OXYGEN_COMPONENT(Background)

public:
  Background() = default;
  explicit Background(const BackgroundSettings& settings)
    : EnvironmentSystem(settings)
  {
  }

  ~Background() override = default;

  OXYGEN_MAKE_NON_COPYABLE(Background)
  OXYGEN_MAKE_NON_MOVABLE(Background)

  [[nodiscard]] auto GetColorRgb() const noexcept -> const Vec3&
  {
    return GetSettings().color_rgb;
  }
};

} // namespace oxygen::scene::environment
