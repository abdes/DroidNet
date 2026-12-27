//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <expected>
#include <vector>

#include <Oxygen/Vortex/Lighting/Types/DirectionalLightForwardData.h>
#include <Oxygen/Vortex/Lighting/Types/ForwardLocalLightRecord.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>

namespace oxygen::vortex::lighting::internal {

//! What shaders evaluate of the directional lights, in the same order.
[[nodiscard]] auto ResolveDirectionalLightRecords(
  const FrameLightSelection& input)
  -> std::expected<std::vector<DirectionalLightForwardData>,
    LightingPreparationFailure>;

//! What shaders evaluate of a point or spot light, at its index.
/*!
 \return Why its values cannot be used, when they cannot.
*/
[[nodiscard]] auto ResolveLocalLightRecord(
  const LocalLight& light, LocalLightIndex index)
  -> std::expected<ForwardLocalLightRecord, LightingPreparationError>;

} // namespace oxygen::vortex::lighting::internal
