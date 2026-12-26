//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>

#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene {

struct DirectionalLightSettings;
struct PointLightSettings;
struct SpotLightSettings;

//! Why these settings are not valid together; empty when they are.
/*!
 Whether another light of a scene has the same atmosphere slot is for the
 interface of the node to say, which knows the scene.
*/
OXGN_SCN_NDAPI auto ValidateLight(const DirectionalLightSettings& light)
  -> std::optional<EditError>;
OXGN_SCN_NDAPI auto ValidateLight(const PointLightSettings& light)
  -> std::optional<EditError>;
OXGN_SCN_NDAPI auto ValidateLight(const SpotLightSettings& light)
  -> std::optional<EditError>;

} // namespace oxygen::scene
