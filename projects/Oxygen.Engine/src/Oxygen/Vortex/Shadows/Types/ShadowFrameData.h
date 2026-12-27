//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <vector>

#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>

namespace oxygen::vortex {

inline constexpr std::uint32_t kMaxDirectionalCascades = 4U;

//! The maps that a view reads of one kind of local light.
struct LocalShadowSummary {
  std::uint32_t count { 0U };
  //! The texture that has the first of them.
  ShaderVisibleIndex first_surface { kInvalidShaderVisibleIndex };
};

//! What was published of the shadows of one view. How it reads each local light
//! is in `ShadowService::InspectLocalShadows`.
struct ShadowFrameData {
  ShadowFrameBindings bindings {};
  // Routed through the lighting header after shadow publication succeeds.
  ShaderVisibleIndex directional_shadow_map_srv { kInvalidShaderVisibleIndex };
  ShaderVisibleIndex local_shadow_map_srv { kInvalidShaderVisibleIndex };
  std::vector<LightShadowReference> directional_shadow_references;
  //! At the index of each light, whether it shines or not.
  std::uint32_t local_reference_count { 0U };
  LocalShadowSummary spot_maps;
  LocalShadowSummary point_maps;
  std::vector<DirectionalShadowRecord> directional_records;
  std::vector<ShadowCascadeBinding> cascades;
};

} // namespace oxygen::vortex
