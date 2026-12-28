//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Console/Completion.h>

namespace oxygen::console {

//! Steps through completions, round and round.
/*!
 What it returns is null when there are no candidates, and valid until the next
 `Begin`.
*/
class CompletionCycle final {
public:
  //! Starts at the first of `candidates`.
  auto Begin(std::vector<CompletionCandidate> candidates) -> void;

  [[nodiscard]] auto Current() const -> observer_ptr<const CompletionCandidate>;
  auto Next() -> observer_ptr<const CompletionCandidate>;
  auto Previous() -> observer_ptr<const CompletionCandidate>;

private:
  std::vector<CompletionCandidate> candidates_;
  std::size_t index_ { 0U };
};

} // namespace oxygen::console
