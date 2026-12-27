//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

#include <Oxygen/Config/RendererConfig.h>

namespace oxygen::vortex {

//! What can be set about the shadow maps of local lights while a game runs.
struct LocalShadowSettings {
  ShadowQualityTier tier { ShadowQualityTier::kHigh };
  //! No side of a map has more pixels along its edge. A power of two.
  std::uint32_t max_resolution { 2048U };
  //! Sides that are drawn in one frame only for another resolution or LOD: two
  //! point lights, or twelve spots. When the camera moves fast, all others
  //! wait.
  std::uint32_t refined_sides_per_frame { 12U };
  //! Whether casters that never moved are kept in maps of their own.
  bool has_still_maps { true };
};

} // namespace oxygen::vortex
