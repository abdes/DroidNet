//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

#include <Oxygen/Base/NamedType.h>

namespace oxygen::vortex {

//! Says which state of a mesh this is, for whoever made something from its
//! buffers. It becomes another one when the mesh arrives on the GPU, when
//! another mesh takes its place, and when it leaves. Zero is none.
using MeshRevision = NamedType<std::uint64_t, struct MeshRevisionTag,
  Comparable, Printable, DefaultInitialized>;

} // namespace oxygen::vortex
