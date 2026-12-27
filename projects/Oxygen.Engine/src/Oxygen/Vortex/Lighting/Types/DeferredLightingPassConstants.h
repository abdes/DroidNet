//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_uint2.hpp>

namespace oxygen::vortex {

//! What `DeferredLightingCS` needs for one view.
struct alignas(16) DeferredLightingPassConstants {
  //! Of the scene textures, that the view covers.
  glm::uvec2 first_pixel { 0U };
  glm::uvec2 pixel_count { 0U };
  glm::vec2 viewport_origin_px { 0.0F };
  glm::vec2 viewport_extent_px { 0.0F };
  glm::vec2 inverse_texture_extent { 0.0F };
  //! 0 leaves these lights out.
  std::uint32_t directional_lights { 0U };
  std::uint32_t local_lights { 0U };
};

static_assert(std::is_standard_layout_v<DeferredLightingPassConstants>);
static_assert(std::is_trivially_copyable_v<DeferredLightingPassConstants>);
static_assert(sizeof(DeferredLightingPassConstants) == 48U);
static_assert(offsetof(DeferredLightingPassConstants, first_pixel) == 0U);
static_assert(offsetof(DeferredLightingPassConstants, pixel_count) == 8U);
static_assert(
  offsetof(DeferredLightingPassConstants, viewport_origin_px) == 16U);
static_assert(
  offsetof(DeferredLightingPassConstants, viewport_extent_px) == 24U);
static_assert(
  offsetof(DeferredLightingPassConstants, inverse_texture_extent) == 32U);
static_assert(
  offsetof(DeferredLightingPassConstants, directional_lights) == 40U);
static_assert(offsetof(DeferredLightingPassConstants, local_lights) == 44U);

} // namespace oxygen::vortex
