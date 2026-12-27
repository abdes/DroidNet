//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Scene/Detail/SettingsOwner.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/Types/Revisions.h>

namespace oxygen::scene::detail {

//! The settings of a camera component.
template <typename SettingsT>
class CameraSettingsOwner : public SettingsOwner<SettingsT, NotNoted> {
public:
  //! Another one when the camera is at a place without having moved there. The
  //! last pictures do not fit then.
  [[nodiscard]] auto GetStartRevision() const noexcept -> StartRevision
  {
    return start_revision_;
  }
  //! For the update of the scene, which counts.
  auto SetStartRevision(WriteKey /*key*/, const StartRevision revision) noexcept
    -> void
  {
    start_revision_ = revision;
  }

protected:
  using SettingsOwner<SettingsT, NotNoted>::SettingsOwner;

private:
  StartRevision start_revision_;
};

} // namespace oxygen::scene::detail
