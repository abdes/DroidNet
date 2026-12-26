//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex::resources {

//! What a residency has on the GPU, and how much work it had with it.
/*!
 The same for textures, materials and meshes, so that they can be compared. The
 first four numbers are of now, and the others count from the start: the
 difference between two frames is what happened in between.
*/
struct ResidencyStats {
  std::size_t ready { 0U };
  std::size_t coming { 0U }; //!< Loaded, sent, or about to be sent.
  std::size_t failed { 0U };
  //! Video memory for the content of all of them.
  std::uint64_t bytes { 0U };

  //! Places that it needed at most at a time.
  std::size_t most { 0U };
  std::uint64_t added { 0U };
  std::uint64_t evicted { 0U };
  std::uint64_t sent_bytes { 0U };

  OXGN_VRTX_API auto operator+=(const ResidencyStats& other) -> ResidencyStats&;
};

OXGN_VRTX_NDAPI auto to_string(const ResidencyStats& stats) -> std::string;

} // namespace oxygen::vortex::resources
