//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <span>

#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Vortex/Types/DrawRun.h>

namespace oxygen::vortex::upload {
class TransientStructuredBuffer;
} // namespace oxygen::vortex::upload

namespace oxygen::vortex::occlusion::internal {

[[nodiscard]] auto DrawCountOf(std::span<const DrawRun> runs) -> std::uint32_t;

//! Has shaders go over the draws of all runs as if they were in one list, with
//! `ListedRuns.hlsli`.
/*!
 \param buffer Has `ListedRun` entries, and is started for this frame.
 \return Where they are. Invalid when there is no memory for them.
 \pre There is a run, and none is empty.
*/
[[nodiscard]] auto PublishRuns(upload::TransientStructuredBuffer& buffer,
  std::span<const DrawRun> runs) -> ShaderVisibleIndex;

} // namespace oxygen::vortex::occlusion::internal
