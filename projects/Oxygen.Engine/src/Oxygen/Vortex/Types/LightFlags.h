//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

namespace oxygen::vortex {

inline constexpr std::uint32_t kLocalLightFlagCastsShadows = 1U << 0U;
inline constexpr std::uint32_t kLightFlagContactShadows = 1U << 1U;
inline constexpr std::uint32_t kLightRequestFlags
  = kLocalLightFlagCastsShadows | kLightFlagContactShadows;

} // namespace oxygen::vortex
