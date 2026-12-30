//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

namespace oxygen::player {

//! Where a moment of a long game lies on a line that is short.
/*!
 The part around the present is wide: some of what has just passed, and more of
 what comes. All that is before it and all that is after it share the two ends
 of the line, and are squeezed. So the line can be used after hours too.

 Everything is on the line at all times, and in its order. When the present
 moves, the wide part moves with it, without a jump. A game that fits into the
 wide part has the same scale everywhere.

 The times have any unit, as long as it is the same one.
*/
class TimelineScale final {
public:
  struct Wide {
    //! How much of the game the wide part has.
    double length { 0.0 };
    //! How much of that has passed already.
    double passed { 0.0 };
  };

  TimelineScale(double total, double present, Wide wide);

  //! From 0 to 1, for a moment from 0 to the total.
  [[nodiscard]] auto PartOf(double moment) const -> double;
  //! The other way round.
  [[nodiscard]] auto MomentAt(double part) const -> double;

  //! Where the wide part begins and ends on the line. They are 0 and 1 when
  //! nothing is squeezed.
  [[nodiscard]] auto WideFrom() const noexcept -> double { return part_from_; }
  [[nodiscard]] auto WideTo() const noexcept -> double { return part_to_; }

private:
  double total_ { 0.0 };
  double from_ { 0.0 };
  double to_ { 0.0 };
  double part_from_ { 0.0 };
  double part_to_ { 1.0 };
};

} // namespace oxygen::player
