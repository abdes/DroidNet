//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Scene/Detail/SettingsOwner.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/Light/LightCommon.h>

namespace oxygen::scene::detail {

//! The settings of a light component.
template <typename SettingsT>
class LightSettingsOwner : public SettingsOwner<SettingsT, LightChange> {
public:
  //! The settings that all kinds of light have.
  [[nodiscard]] auto Common() const noexcept -> const CommonLightProperties&
  {
    return this->GetSettings().common;
  }

protected:
  using SettingsOwner<SettingsT, LightChange>::SettingsOwner;
};

} // namespace oxygen::scene::detail
