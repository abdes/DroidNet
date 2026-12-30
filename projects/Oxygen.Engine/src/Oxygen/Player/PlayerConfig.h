//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include <Oxygen/Config/PathFinderConfig.h>

namespace oxygen::player {

//! How the player is set up when it starts, whatever it plays.
struct PlayerConfig {
  struct Window {
    enum class Mode : std::uint8_t {
      //! A framed window of `width` by `height`.
      kWindowed,
      //! A frameless window that covers its display.
      kBorderless,
    };

    std::string title { "Oxygen Player" };
    Mode mode { Mode::kWindowed };
    //! Framebuffer size in physical pixels; ignored when borderless.
    std::uint32_t width { 1280U };
    std::uint32_t height { 720U };
  };

  struct Control {
    //! Loopback TCP port; 0 takes an ephemeral one.
    std::uint16_t port { 0U };
    //! Stop when the owning client leaves, or when none connects in time.
    bool exit_when_owner_leaves { false };
  };

  Window window;
  //! Whether the game wants its sessions recorded.
  bool recording { false };
  //! Folders that hold script sources, by mount name. When there are any,
  //! changed scripts are reloaded while the player runs.
  PathFinderConfig::SourceMountTable source_mounts;
  //! The control server to start; none when empty.
  std::optional<Control> control;
};

} // namespace oxygen::player
