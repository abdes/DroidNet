//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <vector>

#include <glm/vec4.hpp>

namespace oxygen::vortex::sceneprep {

//! A shape or a light that is new, different or gone, and where it was before.
template <typename Index> struct ChangedRow {
  Index index {};
  //! Around it in the world. None when it is new.
  std::optional<glm::vec4> sphere_before;
};

//! What changed of one scene, or of one kind of thing in it, in one frame.
template <typename Index> using ChangedRows = std::vector<ChangedRow<Index>>;

} // namespace oxygen::vortex::sceneprep
