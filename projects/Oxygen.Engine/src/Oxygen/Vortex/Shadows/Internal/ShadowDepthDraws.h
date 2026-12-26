//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <vector>

#include <Oxygen/Graphics/Common/PipelineState.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Vortex/Internal/MeshRasterState.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/IndirectListBuilder.h>

namespace oxygen::vortex::shadows::internal {

//! What a draw into a shadow map reads its place from.
enum class ShadowDepthSource : std::uint8_t {
  kCascade, //!< The constants of the pass name one cascade.
  kSides, //!< Each draw has a pair, which names its side.
};

//! The pipeline that draws casters of `raster_state` into `surface`.
[[nodiscard]] auto MakeShadowDepthPipeline(const graphics::TextureDesc& surface,
  const vortex::internal::MeshRasterState& raster_state,
  ShadowDepthSource source) -> graphics::GraphicsPipelineDesc;

//! Every draw of the scene that casts shadows, in draw order.
[[nodiscard]] auto CollectShadowCasters(
  const PreparedSceneFrame& prepared_scene)
  -> std::vector<occlusion::internal::IndirectDrawCandidate>;

} // namespace oxygen::vortex::shadows::internal
