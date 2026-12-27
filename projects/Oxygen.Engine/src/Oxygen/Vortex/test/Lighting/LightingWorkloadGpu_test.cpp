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
#include <span>
#include <string>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Config/RendererConfig.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Graphics/Common/Framebuffer.h>
#include <Oxygen/Graphics/Common/Types/ResourceStates.h>
#include <Oxygen/Scene/Camera/Perspective.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Lighting/LightingService.h>
#include <Oxygen/Vortex/Lighting/Types/ClusterLightRange.h>
#include <Oxygen/Vortex/Lighting/Types/LightGridBuildStatus.h>
#include <Oxygen/Vortex/Lighting/Types/LightGridResources.h>
#include <Oxygen/Vortex/ShaderDebugMode.h>
#include <Oxygen/Vortex/Types/LightCullingConfig.h>
#include <Oxygen/Vortex/Types/LightingFrameBindings.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/test/Exposure/Fixtures/ExposureGpuFixture.h>
#include <Oxygen/Vortex/test/Exposure/Fixtures/ExposureLightingFixture.h>
#include <Oxygen/Vortex/test/Fixtures/RendererPublicationProbe.h>
#include <Oxygen/Vortex/test/Support/LightingWorkload.h>
#include <Oxygen/Vortex/test/Support/LightingWorkloadScene.h>

namespace oxygen::vortex::testing {
namespace {
  //! The `index`-th `T` of a readback.
  template <typename T>
  auto ReadElement(std::span<const std::byte> bytes, const std::size_t index)
    -> T
  {
    auto value = T {};
    std::memcpy(
      &value, bytes.subspan(index * sizeof(T), sizeof(T)).data(), sizeof(T));
    return value;
  }

  class SpatialLightGridGpuTest : public exposure::ExposureLightingGpuTest {
  protected:
    LightingFrameBindings grid_bindings {};
    LightGridResources grid_resources {};
    scene::NodeHandle near_light;
    std::uint32_t near_light_index = kInvalidLocalLightIndex.get();
    void SetUp() override
    {
      ExposureLightingGpuTest::SetUp();
      probe->inspect = [this](const auto& ctx, const auto&, unsigned) -> void {
        auto* lighting
          = RendererPublicationProbe::GetLightingService(*renderer_);
        const auto bindings
          = lighting->InspectForwardLightBindings(ctx.current_view.view_id);
        ASSERT_NE(bindings, nullptr);
        grid_bindings = *bindings;
        grid_resources
          = lighting->InspectGridResources(ctx.current_view.view_id);
        auto* owner = RendererPublicationProbe::GetSceneRenderer(*renderer_);
        const auto lights = RendererPublicationProbe::GetLocalLights(*owner);
        for (const auto light : lights.active) {
          if (lights.At(light).source_node == near_light) {
            near_light_index = light.get();
          }
        }
      };
    }
    void TearDown() override
    {
      grid_resources = {};
      ExposureLightingGpuTest::TearDown();
    }
    void AddLights(const unsigned count)
    {
      for (unsigned i = 0U; i < count; ++i) {
        auto node = scene->CreateNode("Grid view light " + std::to_string(i));
        ASSERT_TRUE(node.GetLight<scene::PointLight>().Attach({
          .range = 10000.0F,
          .luminous_flux_lm = 100.0F,
        }));
      }
    }
    //! What the view shows of the surface in `mode`.
    auto ShownPixel(const ShaderDebugMode mode, const unsigned frames = 3U)
      -> exposure::Pixel
    {
      renderer_->SetShaderDebugMode(mode);
      RenderSurface(false, 0.0F, frames);
      return ReadFloatTexture(
        *framebuffer->GetDescriptor().color_attachments.front().texture)
        .at(0);
    }
    static void ExpectColor(
      const exposure::Pixel& pixel, const std::array<float, 3>& color)
    {
      for (std::size_t c = 0U; c < color.size(); ++c) {
        EXPECT_NEAR(pixel.at(c), color.at(c), 0.01F) << "channel " << c;
      }
    }
    void CheckSpatialMembership(const bool fallback)
    {
      for (unsigned index = 0U; index < 2U; ++index) {
        auto node
          = scene->CreateNode("Spatial grid light " + std::to_string(index));
        ASSERT_TRUE(node.GetLight<scene::PointLight>().Attach({
          .range = 1.0F,
          .luminous_flux_lm = 100.0F,
        }));
        if (index == 0U) {
          near_light = node.GetHandle();
        }
        if (index != 0U) {
          node.GetTransform().SetLocalPosition(
            { 100000.0F, 100000.0F, 100000.0F });
        }
      }
      SetSurface(data::MaterialDomain::kOpaque, 1.0F);
      ASSERT_NO_FATAL_FAILURE(RenderSurface(true, 0.0F, 3U));
      const auto& bindings = grid_bindings;
      ASSERT_EQ(bindings.local_count, 2U);
      const auto resources = grid_resources;
      ASSERT_NE(resources.status, nullptr);
      const auto status = Read<LightGridBuildStatus>(
        *resources.status, graphics::ResourceStates::kShaderResource);
      EXPECT_EQ(status.state, kLightGridBuildValid);
      EXPECT_GT(status.required_page_count, 0U);
      if (fallback) {
        EXPECT_EQ(bindings.index_capacity, 0U);
        EXPECT_GT(status.fallback_cell_count, 0U);
        EXPECT_EQ(status.written_index_count, 0U);
        return;
      }
      EXPECT_EQ(status.fallback_cell_count, 0U);
      auto lists = std::vector<std::vector<std::uint32_t>> {};
      ASSERT_NO_FATAL_FAILURE(ReadCellLists(lists));
      auto lit_cells = 0U;
      for (const auto& list : lists) {
        if (list.empty()) {
          continue;
        }
        ++lit_cells;
        EXPECT_THAT(list, ::testing::ElementsAre(near_light_index))
          << "An out-of-frustum light entered a cell";
      }
      EXPECT_GT(lit_cells, 0U);
    }
    //! The list of each cell, all of which have one of their own or of their
    //! block.
    void ReadCellLists(std::vector<std::vector<std::uint32_t>>& lists)
    {
      ASSERT_NE(grid_resources.ranges, nullptr);
      ASSERT_NE(grid_resources.indices, nullptr);
      const auto ranges
        = GetReadbackManager()->ReadBufferNow(*grid_resources.ranges,
          { 0U, grid_bindings.cluster_count * sizeof(ClusterLightRange) });
      const auto indices
        = GetReadbackManager()->ReadBufferNow(*grid_resources.indices,
          { 0U,
            std::uint64_t { grid_bindings.index_capacity }
              * sizeof(std::uint32_t) });
      ASSERT_TRUE(ranges.has_value());
      ASSERT_TRUE(indices.has_value());
      lists.assign(grid_bindings.cluster_count, {});
      for (std::size_t cell = 0U; cell < lists.size(); ++cell) {
        const auto range
          = ReadElement<ClusterLightRange>(std::span { *ranges }, cell);
        ASSERT_LE(range.offset.get(), grid_bindings.index_capacity);
        ASSERT_LE(
          range.count, grid_bindings.index_capacity - range.offset.get());
        for (std::uint32_t entry = 0U; entry < range.count; ++entry) {
          lists.at(cell).push_back(ReadElement<std::uint32_t>(
            std::span { *indices }, range.offset.get() + entry));
        }
      }
    }
  };

  NOLINT_TEST_F(SpatialLightGridGpuTest, ProductionGridRejectsDistantLight)
  {
    CheckSpatialMembership(false);
  }

  NOLINT_TEST_F(
    SpatialLightGridGpuTest, BoundaryPointAndSpotContributeToEveryAdjacentTile)
  {
    constexpr auto extent = 2U * LightCullingConfig::kLightGridPixelSize;
    view.viewport.width = view.viewport.height = static_cast<float>(extent);
    auto lens = camera.GetCamera<scene::PerspectiveCamera>();
    ASSERT_TRUE(lens.SetViewport(view.viewport));
    ASSERT_TRUE(lens.SetAspectRatio(1.0F));
    ASSERT_TRUE(lens.SetClipPlanes(0.1F, 10.0F));
    auto output = CreateRegisteredTexture({
      .width = extent,
      .height = extent,
      .format = Format::kRGBA32Float,
      .is_render_target = true,
      .initial_state = graphics::ResourceStates::kCommon,
    });
    framebuffer = Backend().CreateFramebuffer(
      graphics::FramebufferDesc {}.AddColorAttachment(output));
    auto point_node = scene->CreateNode("Boundary point");
    auto spot_node = scene->CreateNode("Boundary spot");
    point_node.GetTransform().SetLocalPosition({ 0.0F, 0.0F, -1.0F });
    spot_node.GetTransform().SetLocalPosition({ 0.0F, 0.0F, -1.0F });
    ASSERT_TRUE(point_node.GetLight<scene::PointLight>().Attach({
      .range = 0.01F,
      .luminous_flux_lm = 100.0F,
    }));
    ASSERT_TRUE(spot_node.GetLight<scene::SpotLight>().Attach({
      .range = 0.01F,
      .luminous_flux_lm = 100.0F,
    }));
    SetSurface(data::MaterialDomain::kOpaque, 1.0F);
    ASSERT_NO_FATAL_FAILURE(RenderSurface(true, 0.0F, 3U));
    const auto resources = grid_resources;
    ASSERT_NE(resources.status, nullptr);
    const auto status = Read<LightGridBuildStatus>(
      *resources.status, graphics::ResourceStates::kShaderResource);
    ASSERT_EQ(status.state, kLightGridBuildValid);
    ASSERT_EQ(status.fallback_cell_count, 0U);
    const auto bytes = GetReadbackManager()->ReadBufferNow(*resources.ranges,
      { 0U,
        std::size_t { 4U } * LightCullingConfig::kLightGridSizeZ
          * sizeof(ClusterLightRange) });
    ASSERT_TRUE(bytes.has_value());
    auto contributing_slices = 0U;
    for (unsigned z = 0U; z < LightCullingConfig::kLightGridSizeZ; ++z) {
      const auto ranges = ReadElement<std::array<ClusterLightRange, 4>>(
        std::span { *bytes }, z);
      if (ranges.front().count == 0U) {
        continue;
      }
      ++contributing_slices;
      for (const auto& range : ranges) {
        EXPECT_EQ(range.count, 2U);
      }
    }
    EXPECT_GT(contributing_slices, 0U);
  }

  NOLINT_TEST_F(SpatialLightGridGpuTest,
    LightBatchTailPreservesCompleteOrderedListsAfterMove)
  {
    constexpr auto light_count = 65U;
    for (unsigned i = 0U; i < light_count; ++i) {
      auto node = scene->CreateNode("Batch light " + std::to_string(i));
      ASSERT_TRUE(node.GetLight<scene::PointLight>().Attach({
        .common = {
          .casts_shadows = false,
        },
        .range = 10000.0F,
        .luminous_flux_lm = 1.0F,
      }));
      if (i + 1U == light_count) {
        near_light = node.GetHandle();
      }
    }
    SetSurface(data::MaterialDomain::kOpaque, 1.0F);
    // The picture is one cell wide and high, so each block has 4 cells of 64.
    ASSERT_NO_FATAL_FAILURE(RenderSurface(true, 0.0F, 9U));
    ASSERT_EQ(grid_bindings.cluster_count, LightCullingConfig::kLightGridSizeZ);
    for (const bool moved : { false, true }) {
      SCOPED_TRACE(moved);
      if (moved) {
        auto tail = scene->GetNode(near_light);
        ASSERT_HAS_VALUE(tail);
        tail->GetTransform().SetLocalPosition({ 100000.0F, 0.0F, 0.0F });
        ASSERT_NO_FATAL_FAILURE(RenderSurface(true, 0.0F, 3U));
      }
      ASSERT_EQ(grid_bindings.local_count, light_count);
      ASSERT_LT(near_light_index, light_count);
      ASSERT_NE(grid_resources.status, nullptr);
      auto expected = std::vector<std::uint32_t> {};
      for (unsigned light = 0U; light < light_count; ++light) {
        if (!moved || light != near_light_index) {
          expected.push_back(light);
        }
      }
      const auto status = Read<LightGridBuildStatus>(
        *grid_resources.status, graphics::ResourceStates::kShaderResource);
      ASSERT_EQ(status.state, kLightGridBuildValid);
      ASSERT_EQ(status.fallback_cell_count, 0U);
      // The cells of a block have the same lights, and one list.
      ASSERT_EQ(status.written_index_count,
        LightCullingConfig::kLightGridSizeZ / 4U * expected.size());
      auto lists = std::vector<std::vector<std::uint32_t>> {};
      ASSERT_NO_FATAL_FAILURE(ReadCellLists(lists));
      EXPECT_THAT(lists, ::testing::Each(expected));
    }
  }

  //! The heat map counts the lights of the cell on a fixed scale.
  NOLINT_TEST_F(SpatialLightGridGpuTest, HeatMapShowsTheLightsOfTheCell)
  {
    SetSurface(data::MaterialDomain::kOpaque);
    ExpectColor(
      ShownPixel(ShaderDebugMode::kLightCullingHeatMap), { 0.0F, 0.0F, 0.0F });
    ASSERT_NO_FATAL_FAILURE(AddLights(4U));
    // Four of sixteen: three quarters of the way from black to green.
    ExpectColor(ShownPixel(ShaderDebugMode::kLightCullingHeatMap, 9U),
      { 0.0F, 0.75F, 0.0F });
    ASSERT_NO_FATAL_FAILURE(AddLights(12U));
    ExpectColor(ShownPixel(ShaderDebugMode::kLightCullingHeatMap, 9U),
      { 1.0F, 0.0F, 0.0F });
  }

  //! The views of the cell show the slice that the grid has for the depth.
  NOLINT_TEST_F(SpatialLightGridGpuTest, GridViewsShowTheCellOfTheSurface)
  {
    SetSurface(data::MaterialDomain::kOpaque);
    // Without lights there is no grid.
    ExpectColor(ShownPixel(ShaderDebugMode::kDepthSlice), { 1.0F, 0.0F, 1.0F });
    ASSERT_NO_FATAL_FAILURE(AddLights(1U));
    ASSERT_TRUE(
      camera.GetCamera<scene::PerspectiveCamera>().SetClipPlanes(0.1F, 100.0F));
    // The surface lies one meter before the camera.
    const auto grid = LightCullingConfig::ComputeLightGridZParams(0.1F, 100.0F);
    ASSERT_HAS_VALUE(grid);
    const auto slice = static_cast<unsigned>(
      std::log2(1.0F + (grid->curve_scale * (0.9F / grid->depth_span_m)))
      * grid->slice_scale);
    constexpr auto kSliceColors = std::array<std::array<float, 3>, 8> {
      {
        { 1.0F, 0.0F, 0.0F },
        { 1.0F, 0.5F, 0.0F },
        { 1.0F, 1.0F, 0.0F },
        { 0.0F, 1.0F, 0.0F },
        { 0.0F, 0.5F, 1.0F },
        { 0.5F, 0.0F, 0.0F },
        { 0.0F, 0.5F, 0.0F },
        { 1.0F, 1.0F, 0.5F },
      },
    };
    ExpectColor(ShownPixel(ShaderDebugMode::kDepthSlice),
      kSliceColors.at(slice % kSliceColors.size()));

    // One tile, so the cell differs from the first one by its slice alone.
    const auto fraction
      = [](const float value) -> float { return value - std::floor(value); };
    const auto shade = (slice % 2U) != 0U ? 1.0F : 0.5F;
    const auto side = shade * (0.25F + (0.75F * 0.5F));
    const auto depth = shade
      * (0.25F
        + (0.75F * fraction((static_cast<float>(slice) * 0.901F) + 0.5F)));
    ExpectColor(
      ShownPixel(ShaderDebugMode::kClusterIndex), { side, side, depth });
  }

  class SpatialLightGridFallbackGpuTest : public SpatialLightGridGpuTest {
  protected:
    void ConfigureRenderer(RendererConfig& config) const override
    {
      config.lighting_compact_index_limit_bytes = 0U;
    }
  };

  //! A cell without room for its list goes through every light, and says so.
  NOLINT_TEST_F(SpatialLightGridFallbackGpuTest, HeatMapMarksCompleteCells)
  {
    SetSurface(data::MaterialDomain::kOpaque);
    ASSERT_NO_FATAL_FAILURE(AddLights(2U));
    ExpectColor(ShownPixel(ShaderDebugMode::kLightCullingHeatMap, 9U),
      { 0.0F, 0.0F, 1.0F });
  }

  NOLINT_TEST_F(
    SpatialLightGridFallbackGpuTest, ExhaustedIndexBudgetPreservesCompleteCells)
  {
    CheckSpatialMembership(true);
  }

  class LightingWorkloadGpuTest : public exposure::ExposureLightingGpuTest { };

  NOLINT_TEST_F(
    LightingWorkloadGpuTest, PrimaryRecipePublishesAndRendersBothFamilies)
  {
    const auto workload = BuildLightingWorkload({});
    ASSERT_EQ(workload.lights.size(), 1024U);
    EXPECT_GE(
      CountGuaranteedVisibleContributors(workload, workload.views.front()),
      256U);
    auto native = CreateLightingWorkloadScene(workload);
    scene = native.scene;
    camera = native.cameras.front();
    mesh_node = native.floor;
    frame.SetScene(observer_ptr { scene.get() });
    auto lens = camera.GetCamera<scene::PerspectiveCamera>();
    // Same aspect/frustum and all 1,024 sources; a small correctness preview
    // keeps this out of the long official performance suite.
    constexpr std::uint32_t width = 64U;
    constexpr std::uint32_t height = 36U;
    view.viewport.width = static_cast<float>(width);
    view.viewport.height = static_cast<float>(height);
    ASSERT_TRUE(lens.SetViewport(view.viewport));
    ASSERT_TRUE(lens.SetAspectRatio(static_cast<float>(width) / height));
    auto output = CreateRegisteredTexture({
      .width = width,
      .height = height,
      .format = Format::kRGBA32Float,
      .is_render_target = true,
      .initial_state = graphics::ResourceStates::kCommon,
    });
    framebuffer = Backend().CreateFramebuffer(
      graphics::FramebufferDesc {}.AddColorAttachment(output));
    auto selected_count = 0U;
    auto offered_count = 0U;
    probe->inspect = [&](const auto&, const auto&, unsigned) -> void {
      const auto* lighting
        = RendererPublicationProbe::GetLightingService(*renderer_);
      ASSERT_NE(lighting, nullptr);
      selected_count = lighting->GetLastGridBuildState().local_light_count;
      offered_count
        = lighting->GetLastDeferredLightingState().local_light_count;
    };
    for (const bool forward : { false, true }) {
      SCOPED_TRACE(forward);
      ASSERT_NO_FATAL_FAILURE(RenderSurface(forward, 0.0F, 3U));
      EXPECT_EQ(selected_count, 1024U);
      if (!forward) {
        EXPECT_EQ(offered_count, 1024U);
      }
      const auto image = ReadFloatTexture(*probe->color);
      ASSERT_EQ(image.size(), width * height);
      unsigned lit = 0U;
      for (const auto& pixel : image) {
        for (const auto value : pixel) {
          EXPECT_TRUE(std::isfinite(value));
        }
        lit += pixel.front() > 1.0e-5F ? 1U : 0U;
      }
      EXPECT_GT(lit, width * height * 9U / 10U);
      RecordProperty(
        forward ? "forward_lit_preview_pixels" : "deferred_lit_preview_pixels",
        lit);
    }
    RecordProperty("source_lights", workload.lights.size());
    RecordProperty("guaranteed_visible_contributors",
      CountGuaranteedVisibleContributors(workload, workload.views.front()));
  }

  //! What many local lights add to a surface is the sum of what each adds.
  NOLINT_TEST_F(LightingWorkloadGpuTest, ManyLocalLightsOnOneSurfaceAddUp)
  {
    constexpr auto kLightCount = 256U;
    constexpr auto kFlux = 0.5F;
    SetSurface(data::MaterialDomain::kOpaque);
    auto local_lights = std::vector<scene::SceneNode> {};
    const auto add_local_light = [&](const float flux) -> void {
      auto node = scene->CreateNode(
        "Local light " + std::to_string(local_lights.size()));
      ASSERT_TRUE(node.GetLight<scene::PointLight>().Attach({
        .common = { .casts_shadows = false },
        .range = 10.0F,
        .luminous_flux_lm = flux,
      }));
      local_lights.push_back(node);
    };
    ASSERT_NO_FATAL_FAILURE(add_local_light(kFlux * kLightCount));
    ASSERT_NO_FATAL_FAILURE(RenderSurface(false, 0.0F, 3U));
    const auto one = ReadFloatTexture(*probe->color).front();

    ASSERT_TRUE(
      local_lights.front().GetLight<scene::PointLight>().SetLuminousFluxLm(
        kFlux));
    while (local_lights.size() < kLightCount) {
      ASSERT_NO_FATAL_FAILURE(add_local_light(kFlux));
    }
    ASSERT_NO_FATAL_FAILURE(RenderSurface(false, 0.0F, 9U));
    const auto many = ReadFloatTexture(*probe->color).front();
    for (std::size_t channel = 0U; channel < 3U; ++channel) {
      ASSERT_GT(one.at(channel), 0.0F);
      EXPECT_NEAR(many.at(channel), one.at(channel), one.at(channel) * 1.0e-4F);
    }
  }
} // namespace
} // namespace oxygen::vortex::testing
