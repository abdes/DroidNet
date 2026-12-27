//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Graphics/Common/PipelineState.h>
#include <Oxygen/Vortex/Types/PassMask.h>

namespace oxygen::vortex::internal {

//! Per-draw mesh pipeline state shared by color, depth, velocity, and shadows.
struct MeshRasterState {
  bool alpha_test { false };
  bool double_sided { false };
  bool reverse_winding { false };

  auto operator==(const MeshRasterState&) const -> bool = default;

  [[nodiscard]] auto Rasterizer() const -> graphics::RasterizerStateDesc
  {
    return {
      .cull_mode
      = double_sided ? graphics::CullMode::kNone : graphics::CullMode::kBack,
      // Even without culling, SV_IsFrontFace must describe the authored
      // exterior so double-sided lighting reverses the correct surface normal.
      .front_counter_clockwise = !reverse_winding,
    };
  }
};

[[nodiscard]] inline auto RasterStateOf(const PassMask passes)
  -> MeshRasterState
{
  return {
    .alpha_test = passes.IsSet(PassMaskBit::kMasked),
    .double_sided = passes.IsSet(PassMaskBit::kDoubleSided),
    .reverse_winding = passes.IsSet(PassMaskBit::kReverseWinding),
  };
}

} // namespace oxygen::vortex::internal
