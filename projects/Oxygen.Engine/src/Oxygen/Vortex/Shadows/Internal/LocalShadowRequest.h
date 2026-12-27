//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at <https://opensource.org/licenses/BSD-3-Clause>.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//
#pragma once
#include <array>
#include <cstdint>
#include <variant>
#include <vector>

#include <glm/mat4x4.hpp>

#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Vortex/Shadows/Internal/LocalShadowQuality.h>
#include <Oxygen/Vortex/Shadows/Types/FrameShadowInputs.h>
#include <Oxygen/Vortex/Shadows/Types/Generated.ShadowContracts.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex::shadows::internal {
inline constexpr float kLocalShadowSlopeDepthBiasScale = 3.0F;
enum class LocalShadowDepthContract : std::uint8_t {
  kProjectedLinearReversedV1,
  kCubeRasterReversedV1,
};
//! Immutable depth inputs, independent of view, frame, row and storage.
struct LocalShadowContentKey {
  std::uint64_t scene_generation { 0 };
  scene::NodeHandle light;
  std::uint32_t resolution { 0 };
  Format format { Format::kDepth32 };
  LocalShadowDepthContract contract {
    LocalShadowDepthContract::kProjectedLinearReversedV1,
  };
  std::array<glm::mat4, kCubeLocalShadowFaceCount> matrices {
    glm::mat4(0),
    glm::mat4(0),
    glm::mat4(0),
    glm::mat4(0),
    glm::mat4(0),
    glm::mat4(0),
  };
  glm::vec4 bias { 0 };
  glm::vec4 direction { 0 };
  glm::vec4 position_and_inverse_range { 0 };
  std::vector<std::shared_ptr<const ShadowCasterRecord>> casters;
  std::uint64_t hash { 0 };
  bool reusable { false };
  [[nodiscard]] OXGN_VRTX_API auto operator==(
    const LocalShadowContentKey& other) const -> bool;
};
struct LocalShadowRequest {
  LightIndex light { kInvalidLightIndex };
  float strength { 1 };
  std::vector<std::uint64_t> caster_hash_scratch;
  LocalShadowContentKey content;
  std::variant<ProjectedLocalShadowRecord, CubeLocalShadowRecord> projection;
  [[nodiscard]] auto IsCube() const noexcept -> bool
  {
    return content.contract == LocalShadowDepthContract::kCubeRasterReversedV1;
  }
};
OXGN_VRTX_API auto PrepareLocalShadowRequest(
  const PreparedViewShadowInput& view, const LocalLight& light,
  LightIndex index, LocalShadowQuality quality, LocalShadowRequest& request)
  -> void;
} // namespace oxygen::vortex::shadows::internal
