//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <vector>

#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Vortex/CompositionView.h>

namespace oxygen::host {

//! The views a host module renders this frame.
struct HostViews {
  std::vector<vortex::CompositionView> views;
  //! The main game view, when there is one.
  std::optional<ViewId> main;
  //! Views that are rendered and not shown in the window.
  std::vector<vortex::CompositionView> offscreen;
};

} // namespace oxygen::host
