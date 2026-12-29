//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <string>

#include <Oxygen/Core/api_export.h>

namespace oxygen {

//! A part of a render target, in pixels, and the depths that it covers.
struct ViewPort {
  //! How far its left edge is from that of the target, in pixels.
  float top_left_x { 0.F };
  //! How far its upper edge is from that of the target, in pixels.
  float top_left_y { 0.F };
  //! How wide it is, in pixels.
  float width { 0.F };
  //! How high it is, in pixels.
  float height { 0.F };
  //! The least depth that is written, from 0.
  float min_depth { 0.F };
  //! The greatest depth that is written, up to 1.
  float max_depth { 1.F };

  [[nodiscard]] auto IsValid() const -> bool
  {
    return top_left_x >= 0.0F && top_left_y >= 0.0F && width > 0.0F
      && height > 0.0F && min_depth >= 0.0F && max_depth <= 1.0F
      && min_depth < max_depth;
  }

  auto operator==(const ViewPort&) const -> bool = default;
};

OXGN_CORE_NDAPI auto to_string(const ViewPort& viewport) -> std::string;

} // namespace oxygen
