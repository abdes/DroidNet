//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

#include <Oxygen/Base/NamedType.h>

namespace oxygen::vortex {

//! Says which state of a material this is. It becomes another one when the
//! material is new, when shaders sample another texture for it, and when it
//! leaves. Zero is none.
using MaterialRevision = NamedType<std::uint64_t, struct MaterialRevisionTag,
  Comparable, Printable, DefaultInitialized>;

} // namespace oxygen::vortex
