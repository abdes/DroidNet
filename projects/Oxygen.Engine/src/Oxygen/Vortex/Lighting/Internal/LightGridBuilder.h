//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <expected>
#include <vector>

#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Vortex/Lighting/Types/DirectionalLightForwardData.h>
#include <Oxygen/Vortex/Lighting/Types/FrameLightingInputs.h>
#include <Oxygen/Vortex/Lighting/Types/LightGridMetadata.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/Lighting/Types/LocalLightTables.h>
#include <Oxygen/Vortex/Types/LightingFrameBindings.h>

namespace oxygen::vortex::lighting::internal {

struct BuiltLightGridView {
  ViewId view_id { kInvalidViewId };
  LightingFrameBindings bindings {};
  LightGridMetadata metadata {};
  glm::mat4 view_matrix { 1.0F };
  glm::mat4 projection { 1.0F };
  glm::mat4 inverse_projection { 1.0F };
};

struct BuiltLightGridFrame {
  std::vector<DirectionalLightForwardData> directional_lights;
  LocalLightTables local_lights;
  std::vector<BuiltLightGridView> per_view;
  std::uint64_t selection_epoch { 0U };
};

class LightGridBuilder {
public:
  struct BuildStats {
    frame::SequenceNumber frame_sequence { 0U };
    frame::Slot frame_slot { frame::kInvalidSlot };
    std::uint32_t build_count { 0U };
    std::uint32_t published_view_count { 0U };
    std::uint32_t directional_light_count { 0U };
    std::uint32_t local_light_count { 0U };
    std::uint64_t selection_epoch { 0U };
  };

  auto OnFrameStart(frame::SequenceNumber sequence, frame::Slot slot) -> void;
  [[nodiscard]] auto Build(
    const FrameLightingInputs& inputs, const LocalLightTables& local_lights)
    -> std::expected<BuiltLightGridFrame, LightingPreparationFailure>;
  [[nodiscard]] auto GetLastBuildStats() const noexcept -> const BuildStats&
  {
    return last_build_stats_;
  }

private:
  BuildStats last_build_stats_ {};
};

} // namespace oxygen::vortex::lighting::internal
