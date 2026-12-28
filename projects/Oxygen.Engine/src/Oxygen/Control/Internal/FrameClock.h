//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/ParkingLot.h>

namespace oxygen::control::internal {

//! The frame being run, and a way to wait for the next one.
class FrameClock final {
public:
  //! Begins `frame`, and wakes whoever waits for it.
  auto Advance(const frame::SequenceNumber frame) -> void
  {
    frame_ = frame;
    start_.UnParkAll();
  }

  [[nodiscard]] auto Frame() const noexcept -> frame::SequenceNumber
  {
    return frame_;
  }

  //! Completes at the next frame start.
  [[nodiscard]] auto Next() -> co::Co<> { co_await start_.Park(); }

private:
  frame::SequenceNumber frame_;
  co::ParkingLot start_;
};

} // namespace oxygen::control::internal
