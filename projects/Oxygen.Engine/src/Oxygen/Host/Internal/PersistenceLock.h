//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <filesystem>
#include <memory>
#include <system_error>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Host/api_export.h>

namespace oxygen::host {

//! Exclusive claim on a folder of saved state, held across processes.
/*!
 The first instance of an application to run owns its saved state (console
 variables, console history, settings). Another instance that finds the
 claim taken runs without saving, so it cannot overwrite the owner's
 changes with its own stale copy. The operating system drops the claim when
 the owning process exits, even if it is killed.
*/
class PersistenceLock final {
public:
  //! Tries to claim `folder`; `IsOwner()` tells whether it succeeded.
  OXGN_HOST_API explicit PersistenceLock(const std::filesystem::path& folder);
  OXGN_HOST_API ~PersistenceLock();

  OXYGEN_MAKE_NON_COPYABLE(PersistenceLock)
  OXYGEN_MAKE_NON_MOVABLE(PersistenceLock)

  [[nodiscard]] auto IsOwner() const noexcept -> bool
  {
    return handle_ != nullptr;
  }

  //! Returns why the claim failed, or no error when this instance owns it.
  //! `std::errc::device_or_resource_busy` means that another instance does; any
  //! other error, that the folder cannot be written.
  [[nodiscard]] auto Problem() const noexcept -> const std::error_code&
  {
    return problem_;
  }

private:
  struct Handle;
  std::unique_ptr<Handle> handle_;
  std::error_code problem_;
};

} // namespace oxygen::host
