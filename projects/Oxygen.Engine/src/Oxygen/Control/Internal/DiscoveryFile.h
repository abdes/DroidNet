//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

#include <Oxygen/Base/Macros.h>

namespace oxygen::control::internal {

//! The version of the protocol, for a client that finds an older server.
inline constexpr int kProtocolVersion = 1;

//! The file that tells clients where this process listens, and its token.
/*!
 It is there from `Publish` until this object goes. Files of processes that no
 longer run are removed when a new one is published: a killed application never
 deletes its own.
*/
class DiscoveryFile final {
public:
  //! What the file says, besides what it finds out about the process itself.
  struct Contents {
    std::string application;
    std::string name;
    std::filesystem::path workspace;
    uint16_t port { 0U };
    std::string token;
  };

  DiscoveryFile() = default;
  ~DiscoveryFile();

  OXYGEN_MAKE_NON_COPYABLE(DiscoveryFile)
  OXYGEN_MAKE_NON_MOVABLE(DiscoveryFile)

  //! Writes the file into `folder`, whole or not at all.
  /*!
   @throw std::system_error when it cannot be written.
  */
  auto Publish(const std::filesystem::path& folder, const Contents& contents)
    -> void;

  //! Where the file is; empty until it is published.
  [[nodiscard]] auto Path() const noexcept -> const std::filesystem::path&
  {
    return path_;
  }

  [[nodiscard]] static auto ProcessId() -> std::int64_t;

private:
  std::filesystem::path path_;
};

} // namespace oxygen::control::internal
