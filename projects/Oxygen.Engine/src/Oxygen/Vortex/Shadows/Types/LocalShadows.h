//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <vector>

#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>

namespace oxygen::vortex {

//! How one view reads the shadows of point and spot lights, for tools and
//! tests.
struct LocalShadows {
  std::vector<LightShadowReference> references; //!< At the `LocalLightIndex`.
  //! Those that there are, in the order of the lights.
  std::vector<ProjectedLocalShadowRecord> spots;
  std::vector<CubeLocalShadowRecord> points;
};

} // namespace oxygen::vortex
