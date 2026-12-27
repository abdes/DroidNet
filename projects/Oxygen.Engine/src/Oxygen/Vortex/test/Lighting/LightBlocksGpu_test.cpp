//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <random>
#include <span>
#include <vector>

#include <glm/common.hpp>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_uint3.hpp>
#include <glm/geometric.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewHelpers.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Lighting/LightingService.h>
#include <Oxygen/Vortex/Lighting/Types/ClusterLightRange.h>
#include <Oxygen/Vortex/Lighting/Types/FrameLightingInputs.h>
#include <Oxygen/Vortex/Lighting/Types/LightGridBuildStatus.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Types/FrameLightSelection.h>
#include <Oxygen/Vortex/Types/LightCullingConfig.h>
#include <Oxygen/Vortex/Types/LightingFrameBindings.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/Upload/StagingProvider.h>
#include <Oxygen/Vortex/test/Exposure/Fixtures/ExposureGpuFixture.h>
#include <Oxygen/Vortex/test/Fixtures/LitScene.h>

namespace oxygen::vortex::testing {
namespace {

  constexpr auto kNear = 0.5F;
  constexpr auto kFar = 200.0F;

  //! A camera, with what the test needs to know of it without its matrices.
  struct Camera {
    bool orthographic { false };
    ViewPort viewport;
    glm::mat4 view { 1.0F };
    //! Half of what is seen, one meter away or, orthographic, everywhere.
    glm::vec2 half_extent { 1.0F };

    [[nodiscard]] auto Resolve() const -> ResolvedView
    {
      auto params = ResolvedView::Params {};
      params.view_config.viewport = viewport;
      params.view_config.reverse_z = true;
      params.view_matrix = view;
      params.proj_matrix = orthographic
        ? MakeReversedZOrthographicProjectionRH_ZO(-half_extent.x,
            half_extent.x, -half_extent.y, half_extent.y, kNear, kFar)
        : MakeReversedZPerspectiveProjectionRH_ZO(
            2.0F * std::atan(half_extent.y), half_extent.x / half_extent.y,
            kNear, kFar);
      params.near_plane = kNear;
      params.far_plane = kFar;
      return ResolvedView(params);
    }

    [[nodiscard]] auto GridSize() const -> glm::uvec3
    {
      const auto cells = LightCullingConfig {}.ComputeGridDimensions({
        .width = static_cast<std::uint32_t>(std::ceil(viewport.width)),
        .height = static_cast<std::uint32_t>(std::ceil(viewport.height)),
      });
      return { cells.x, cells.y, cells.z };
    }

    [[nodiscard]] auto SliceDepth(const std::uint32_t slice) const -> float
    {
      const auto position = static_cast<float>(slice);
      if (orthographic) {
        return kNear
          + ((kFar - kNear) * position / LightCullingConfig::kLightGridSizeZ);
      }
      const auto params
        = LightCullingConfig::ComputeLightGridZParams(kNear, kFar);
      CHECK_F(params.has_value());
      return kNear
        + (params->depth_span_m
          * (std::exp2(position / params->slice_scale) - 1.0F)
          / params->curve_scale);
    }
  };

  struct Box {
    glm::vec3 lower { std::numeric_limits<float>::max() };
    glm::vec3 upper { std::numeric_limits<float>::lowest() };

    [[nodiscard]] auto DistanceTo(const glm::vec3 point) const -> float
    {
      return glm::distance(point, glm::clamp(point, lower, upper));
    }
  };

  auto BoxOfCell(const Camera& camera, const glm::uvec3 cell) -> Box
  {
    const auto extent
      = glm::vec2 { camera.viewport.width, camera.viewport.height };
    auto box = Box {};
    for (const auto corner_x : { 0U, 1U }) {
      for (const auto corner_y : { 0U, 1U }) {
        for (const auto corner_z : { 0U, 1U }) {
          const auto pixel
            = glm::min(glm::vec2 { cell.x + corner_x, cell.y + corner_y }
                * static_cast<float>(LightCullingConfig::kLightGridPixelSize),
              extent);
          const auto ndc = glm::vec2 {
            (pixel.x / extent.x * 2.0F) - 1.0F,
            1.0F - (pixel.y / extent.y * 2.0F),
          };
          const auto depth = camera.SliceDepth(cell.z + corner_z);
          const auto scale = camera.orthographic ? 1.0F : depth;
          const auto point
            = glm::vec3 { ndc * camera.half_extent * scale, -depth };
          box.lower = glm::min(box.lower, point);
          box.upper = glm::max(box.upper, point);
        }
      }
    }
    return box;
  }

  //! The lists of all cells, as those who shade find them.
  struct CellLists {
    LightGridBuildStatus status {};
    std::uint32_t capacity { 0U };
    std::vector<ClusterLightRange> ranges;
    std::vector<std::uint32_t> indices;

    [[nodiscard]] auto ListOf(const std::size_t cell) const
      -> std::span<const std::uint32_t>
    {
      const auto& range = ranges.at(cell);
      return std::span { indices }.subspan(range.offset.get(), range.count);
    }
  };

  class LightBlocksGpuTest : public exposure::ExposureGpuTest {
  protected:
    void SetUp() override
    {
      ExposureGpuTest::SetUp();
      service_ = std::make_unique<LightingService>(*renderer_);
      lights_.scene_generation = scene_.Generation();
    }

    void TearDown() override
    {
      WaitForQueueIdle();
      service_.reset();
      ExposureGpuTest::TearDown();
    }

    void AddLight(
      const glm::vec3 position, const float range, const float flux = 100.0F)
    {
      if (count_++ % 2U == 0U) {
        scene_.AddPoint({ .range = range, .luminous_flux_lm = flux }, position);
      } else {
        scene_.AddSpot({ .range = range, .luminous_flux_lm = flux }, position);
      }
    }

    //! Fills the cells of one more frame.
    void BuildFrame(const ResolvedView& resolved)
    {
      const auto views = std::array {
        PreparedViewLightingInput {
          .view_id = kView,
          .resolved_view = observer_ptr { &resolved },
        },
      };
      ++frame_;
      lights_.selection_epoch = frame_;
      const auto sequence = frame::SequenceNumber { frame_ };
      const auto slot = frame::Slot {
        static_cast<std::uint32_t>(frame_ % frame::kFramesInFlight.get()),
      };
      renderer_->GetStagingProvider().NotifyFrameStart(
        internal::RendererTagFactory::Get(), sequence, slot);
      service_->OnFrameStart(sequence, slot);
      scene_.Get().Update();
      local_lights_ = service_->PrepareLights(scene_.Get(), sequence);
      ASSERT_TRUE(service_->BuildLightGrid(
        { .frame_light_set = &lights_, .active_views = views }));
      WaitForQueueIdle();
    }

    template <typename T>
    auto ReadMany(const graphics::Buffer& buffer, const std::size_t count)
      -> std::vector<T>
    {
      auto values = std::vector<T>(count);
      if (count == 0U) {
        return values;
      }
      const auto bytes = GetReadbackManager()->ReadBufferNow(
        buffer, { 0U, count * sizeof(T) });
      CHECK_F(bytes.has_value());
      std::memcpy(values.data(), bytes->data(), count * sizeof(T));
      return values;
    }

    auto ReadLists() -> CellLists
    {
      const auto resources = service_->InspectGridResources(kView);
      const auto bindings = service_->InspectForwardLightBindings(kView);
      CHECK_F(resources.status != nullptr && bindings != nullptr);
      return {
        .status = Read<LightGridBuildStatus>(
          *resources.status, graphics::ResourceStates::kShaderResource),
        .capacity = bindings->index_capacity,
        .ranges = ReadMany<ClusterLightRange>(
          *resources.ranges, bindings->cluster_count),
        .indices
        = ReadMany<std::uint32_t>(*resources.indices, bindings->index_capacity),
      };
    }

    //! Every cell has the lights that a test of each pair finds, in the order
    //! of the list of active ones and each once. Lights at the very edge of a
    //! cell may be in or out.
    void ExpectListsOfEachPair(const Camera& camera, const CellLists& lists)
    {
      ASSERT_EQ(lists.status.state, kLightGridBuildValid);
      const auto grid = camera.GridSize();
      ASSERT_EQ(lists.ranges.size(), std::size_t { grid.x } * grid.y * grid.z);
      auto centers = std::vector<glm::vec3> {};
      const auto active = local_lights_.active;
      centers.reserve(active.size());
      for (const auto light : active) {
        centers.emplace_back(
          camera.view * glm::vec4 { local_lights_.At(light).position, 1.0F });
      }
      auto cell = std::size_t { 0U };
      for (auto z = 0U; z < grid.z; ++z) {
        for (auto y = 0U; y < grid.y; ++y) {
          for (auto x = 0U; x < grid.x; ++x, ++cell) {
            const auto& range = lists.ranges.at(cell);
            if (range.offset == kCompleteLightListOffset) {
              ASSERT_EQ(range.count, active.size());
              continue;
            }
            ASSERT_LE(range.offset.get(), lists.capacity);
            ASSERT_LE(range.count, lists.capacity - range.offset.get());
            const auto box = BoxOfCell(camera, { x, y, z });
            const auto list = lists.ListOf(cell);
            auto next = list.begin();
            for (auto light = 0U; light < centers.size(); ++light) {
              const auto index = active[light];
              const auto& source = local_lights_.At(index);
              const auto listed = next != list.end() && *next == index.get();
              if (listed) {
                ++next;
              }
              const auto distance = box.DistanceTo(centers.at(light));
              const auto lights_nothing = source.luminous_flux_lm == 0.0F;
              const auto edge = 1.0e-3F
                * (kFar + source.range + glm::length(centers.at(light)));
              if (lights_nothing || distance > source.range + edge) {
                ASSERT_FALSE(listed)
                  << "light " << light << " in cell " << cell;
              } else if (distance < source.range - edge) {
                ASSERT_TRUE(listed) << "light " << light << " in cell " << cell;
              }
            }
            // What is left is out of order, twice there, or no light at all.
            ASSERT_TRUE(next == list.end()) << "cell " << cell;
          }
        }
      }
    }

    static constexpr auto kView = ViewId { 1U };
    LitScene scene_;
    std::uint32_t count_ { 0U };
    FrameLightSelection lights_; //!< Without a directional one.
    LocalLights local_lights_;
    std::unique_ptr<LightingService> service_;
    std::uint64_t frame_ { 0U };
  };

  //! Each run of a test has the same numbers, so that a failure comes again.
  auto MakeRandom(const unsigned seed) -> std::mt19937
  {
    return std::mt19937 { seed };
  }

  auto MakeRandomCamera(std::mt19937& random) -> Camera
  {
    const auto pick = [&random](const float low, const float high) -> float {
      return std::uniform_real_distribution<float> { low, high }(random);
    };
    const auto orthographic = pick(0.0F, 1.0F) < 0.3F;
    const auto width = std::floor(pick(40.0F, 900.0F)) + 0.5F;
    const auto height = std::floor(pick(40.0F, 600.0F));
    const auto half_height
      = orthographic ? pick(5.0F, 60.0F) : pick(0.3F, 1.2F);
    const auto axis = glm::normalize(glm::vec3 {
      pick(-1.0F, 1.0F),
      pick(-1.0F, 1.0F),
      pick(0.1F, 1.0F),
    });
    return {
      .orthographic = orthographic,
      .viewport = {
        .top_left_x = std::floor(pick(0.0F, 100.0F)),
        .top_left_y = std::floor(pick(0.0F, 100.0F)),
        .width = width,
        .height = height,
      },
      .view = glm::translate(
        glm::rotate(glm::mat4 { 1.0F }, pick(0.0F, 6.0F), axis),
        glm::vec3 {
          pick(-30.0F, 30.0F), pick(-30.0F, 30.0F), pick(-30.0F, 30.0F) }),
      .half_extent = { half_height * width / height, half_height },
    };
  }

  class LightBlocksRandomGpuTest
    : public LightBlocksGpuTest,
      public ::testing::WithParamInterface<unsigned> { };

  //! Cameras are inside the range of some lights, and some lights are behind.
  NOLINT_TEST_P(LightBlocksRandomGpuTest, CellsHaveTheLightsOfATestOfEachPair)
  {
    auto random = MakeRandom(GetParam());
    const auto pick = [&random](const float low, const float high) -> float {
      return std::uniform_real_distribution<float> { low, high }(random);
    };
    const auto camera = MakeRandomCamera(random);
    const auto count = std::array { 1U, 31U, 65U, 700U }.at(GetParam() % 4U);
    for (auto index = 0U; index < count; ++index) {
      const auto far_away = pick(0.0F, 1.0F) < 0.1F;
      const auto spread = far_away ? 400.0F : 70.0F;
      AddLight(
        { pick(-spread, spread), pick(-spread, spread), pick(-spread, spread) },
        pick(0.1F, 1.0F) < 0.2F ? 150.0F : pick(0.5F, 25.0F),
        index % 7U == 6U ? 0.0F : 100.0F);
    }
    // Two rounds of the frame slots: the memory has grown to what is needed.
    for (auto round = 0U; round < 2U * frame::kFramesInFlight.get(); ++round) {
      ASSERT_NO_FATAL_FAILURE(BuildFrame(camera.Resolve()));
    }
    const auto lists = ReadLists();
    EXPECT_EQ(lists.status.fallback_cell_count, 0U);
    ExpectListsOfEachPair(camera, lists);
  }

  INSTANTIATE_TEST_SUITE_P(
    Seeds, LightBlocksRandomGpuTest, ::testing::Range(0U, 16U));

  auto MakeSquareCamera(const float extent) -> Camera
  {
    return {
      .viewport = { .width = extent, .height = extent },
      .half_extent = { 0.6F, 0.6F },
    };
  }

  //! One mask of a block has room for 65,536 lights. Those above are not lost.
  NOLINT_TEST_F(LightBlocksGpuTest, SeventyThousandLightsAreSortedInLots)
  {
    auto random = MakeRandom(7U);
    const auto pick = [&random](const float low, const float high) -> float {
      return std::uniform_real_distribution<float> { low, high }(random);
    };
    constexpr auto kCount = 70'000U;
    constexpr auto kLot = 65'536U;
    for (auto index = 0U; index < kCount; ++index) {
      // The first and the last light reach everything.
      const auto large = index == 0U || index + 1U == kCount;
      AddLight(
        { pick(-60.0F, 60.0F), pick(-60.0F, 60.0F), pick(-150.0F, 0.0F) },
        large ? 1000.0F : 0.7F);
    }
    const auto camera = MakeSquareCamera(200.0F);
    for (auto round = 0U; round < 2U * frame::kFramesInFlight.get(); ++round) {
      ASSERT_NO_FATAL_FAILURE(BuildFrame(camera.Resolve()));
    }
    const auto lists = ReadLists();
    ASSERT_EQ(lists.status.fallback_cell_count, 0U);
    ASSERT_NO_FATAL_FAILURE(ExpectListsOfEachPair(camera, lists));
    for (auto cell = std::size_t { 0U }; cell < lists.ranges.size(); ++cell) {
      const auto list = lists.ListOf(cell);
      ASSERT_GE(list.size(), 2U);
      EXPECT_EQ(list.front(), local_lights_.active.front().get());
      EXPECT_EQ(list.back(), local_lights_.active.back().get());
    }
    static_assert(kCount > kLot);
  }

  //! Cells without room use all lights, and the memory grows from what was
  //! needed.
  NOLINT_TEST_F(LightBlocksGpuTest, ListsGrowToWhatTheCellsNeed)
  {
    auto random = MakeRandom(3U);
    const auto pick = [&random](const float low, const float high) -> float {
      return std::uniform_real_distribution<float> { low, high }(random);
    };
    for (auto index = 0U; index < 600U; ++index) {
      AddLight({ pick(-40.0F, 40.0F), pick(-40.0F, 40.0F), pick(-90.0F, 0.0F) },
        25.0F);
    }
    const auto camera = MakeSquareCamera(512.0F);
    ASSERT_NO_FATAL_FAILURE(BuildFrame(camera.Resolve()));
    const auto first = ReadLists();
    EXPECT_GT(first.status.fallback_cell_count, 0U);
    EXPECT_EQ(first.status.reason, kLightGridReasonCapacity);
    EXPECT_LE(first.status.written_index_count, first.capacity);
    EXPECT_GT(std::uint64_t { first.status.required_page_count }
        * kLightGridPageEntries,
      first.capacity);
    ASSERT_NO_FATAL_FAILURE(ExpectListsOfEachPair(camera, first));

    for (auto round = 0U; round < 2U * frame::kFramesInFlight.get(); ++round) {
      ASSERT_NO_FATAL_FAILURE(BuildFrame(camera.Resolve()));
    }
    const auto grown = ReadLists();
    EXPECT_GT(grown.capacity, first.capacity);
    EXPECT_EQ(grown.status.fallback_cell_count, 0U);
    EXPECT_EQ(grown.status.reason, kLightGridReasonNone);
    ExpectListsOfEachPair(camera, grown);
  }

  //! Where lights fill whole blocks, their cells share one list.
  NOLINT_TEST_F(LightBlocksGpuTest, CellsWithTheSameLightsShareOneList)
  {
    constexpr auto kCount = 64U;
    for (auto index = 0U; index < kCount; ++index) {
      AddLight({ 0.0F, 0.0F, 0.0F }, 5000.0F);
    }
    const auto camera = MakeSquareCamera(256.0F);
    ASSERT_NO_FATAL_FAILURE(BuildFrame(camera.Resolve()));
    const auto lists = ReadLists();
    ASSERT_NO_FATAL_FAILURE(ExpectListsOfEachPair(camera, lists));
    // 4 x 4 x 64 cells are 16 blocks.
    EXPECT_EQ(lists.status.required_page_count, 16U);
    EXPECT_EQ(lists.status.written_index_count, 16U * kCount);
    EXPECT_EQ(lists.status.fallback_cell_count, 0U);
  }

  //! A view whose cells cannot be computed is marked as failed, and the next
  //! good one is not.
  NOLINT_TEST_F(LightBlocksGpuTest, BoundsThatAreNoNumbersFailTheView)
  {
    AddLight({ 0.0F, 0.0F, -5.0F }, 10.0F);
    const auto camera = MakeSquareCamera(128.0F);
    auto params = ResolvedView::Params {};
    params.view_config.viewport = camera.viewport;
    // It has no inverse.
    params.proj_matrix = glm::mat4 { 0.0F };
    params.near_plane = kNear;
    params.far_plane = kFar;
    ASSERT_NO_FATAL_FAILURE(BuildFrame(ResolvedView(params)));
    const auto failed = ReadLists();
    EXPECT_EQ(failed.status.state, kLightGridBuildFailed);
    EXPECT_NE(failed.status.reason & kLightGridReasonInvalidBounds, 0U);

    ASSERT_NO_FATAL_FAILURE(BuildFrame(camera.Resolve()));
    ExpectListsOfEachPair(camera, ReadLists());
  }

} // namespace
} // namespace oxygen::vortex::testing
