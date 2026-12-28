//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <filesystem>
#include <string>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Player/GameContent.h>
#include <Oxygen/Player/PlayerConfig.h>

namespace oxygen::player {

//! The file that a player starts with: the content to play, and how the player
//! is set up (`oxygen.player-launch.schema.json`).
/*!
 Every call reads the file from disk and validates all of it, so it returns what
 a launcher has written last. Relative paths in the file are resolved against
 its folder.

 On failure, the error is a message for the user that names the file and the
 problem: it cannot be read, is not valid JSON, or does not match the schema.
*/
class LaunchFile final {
public:
  explicit LaunchFile(const std::filesystem::path& path);

  //! Reads what to play. Does not check that the content exists; mounting it
  //! does.
  [[nodiscard]] auto ReadContent() const -> Result<GameContent, std::string>;

  //! Reads how the player is set up. Every source mount must be an existing
  //! folder.
  [[nodiscard]] auto ReadConfig() const -> Result<PlayerConfig, std::string>;

private:
  std::filesystem::path path_;
};

} // namespace oxygen::player
