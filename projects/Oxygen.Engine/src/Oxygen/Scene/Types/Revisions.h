//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

#include <Oxygen/Base/NamedType.h>

namespace oxygen::scene {

//! Says which state of one system of the environment this is.
/*!
 Whoever makes something from a system keeps this number with it. When the
 scene gives the same one again, what was made is still right. A scene without
 this system, now and before, gives zero.
*/
using EnvironmentRevision = NamedType<std::uint64_t,
  struct EnvironmentRevisionTag, Comparable, Printable, DefaultInitialized>;

} // namespace oxygen::scene
