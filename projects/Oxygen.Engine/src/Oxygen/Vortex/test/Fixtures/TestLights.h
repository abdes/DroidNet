//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <vector>

#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>

namespace oxygen::vortex::testing {

//! Lights without a scene, for a test that changes them as it likes.
struct TestLights : FrameLightSelection {
  //! They all shine. The index of a light is its place here.
  std::vector<LocalLight> local_lights;
  //! None as long as a test does not count its changes.
  LocalLightsRevision revision;
  //! All of them, as `Local` found them last.
  std::vector<LocalLightIndex> active;

  //! \return They are there until the next call.
  [[nodiscard]] auto Local() -> LocalLights
  {
    active.clear();
    for (auto row = 0U; row < local_lights.size(); ++row) {
      active.emplace_back(row);
    }
    return { .rows = local_lights, .active = active, .revision = revision };
  }
};

} // namespace oxygen::vortex::testing
