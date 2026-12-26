//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

#include <Oxygen/Base/NamedType.h>

namespace oxygen::vortex {

//! Says which state of a texture this is, for whoever made something from the
//! index that shaders use for it. It becomes another one with that index.
//! Zero is none.
using TextureRevision = NamedType<std::uint64_t, struct TextureRevisionTag,
  Comparable, Printable, DefaultInitialized>;

} // namespace oxygen::vortex
