//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <utility>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Scene/Detail/WriteKey.h>

namespace oxygen::scene::detail {

//! The settings of a component: everybody reads them, and only an interface of
//! the node sets them.
/*!
 Beside `SettingsT` there is a function `ValidateSettings` that says why
 settings are not valid together.

 @tparam ChangeT What the scene notes when they are others, or `NotNoted`.
*/
template <typename SettingsT, typename ChangeT> class SettingsOwner {
public:
  using Settings = SettingsT;
  using Change = ChangeT;

  [[nodiscard]] auto GetSettings() const noexcept -> const Settings&
  {
    return settings_;
  }

  //! Takes over all settings, or none when they are not valid together.
  auto Set(WriteKey /*key*/, const Settings& settings) -> WriteResult<Change>
  {
    if (settings == settings_) {
      return WriteResult<Change>::Same();
    }
    if (auto error = ValidateSettings(settings)) {
      return WriteResult<Change>::Refused(*std::move(error));
    }
    settings_ = settings;
    return WriteResult<Change>::Changed();
  }

protected:
  SettingsOwner() = default;
  explicit SettingsOwner(const Settings& settings)
    : settings_(settings)
  {
  }
  ~SettingsOwner() = default;

  OXYGEN_DEFAULT_COPYABLE(SettingsOwner)
  OXYGEN_DEFAULT_MOVABLE(SettingsOwner)

private:
  Settings settings_ {};
};

} // namespace oxygen::scene::detail
