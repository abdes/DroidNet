//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Scene/Detail/SettingsOwner.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/Types/Revisions.h>

namespace oxygen::scene::detail {

//! The settings of a light component.
template <typename Light, typename SettingsT>
class LightSettingsOwner
  : public SettingsOwner<SettingsT, LightKindChange<Light>> {
  LightSettingsOwner() = default;

public:
  //! The settings that all kinds of light have.
  [[nodiscard]] auto Common() const noexcept -> const CommonLightProperties&
  {
    return this->GetSettings().common;
  }

  [[nodiscard]] auto GetRevision() const noexcept -> LightRevision
  {
    return revision_;
  }
  //! For the update of the scene, which counts.
  auto SetRevision(WriteKey /*key*/, const LightRevision revision) noexcept
    -> void
  {
    revision_ = revision;
  }

protected:
  using SettingsOwner<SettingsT, LightKindChange<Light>>::SettingsOwner;

private:
  LightRevision revision_;
  friend Light;
};

} // namespace oxygen::scene::detail
