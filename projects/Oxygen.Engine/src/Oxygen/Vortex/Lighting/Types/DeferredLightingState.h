//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <vector>

#include <Oxygen/Core/Bindless/Types.h>

namespace oxygen::vortex {

//! What the pass for direct light did for the last view.
struct DeferredLightingState {
  bool accumulated_into_scene_color { false };
  //! Lights that the pass offered to each surface; 0 when the view mode leaves
  //! them out.
  std::uint32_t directional_light_count { 0U };
  std::uint32_t local_light_count { 0U };
  bool consumed_directional_shadow_product { false };
  bool directional_shadow_vsm_active { false };
  std::uint32_t directional_shadow_cascade_count { 0U };
  std::vector<ShaderVisibleIndex> directional_shadow_surface_srvs;
  bool consumed_spot_shadow_product { false };
  std::uint32_t spot_shadow_count { 0U };
  ShaderVisibleIndex spot_shadow_surface_srv { kInvalidShaderVisibleIndex };
  bool consumed_point_shadow_product { false };
  std::uint32_t point_shadow_count { 0U };
  ShaderVisibleIndex point_shadow_surface_srv { kInvalidShaderVisibleIndex };
};

} // namespace oxygen::vortex
