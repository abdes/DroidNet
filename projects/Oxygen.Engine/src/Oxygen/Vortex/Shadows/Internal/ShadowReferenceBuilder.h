//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <expected>

#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex {
struct FrameLightSelection;
struct ShadowFrameData;

namespace shadows::internal {

  //! Makes a reference for each directional light, from the records that are
  //! really there.
  OXGN_VRTX_NDAPI auto BuildDirectionalShadowReferences(
    const FrameLightSelection& selection, ShadowFrameData& data)
    -> std::expected<void, LightingPreparationFailure>;

} // namespace shadows::internal
} // namespace oxygen::vortex
