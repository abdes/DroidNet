//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

#include <Oxygen/Base/NamedType.h>

namespace oxygen::scene {

// Each of them says which state of a thing this is. Whoever makes something
// from the thing keeps the number with it: when the scene gives the same one
// again, what was made is still right. The scene counts them in its update.
// Zero is none: the update has not seen the thing yet.

//! Of what is drawn of a shape: its geometry, materials, hidden parts, shadows
//! and LOD policy, and whether it is visible.
using LookRevision = NamedType<std::uint64_t, struct LookRevisionTag,
  Comparable, Printable, DefaultInitialized>;

//! Of where a shape is in the world.
using PlaceRevision = NamedType<std::uint64_t, struct PlaceRevisionTag,
  Comparable, Printable, DefaultInitialized>;

//! Of where a shape or a camera starts anew: it is there without having moved
//! there, so its last place does not count. A camera has none until it does so
//! for the first time.
using StartRevision = NamedType<std::uint64_t, struct StartRevisionTag,
  Comparable, Printable, DefaultInitialized>;

//! Of a light: its settings, its place, and whether it is visible.
using LightRevision = NamedType<std::uint64_t, struct LightRevisionTag,
  Comparable, Printable, DefaultInitialized>;

//! Of one system of the environment.
using EnvironmentRevision = NamedType<std::uint64_t,
  struct EnvironmentRevisionTag, Comparable, Printable, DefaultInitialized>;

//! Of what a person has changed in a scene, and not the game.
using AuthoredRevision = NamedType<std::uint64_t, struct AuthoredRevisionTag,
  Comparable, Printable, DefaultInitialized>;

} // namespace oxygen::scene
