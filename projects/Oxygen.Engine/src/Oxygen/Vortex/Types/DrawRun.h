//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Vortex/Types/PassMask.h>

namespace oxygen::vortex {

//! What of the passes of a draw decides which pipeline draws it.
[[nodiscard]] inline auto PipelineStateOf(const PassMask passes) -> PassMask
{
  auto state = PassMask {};
  for (const auto bit : {
         PassMaskBit::kMasked,
         PassMaskBit::kDoubleSided,
         PassMaskBit::kReverseWinding,
       }) {
    if (passes.IsSet(bit)) {
      state.Set(bit);
    }
  }
  return state;
}

//! A draw, and what decides which pipeline draws it.
struct DrawWithState {
  std::uint32_t draw_index { 0U };
  PassMask state; //!< As from `PipelineStateOf`.

  auto operator==(const DrawWithState&) const -> bool = default;
};

//! Draws that need the same pipeline, one after the other in a list.
struct DrawRun {
  //! Has a `DrawIndex` for each draw.
  ShaderVisibleIndex list { kInvalidShaderVisibleIndex };
  std::uint32_t first { 0U }; //!< Where the run starts in its list.
  std::uint32_t count { 0U };
  PassMask state; //!< As from `PipelineStateOf`.

  auto operator==(const DrawRun&) const -> bool = default;
};

} // namespace oxygen::vortex
