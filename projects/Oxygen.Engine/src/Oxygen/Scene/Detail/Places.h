//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Scene/Types/WorldPlace.h>

namespace oxygen::scene::detail {

//! Where something is in the world that stands at `local` below `parent`. All
//! places in the world are computed with this.
[[nodiscard]] auto ToWorld(const WorldPlace& parent, const LocalPlace& local)
  -> WorldPlace;

//! The reverse: how something has to stand below `parent` to be at a place in
//! the world. A scale of zero cannot be undone, and is left out.
[[nodiscard]] auto ToLocal(const WorldPlace& parent, const WorldPlace& world)
  -> LocalPlace;

//! A place on the way from one to another: at 0 the first, at 1 the second. It
//! turns the shorter way.
[[nodiscard]] auto Between(
  const LocalPlace& from, const LocalPlace& to, float part) -> LocalPlace;

} // namespace oxygen::scene::detail
