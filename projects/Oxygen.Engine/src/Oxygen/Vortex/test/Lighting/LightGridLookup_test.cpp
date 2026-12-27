//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

#include <glm/ext/vector_float2.hpp>

#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Lighting/Types/ClusterLightRange.h>
#include <Oxygen/Vortex/Lighting/Types/LightGridMetadata.h>
#include <Oxygen/Vortex/Types/LightCullingConfig.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/test/Lighting/LightingGpuAbiFixture.h>

namespace oxygen::vortex::testing {
namespace {

  struct alignas(16) GridLookupProbeInput {
    LightGridMetadata grid;
    glm::vec2 screen_position { 0.0F };
    float view_depth { 0.0F };
    std::uint32_t reserved { 0U };
  };

  struct alignas(16) LightIterationProbeInput {
    ClusterLightRange range;
    std::uint32_t local_count { 0U };
    ShaderVisibleIndex active_lights_srv { kInvalidShaderVisibleIndex };
  };

  // Test-input transport mirrors the probe declarations, not the lookup math.
  static_assert(sizeof(GridLookupProbeInput) == 80U);
  static_assert(offsetof(GridLookupProbeInput, screen_position) == 64U);
  static_assert(offsetof(GridLookupProbeInput, view_depth) == 72U);
  static_assert(offsetof(GridLookupProbeInput, reserved) == 76U);
  static_assert(sizeof(LightIterationProbeInput) == 16U);
  static_assert(offsetof(LightIterationProbeInput, local_count) == 8U);
  static_assert(offsetof(LightIterationProbeInput, active_lights_srv) == 12U);

  NOLINT_TEST_F(LightingGpuAbiTest, LookupSubtractsOriginAndKeepsSignedDepth)
  {
    const auto grid = LightGridMetadata {
      .grid_size = { 2U, 1U, 4U },
      .pixel_size_shift = 6U,
      .content_origin_px = { 13.5F, 7.5F },
      .content_extent_px = { 65.0F, 63.0F },
      .far_depth_m = 8.0F,
      .near_depth_m = -8.0F,
      .projection_kind = kLightGridOrthographic,
    };
    const auto cases = std::array {
      GridLookupProbeInput {
        .grid = grid,
        .screen_position = { 13.5F, 7.5F },
        .view_depth = -8.0F,
      },
      GridLookupProbeInput {
        .grid = grid,
        .screen_position = { 76.5F, 7.5F },
        .view_depth = -8.0F,
      },
      GridLookupProbeInput {
        .grid = grid,
        .screen_position = { 77.5F, 7.5F },
        .view_depth = -8.0F,
      },
      GridLookupProbeInput {
        .grid = grid,
        .screen_position = { 12.5F, 7.5F },
        .view_depth = -8.0F,
      },
      GridLookupProbeInput {
        .grid = grid,
        .screen_position = { 100.5F, 90.5F },
        .view_depth = -8.0F,
      },
      GridLookupProbeInput {
        .grid = grid,
        .screen_position = { 13.5F, 7.5F },
        .view_depth = -4.0F,
      },
      GridLookupProbeInput {
        .grid = grid,
        .screen_position = { 13.5F, 7.5F },
        .view_depth = 0.0F,
      },
      GridLookupProbeInput {
        .grid = grid,
        .screen_position = { 13.5F, 7.5F },
        .view_depth = 4.0F,
      },
      GridLookupProbeInput {
        .grid = grid,
        .screen_position = { 77.5F, 7.5F },
        .view_depth = 8.0F,
      },
    };
    EXPECT_EQ(Decode({
                .records = std::as_bytes(std::span(cases)),
                .stride = 80U,
                .record_kind = 6U,
                .decoded_words = 1U,
                .count = static_cast<std::uint32_t>(cases.size()),
              }),
      (std::vector<std::uint32_t> { 0U, 0U, 1U, 0U, 1U, 2U, 4U, 6U, 7U }));
  }

  NOLINT_TEST_F(LightingGpuAbiTest, LookupKeepsFractionalFinalTiles)
  {
    // A 64.75-pixel extent contains a second tile only 0.75 pixels wide.
    // Raster sample centers in that tile must not be clamped into tile zero.
    const auto grid = LightGridMetadata {
      .grid_size = { 2U, 2U, 1U },
      .pixel_size_shift = 6U,
      .content_origin_px = { 13.25F, 7.25F },
      .content_extent_px = { 64.75F, 64.75F },
      .far_depth_m = 1.0F,
      .near_depth_m = 0.0F,
      .projection_kind = kLightGridOrthographic,
    };
    const auto cases = std::array {
      GridLookupProbeInput {
        .grid = grid,
        .screen_position = { 76.5F, 70.5F },
      },
      GridLookupProbeInput {
        .grid = grid,
        .screen_position = { 77.5F, 70.5F },
      },
      GridLookupProbeInput {
        .grid = grid,
        .screen_position = { 76.5F, 71.5F },
      },
      GridLookupProbeInput {
        .grid = grid,
        .screen_position = { 77.5F, 71.5F },
      },
      GridLookupProbeInput {
        .grid = grid,
        .screen_position = { 78.5F, 72.5F },
      },
      GridLookupProbeInput { .grid = grid, .screen_position = { 12.5F, 6.5F } },
    };
    EXPECT_EQ(Decode({ .records = std::as_bytes(std::span(cases)),
                .stride = 80U,
                .record_kind = 6U,
                .decoded_words = 1U,
                .count = static_cast<std::uint32_t>(cases.size()) }),
      (std::vector<std::uint32_t> { 0U, 1U, 2U, 3U, 3U, 0U }));
  }

  NOLINT_TEST_F(LightingGpuAbiTest, LookupUsesPerspectiveLogSlicesAtBoundaries)
  {
    const auto grid = LightGridMetadata {
      .grid_size = { 1U, 1U, 4U },
      .pixel_size_shift = 6U,
      .content_extent_px = { 64.0F, 64.0F },
      .grid_z_params = { 7.0F, 7.0F, 1.0F },
      .far_depth_m = 8.0F,
      .near_depth_m = 1.0F,
      .projection_kind = kLightGridPerspective,
    };
    const auto cases = std::array {
      GridLookupProbeInput { .grid = grid, .view_depth = 1.0F },
      GridLookupProbeInput { .grid = grid, .view_depth = 2.0F },
      GridLookupProbeInput { .grid = grid, .view_depth = 4.0F },
      GridLookupProbeInput { .grid = grid, .view_depth = 8.0F },
    };
    EXPECT_EQ(Decode({
                .records = std::as_bytes(std::span(cases)),
                .stride = 80U,
                .record_kind = 6U,
                .decoded_words = 1U,
                .count = 4U,
              }),
      (std::vector<std::uint32_t> { 0U, 1U, 2U, 3U }));
  }

  NOLINT_TEST_F(
    LightingGpuAbiTest, CpuProducedPerspectiveParametersCoverNearAndFar)
  {
    const auto clips = std::array {
      glm::vec2 { 0.1F, 100.0F },
      glm::vec2 { 100.0F, 100.01F },
      glm::vec2 { 1.0e20F,
        std::nextafter(1.0e20F, std::numeric_limits<float>::infinity()) },
    };
    auto cases = std::vector<GridLookupProbeInput> {};
    for (const auto clip : clips) {
      const auto params
        = LightCullingConfig::ComputeLightGridZParams(clip.x, clip.y);
      ASSERT_HAS_VALUE(params);
      const auto grid = LightGridMetadata {
        .grid_size = { 1U, 1U, LightCullingConfig::kLightGridSizeZ },
        .pixel_size_shift = LightCullingConfig::kLightGridPixelSizeShift,
        .content_extent_px = { 64.0F, 64.0F },
        .grid_z_params
        = { params->depth_span_m, params->curve_scale, params->slice_scale },
        .far_depth_m = clip.y,
        .near_depth_m = clip.x,
        .projection_kind = kLightGridPerspective,
      };
      cases.push_back(
        GridLookupProbeInput { .grid = grid, .view_depth = clip.x });
      cases.push_back(
        GridLookupProbeInput { .grid = grid, .view_depth = clip.y });
    }
    EXPECT_EQ(Decode({ .records = std::as_bytes(std::span(cases)),
                .stride = 80U,
                .record_kind = 6U,
                .decoded_words = 1U,
                .count = static_cast<std::uint32_t>(cases.size()) }),
      (std::vector<std::uint32_t> { 0U, 63U, 0U, 63U, 0U, 63U }));
  }

  NOLINT_TEST_F(LightingGpuAbiTest,
    CpuPerspectiveParametersMatchIndependentInteriorReference)
  {
    const auto clips = std::array {
      glm::vec2 { 0.1F, 100.0F },
      glm::vec2 { 100.0F, 100.01F },
      glm::vec2 { 1.0e20F, 1.001e20F },
      glm::vec2 { 1.0e-20F, 1.0e-18F },
      glm::vec2 { 0.001F, 1.0e20F },
    };
    auto cases = std::vector<GridLookupProbeInput> {};
    auto expected = std::vector<std::uint32_t> {};
    // Independent double reference for the documented 64-slice, 8.1 mapping.
    constexpr auto kSliceScale = static_cast<double>(8.1F);
    const double curve = std::exp2(64.0 / kSliceScale) - 1.0;
    for (const auto clip : clips) {
      const auto params
        = LightCullingConfig::ComputeLightGridZParams(clip.x, clip.y);
      ASSERT_HAS_VALUE(params);
      const auto grid = LightGridMetadata {
        .grid_size = { 1U, 1U, 64U },
        .pixel_size_shift = 6U,
        .content_extent_px = { 64.0F, 64.0F },
        .grid_z_params
        = { params->depth_span_m, params->curve_scale, params->slice_scale },
        .far_depth_m = clip.y,
        .near_depth_m = clip.x,
        .projection_kind = kLightGridPerspective,
      };
      const double span = static_cast<double>(clip.y) - clip.x;
      for (unsigned index = 0U; index < 64U; ++index) {
        const double unit
          = (std::exp2((static_cast<double>(index) + 0.5) / kSliceScale) - 1.0)
          / curve;
        const auto depth = static_cast<float>(clip.x + (span * unit));
        const double normalized = (static_cast<double>(depth) - clip.x) / span;
        const double slice
          = std::log2(1.0 + (curve * normalized)) * kSliceScale;
        cases.push_back(
          GridLookupProbeInput { .grid = grid, .view_depth = depth });
        expected.push_back(
          static_cast<std::uint32_t>(std::clamp(slice, 0.0, 63.0)));
      }
      cases.push_back(GridLookupProbeInput {
        .grid = grid,
        .view_depth = -std::numeric_limits<float>::max(),
      });
      expected.push_back(0U);
      cases.push_back(GridLookupProbeInput {
        .grid = grid,
        .view_depth = std::numeric_limits<float>::max(),
      });
      expected.push_back(63U);
    }
    EXPECT_EQ(Decode({ .records = std::as_bytes(std::span(cases)),
                .stride = 80U,
                .record_kind = 6U,
                .decoded_words = 1U,
                .count = static_cast<std::uint32_t>(cases.size()) }),
      expected);
  }

  NOLINT_TEST_F(LightingGpuAbiTest, CompleteCellsGoThroughAllActiveLights)
  {
    // Lights that shine need not be at the first rows.
    auto active = std::vector<std::uint32_t>(33U);
    std::ranges::generate(
      active, [row = 66U]() mutable -> std::uint32_t { return row -= 2U; });
    const auto slot = PublishIndices(active);
    const auto cases = std::array {
      LightIterationProbeInput { .range = {}, .local_count = 33U },
      LightIterationProbeInput {
        .range = { .offset = kCompleteLightListOffset, .count = 1U },
        .local_count = 1U,
        .active_lights_srv = slot,
      },
      LightIterationProbeInput {
        .range = { .offset = kCompleteLightListOffset, .count = 33U },
        .local_count = 33U,
        .active_lights_srv = slot,
      },
      // Without the list, there is nothing to go through.
      LightIterationProbeInput {
        .range = { .offset = kCompleteLightListOffset, .count = 33U },
        .local_count = 33U,
      },
    };
    EXPECT_EQ(Decode({
                .records = std::as_bytes(std::span(cases)),
                .stride = 16U,
                .record_kind = 7U,
                .decoded_words = 5U,
                .count = 4U,
              }),
      (std::vector<std::uint32_t> {
        1U,
        0U,
        0U,
        0U,
        0U,
        1U,
        1U,
        64U,
        0U,
        0U,
        1U,
        33U,
        1056U,
        0x55555555U,
        0x55555555U,
        0U,
        0U,
        0U,
        0U,
        0U,
      }));
  }

  NOLINT_TEST_F(
    LightingGpuAbiTest, CompactAndCompleteCellsUseOneIterationContract)
  {
    const auto indices = std::array { 5U, 1U, 4U, 0U, 2U, 3U };
    const auto slot = PublishIndices(indices);
    const auto cases = std::array {
      LightIterationProbeInput {
        .range = { .offset = LightListOffset { 1U }, .count = 3U },
        .local_count = 6U,
      },
      LightIterationProbeInput {
        .range = { .offset = kCompleteLightListOffset, .count = 6U },
        .local_count = 6U,
        .active_lights_srv = slot,
      },
      LightIterationProbeInput { .range = {}, .local_count = 6U },
      LightIterationProbeInput {
        .range = { .offset = LightListOffset { 5U }, .count = 2U },
        .local_count = 6U,
      },
      LightIterationProbeInput {
        .range = { .offset = kCompleteLightListOffset, .count = 5U },
        .local_count = 6U,
        .active_lights_srv = slot,
      },
    };
    EXPECT_EQ(Decode({
                .records = std::as_bytes(std::span(cases)),
                .stride = 16U,
                .record_kind = 7U,
                .decoded_words = 5U,
                .count = 5U,
                .indices_srv = slot,
              }),
      (std::vector<std::uint32_t> {
        1U,
        3U,
        5U,
        19U,
        0U,
        1U,
        6U,
        15U,
        63U,
        0U,
        1U,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U,
        0U,
      }));
  }

} // namespace
} // namespace oxygen::vortex::testing
