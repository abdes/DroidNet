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

//! Where the `ShapeRow` of a shape is. It keeps it as long as it lives.
using ShapeIndex = NamedType<std::uint32_t, struct ShapeIndexTag, Comparable,
  Printable, Hashable>;

inline constexpr ShapeIndex kInvalidShapeIndex {
  std::numeric_limits<std::uint32_t>::max(),
};

} // namespace oxygen::vortex
