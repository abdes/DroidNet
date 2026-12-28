//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Console/Completion.h>
#include <Oxygen/Console/Internal/CompletionCycle.h>

namespace oxygen::console {

auto CompletionCycle::Begin(std::vector<CompletionCandidate> candidates) -> void
{
  candidates_ = std::move(candidates);
  index_ = 0U;
}

auto CompletionCycle::Current() const -> observer_ptr<const CompletionCandidate>
{
  if (candidates_.empty()) {
    return {};
  }
  return make_observer(&candidates_[index_]);
}

auto CompletionCycle::Next() -> observer_ptr<const CompletionCandidate>
{
  if (!candidates_.empty()) {
    index_ = (index_ + 1U) % candidates_.size();
  }
  return Current();
}

auto CompletionCycle::Previous() -> observer_ptr<const CompletionCandidate>
{
  if (!candidates_.empty()) {
    index_ = (index_ + candidates_.size() - 1U) % candidates_.size();
  }
  return Current();
}

} // namespace oxygen::console
