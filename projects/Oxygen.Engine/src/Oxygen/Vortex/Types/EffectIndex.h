//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <limits>

#include <Oxygen/Base/NamedType.h>

namespace oxygen::vortex {

//! The row of the effect that lies over the material of a draw.
using EffectIndex = NamedType<std::uint32_t, struct EffectIndexTag,
  // clang-format off
  Comparable,
  Printable,
  Hashable>; // clang-format on

inline constexpr EffectIndex kNoEffect {
  std::numeric_limits<std::uint32_t>::max(),
};

} // namespace oxygen::vortex
