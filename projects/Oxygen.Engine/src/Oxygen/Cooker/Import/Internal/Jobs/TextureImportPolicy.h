//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string>

#include <Oxygen/Cooker/Import/ImportOptions.h>
#include <Oxygen/Cooker/Import/Internal/Pipelines/TexturePipeline.h>
#include <Oxygen/Cooker/Import/TexturePackingPolicy.h>

namespace oxygen::content::import::detail {

//! Selects the pipeline failure policy from texture tuning settings.
[[nodiscard]] inline auto FailurePolicyForTextureTuning(
  const ImportOptions::TextureTuning& tuning) -> TexturePipeline::FailurePolicy
{
  return tuning.placeholder_on_failure
    ? TexturePipeline::FailurePolicy::kPlaceholder
    : TexturePipeline::FailurePolicy::kStrict;
}

//! Selects the packing policy id: the tuning's, or D3D12 when the tuning is
//! off.
[[nodiscard]] inline auto PackingPolicyForTextureTuning(
  const ImportOptions::TextureTuning& tuning) -> std::string
{
  return tuning.enabled ? tuning.packing_policy_id
                        : std::string(D3D12PackingPolicy::Instance().Id());
}

} // namespace oxygen::content::import::detail
