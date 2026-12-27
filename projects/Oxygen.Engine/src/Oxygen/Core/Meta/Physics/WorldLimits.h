//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

namespace oxygen::core::meta::physics {

//! What a simulated world has room for. The room is taken when the world is
//! made, so large numbers cost memory in small scenes too.
struct WorldLimits final {
  //! A body more than this cannot be created.
  std::uint32_t max_bodies { 65536U };
  //! Pairs of bodies that are near each other. The simulation overlooks what is
  //! above this, so bodies can fall into each other.
  std::uint32_t max_body_pairs { 65536U };
  //! Pairs of bodies that touch. The same holds above this.
  std::uint32_t max_contacts { 10240U };
  //! Memory for the work of a step. A step that needs more is slower.
  std::uint32_t step_memory_bytes { 10U * 1024U * 1024U };
};

} // namespace oxygen::core::meta::physics
