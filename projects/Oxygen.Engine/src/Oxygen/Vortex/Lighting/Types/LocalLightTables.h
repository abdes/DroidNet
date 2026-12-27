//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

#include <Oxygen/Core/Bindless/Types.h>

namespace oxygen::vortex {

//! Where shaders find the point and spot lights of a scene.
struct LocalLightTables {
  ShaderVisibleIndex records { kInvalidShaderVisibleIndex };
  ShaderVisibleIndex active { kInvalidShaderVisibleIndex };
  std::uint32_t active_count { 0U };
  //! The index of each light is below this.
  std::uint32_t row_count { 0U };
};

} // namespace oxygen::vortex
