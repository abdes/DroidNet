//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>

#include <Oxygen/Player/TimelineScale.h>

namespace oxygen::player {

namespace {

  //! How much of the line each end has at most.
  constexpr auto kEnd = 0.15;

  //! Where `value` lies when the first range becomes the second one.
  auto Map(const double value, const double from, const double to,
    const double new_from, const double new_to) -> double
  {
    return to <= from
      ? new_from
      : new_from + ((value - from) / (to - from) * (new_to - new_from));
  }

} // namespace

/*!
 An end grows from nothing to its full size while the first `wide.length` pass
 into it. So it is not there all at once, and nothing jumps.
*/
TimelineScale::TimelineScale(
  const double total, const double present, const Wide wide)
  : total_(std::max(total, 0.0))
  , to_(total_)
{
  if (total_ <= wide.length || wide.length <= 0.0) {
    return;
  }
  from_ = std::clamp(present - wide.passed, 0.0, total_ - wide.length);
  to_ = from_ + wide.length;
  part_from_ = kEnd * std::min(1.0, from_ / wide.length);
  part_to_ = 1.0 - (kEnd * std::min(1.0, (total_ - to_) / wide.length));
}

auto TimelineScale::PartOf(const double moment) const -> double
{
  const auto at = std::clamp(moment, 0.0, total_);
  if (at < from_) {
    return Map(at, 0.0, from_, 0.0, part_from_);
  }
  if (at > to_) {
    return Map(at, to_, total_, part_to_, 1.0);
  }
  return Map(at, from_, to_, part_from_, part_to_);
}

auto TimelineScale::MomentAt(const double part) const -> double
{
  const auto at = std::clamp(part, 0.0, 1.0);
  if (at < part_from_) {
    return Map(at, 0.0, part_from_, 0.0, from_);
  }
  if (at > part_to_) {
    return Map(at, part_to_, 1.0, to_, total_);
  }
  return Map(at, part_from_, part_to_, from_, to_);
}

} // namespace oxygen::player
