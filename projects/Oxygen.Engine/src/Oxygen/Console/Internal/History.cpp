//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>

#include <Oxygen/Console/Internal/History.h>

namespace oxygen::console {

History::History(const std::size_t max_entries)
  : max_entries_(std::max<std::size_t>(1U, max_entries))
{
  entries_.reserve(max_entries_);
}

auto History::Push(std::string entry) -> void
{
  if (entry.empty() || (!entries_.empty() && entries_.back() == entry)) {
    return;
  }
  if (entries_.size() >= max_entries_) {
    entries_.erase(entries_.cbegin());
  }
  entries_.push_back(std::move(entry));
}

auto History::Clear() -> void { entries_.clear(); }

} // namespace oxygen::console
