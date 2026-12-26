//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Light/LightValidation.h>

namespace oxygen::scene::detail {

//! The settings of a light component: everybody reads them, and only an
//! interface of the node sets them.
template <typename SettingsT> class LightSettingsOwner {
public:
  using Settings = SettingsT;
  using Change = LightChange;

  [[nodiscard]] auto GetSettings() const noexcept -> const Settings&
  {
    return settings_;
  }

  //! The settings that all kinds of light have.
  [[nodiscard]] auto Common() const noexcept -> const CommonLightProperties&
  {
    return settings_.common;
  }

  //! Takes over all settings, or none when they are not valid together.
  auto Set(WriteKey /*key*/, const Settings& settings)
    -> WriteResult<LightChange>
  {
    if (settings == settings_) {
      return WriteResult<LightChange>::Same();
    }
    if (auto error = ValidateLight(settings)) {
      return WriteResult<LightChange>::Refused(*std::move(error));
    }
    settings_ = settings;
    return WriteResult<LightChange>::Changed();
  }

protected:
  LightSettingsOwner() = default;
  explicit LightSettingsOwner(const Settings& settings)
    : settings_(settings)
  {
  }
  ~LightSettingsOwner() = default;

  OXYGEN_DEFAULT_COPYABLE(LightSettingsOwner)
  OXYGEN_DEFAULT_MOVABLE(LightSettingsOwner)

private:
  Settings settings_ {};
};

} // namespace oxygen::scene::detail
