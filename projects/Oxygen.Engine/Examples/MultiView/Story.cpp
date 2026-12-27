//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <utility>
#include <vector>

#include "MultiView/Story.h"

#include <Oxygen/Base/Logging.h>

namespace oxygen::examples::multiview {

Story::Story(std::vector<Step> steps)
  : steps_(std::move(steps))
{
  CHECK_F(!steps_.empty(), "A story needs a step");
}

auto Story::Begin(const std::size_t step) -> void
{
  current_ = step;
  in_step_ = Seconds { 0.0F };
}

auto Story::Advance(const Seconds step) -> bool
{
  if (held_) {
    if (*held_ == current_ || *held_ >= steps_.size()) {
      return false;
    }
    Begin(*held_);
    return true;
  }
  in_step_ += step;
  if (in_step_ < steps_.at(current_).length) {
    return false;
  }
  Begin((current_ + 1U) % steps_.size());
  return true;
}

} // namespace oxygen::examples::multiview
