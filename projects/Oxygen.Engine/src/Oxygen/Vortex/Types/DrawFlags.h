//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

namespace oxygen::vortex {

//! What shaders need to know of a draw besides its passes.
enum class DrawPrimitiveFlagBits : uint32_t {
  kNone = 0U,
  kStaticShadowCaster = 1U << 0U,
  kDisableShadowReception = 1U << 2U,
};

} // namespace oxygen::vortex
