//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace oxygen::console {

//! The last lines typed in the console, oldest first.
class History final {
public:
  //! Keeps at most `max_entries` lines, and at least one.
  explicit History(std::size_t max_entries);

  //! Adds a line, and drops the oldest one when full. An empty line, and one
  //! equal to the last, are not added.
  auto Push(std::string entry) -> void;
  auto Clear() -> void;

  [[nodiscard]] auto Entries() const noexcept -> const std::vector<std::string>&
  {
    return entries_;
  }

private:
  std::size_t max_entries_;
  std::vector<std::string> entries_;
};

} // namespace oxygen::console
