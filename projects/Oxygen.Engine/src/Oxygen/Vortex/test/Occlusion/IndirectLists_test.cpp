//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/ext/vector_float4.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/DrawCullPass.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Internal/IndirectListBuilder.h>
#include <Oxygen/Vortex/SceneRenderer/Stages/Occlusion/Types/DrawVisibility.h>
#include <Oxygen/Vortex/Types/DrawRun.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>
#include <Oxygen/Vortex/Types/PassMask.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/test/Occlusion/OcclusionGpuTest.h>

namespace {

using oxygen::ShaderVisibleIndex;
using oxygen::graphics::Buffer;
using oxygen::graphics::CommandRecorder;
using oxygen::vortex::DrawRow;
using oxygen::vortex::DrawRun;
using oxygen::vortex::DrawVisibilityBit;
using oxygen::vortex::DrawVisibilityPredicate;
using oxygen::vortex::DrawVisibilityProducts;
using oxygen::vortex::DrawWithState;
using oxygen::vortex::PassMask;
using oxygen::vortex::PassMaskBit;
using oxygen::vortex::ShapeIndex;
using oxygen::vortex::ShapeRow;
using oxygen::vortex::ToUnderlying;
using oxygen::vortex::occlusion::internal::DrawCullInputs;
using oxygen::vortex::occlusion::internal::DrawCullPass;
using oxygen::vortex::occlusion::internal::IndirectDrawCommand;
using oxygen::vortex::occlusion::internal::IndirectDrawList;
using oxygen::vortex::occlusion::internal::IndirectDrawSource;
using oxygen::vortex::occlusion::internal::IndirectListBuilder;

constexpr auto kCommandUints
  = sizeof(IndirectDrawCommand) / sizeof(std::uint32_t);

//! Deterministic pseudo-random words.
class Noise {
public:
  auto Next() -> std::uint32_t
  {
    state_ = (state_ * 1664525U) + 1013904223U;
    return state_ >> 8U;
  }

private:
  std::uint32_t state_ { 0x9E3779B9U };
};

//! The draws of a list, and what their rows say.
struct TestList {
  std::vector<DrawWithState> draws;
  std::vector<std::uint32_t> vertex_counts; //!< At the draw index.
};

//! Draws whose state changes every few draws, so the list has many runs. Draw
//! indices run backwards, like a back-to-front sort.
auto MakeList(const std::uint32_t count) -> TestList
{
  const auto states = std::array {
    PassMask {},
    PassMask { PassMaskBit::kDoubleSided },
    PassMask { PassMaskBit::kMasked, PassMaskBit::kReverseWinding },
  };
  auto noise = Noise {};
  auto list = TestList {};
  auto state = std::size_t { 0U };
  for (std::uint32_t index = 0U; index < count; ++index) {
    if (noise.Next() % 37U == 0U) {
      state = (state + 1U) % states.size();
    }
    list.draws.push_back({
      .draw_index = count - 1U - index,
      .state = states.at(state),
    });
    list.vertex_counts.push_back(3U * ((index % 7U) + 1U));
  }
  return list;
}

//! The commands the CPU expects for one run: its kept draws in order.
auto ExpectedCommands(const TestList& list,
  const std::span<const DrawWithState> run,
  const std::vector<std::uint32_t>& visibility,
  const DrawVisibilityPredicate predicate) -> std::vector<std::uint32_t>
{
  auto commands = std::vector<std::uint32_t> {};
  for (const auto& draw : run) {
    if (!predicate.KeepsAll()
      && (visibility.at(draw.draw_index) & predicate.Mask()) == 0U) {
      continue;
    }
    commands.insert(commands.end(),
      { list.vertex_counts.at(draw.draw_index), 1U, 0U, draw.draw_index });
  }
  return commands;
}

class IndirectListsGpuTest
  : public oxygen::vortex::testing::occlusion::OcclusionGpuTest {
protected:
  //! A row for each draw.
  auto MakeRows(const std::span<const std::uint32_t> vertex_counts)
    -> std::pair<std::shared_ptr<Buffer>, ShaderVisibleIndex>
  {
    auto rows = std::vector<DrawRow> {};
    for (const auto count : vertex_counts) {
      // Both ways to have vertices.
      const auto is_indexed = static_cast<std::uint32_t>(rows.size() % 2U);
      rows.push_back({
        .is_indexed = is_indexed,
        .index_count = is_indexed != 0U ? count : 0U,
        .vertex_count = is_indexed != 0U ? 0U : count,
      });
    }
    return MakeUploadBuffer(
      std::span<const DrawRow>(rows), "Indirect list rows");
  }

  //! Builds a list on the GPU and waits for it.
  auto BuildList(IndirectListBuilder& builder, const IndirectDrawSource& draws,
    const DrawVisibilityProducts& visibility,
    const DrawVisibilityPredicate predicate) -> IndirectDrawList
  {
    auto list = SubmitCommands("Indirect list build",
      [&](CommandRecorder& recorder) -> IndirectDrawList {
        return builder.Build(recorder, ctx_.frame_sequence, ctx_.frame_slot,
          draws, visibility, predicate);
      });
    WaitForQueueIdle();
    return list;
  }

  auto BuildList(IndirectListBuilder& builder, const TestList& draws,
    const DrawVisibilityProducts& visibility,
    const DrawVisibilityPredicate predicate) -> IndirectDrawList
  {
    NextFrame();
    const auto [rows, rows_srv] = MakeRows(draws.vertex_counts);
    const auto runs
      = builder.Upload(ctx_.frame_sequence, ctx_.frame_slot, draws.draws);
    return BuildList(
      builder, { .runs = runs, .draw_rows = rows_srv }, visibility, predicate);
  }

  //! Each segment's count followed by its compacted commands.
  auto ReadList(const IndirectDrawList& list)
    -> std::vector<std::vector<std::uint32_t>>
  {
    const auto counts = ReadUints(*list.counts, 0U, list.segments.size());
    auto segments = std::vector<std::vector<std::uint32_t>> {};
    for (std::size_t index = 0U; index < list.segments.size(); ++index) {
      const auto& segment = list.segments.at(index);
      const auto count = counts.at(index);
      auto commands = count == 0U
        ? std::vector<std::uint32_t> {}
        : ReadUints(*list.arguments,
            static_cast<std::uint64_t>(segment.first_command)
              * sizeof(IndirectDrawCommand),
            count * kCommandUints);
      segments.push_back(std::move(commands));
    }
    return segments;
  }

  auto ExpectListMatchesCpu(const IndirectDrawList& list, const TestList& draws,
    const std::vector<std::uint32_t>& visibility,
    const DrawVisibilityPredicate predicate) -> void
  {
    ASSERT_FALSE(list.IsEmpty());
    const auto segments = ReadList(list);
    auto covered = std::size_t { 0U };
    for (std::size_t index = 0U; index < list.segments.size(); ++index) {
      const auto& segment = list.segments.at(index);
      EXPECT_EQ(segment.first_command, covered);
      covered += segment.room;
      const auto expected = ExpectedCommands(draws,
        std::span(draws.draws).subspan(segment.first_command, segment.room),
        visibility, predicate);
      EXPECT_EQ(segments.at(index), expected) << "segment " << index;
    }
    EXPECT_EQ(covered, draws.draws.size());
  }
};

//! With every draw kept, the GPU lists are the CPU draw sets in CPU order, for
//! sizes around the scan group and above the two-level scan's 65,536.
NOLINT_TEST_F(IndirectListsGpuTest, KeepAllListsEqualCpuDrawOrder)
{
  auto builder = IndirectListBuilder(*renderer_, "Indirect list test");
  for (const auto count : { 1U, 255U, 256U, 257U, 1000U, 70001U }) {
    TRACE_GCHECK_F(([&] -> void {
      const auto draws = MakeList(count);
      const auto list = BuildList(
        builder, draws, DrawVisibilityProducts {}, DrawVisibilityPredicate {});
      ExpectListMatchesCpu(list, draws, {}, DrawVisibilityPredicate {});
    }()),
      fmt::format("{} draws", count));
  }
}

//! When nothing could be culled, a view still shows one LOD of each shape, and
//! a shadow has only what casts one.
NOLINT_TEST_F(IndirectListsGpuTest, ListWithoutCullingHasOnlyWhatCounts)
{
  constexpr auto kShapes = 300U; // Their LODs are in many words.
  constexpr auto kLods = 3U;
  auto rows = std::vector<DrawRow> {};
  auto draws = std::vector<DrawWithState> {};
  auto shown = std::vector<std::uint32_t>((kShapes + 3U) / 4U);
  auto of_view = std::vector<std::uint32_t> {};
  auto of_shadow = std::vector<std::uint32_t> {};
  for (auto shape = 0U; shape < kShapes; ++shape) {
    const auto shown_lod = shape % kLods;
    shown.at(shape / 4U) |= shown_lod << ((shape % 4U) * 8U);
    for (auto lod = 0U; lod < kLods; ++lod) {
      const auto draw = static_cast<std::uint32_t>(rows.size());
      const auto casts = shape % 5U != 0U;
      draws.push_back({ .draw_index = draw, .state = {} });
      rows.push_back({
        .vertex_count = 3U,
        .shape_index = ShapeIndex { shape },
        .lod = lod,
        .passes = casts
          ? PassMask { PassMaskBit::kOpaque, PassMaskBit::kShadowCaster }
          : PassMask { PassMaskBit::kOpaque },
      });
      if (lod == shown_lod) {
        const auto command = { 3U, 1U, 0U, draw };
        of_view.append_range(command);
        if (casts) {
          of_shadow.append_range(command);
        }
      }
    }
  }
  auto builder = IndirectListBuilder(*renderer_, "Indirect list test");
  for (const auto& [needed_passes, expected] : {
         std::pair { PassMask {}, of_view },
         std::pair { PassMask { PassMaskBit::kShadowCaster }, of_shadow },
       }) {
    NextFrame();
    const auto [rows_buffer, rows_srv]
      = MakeUploadBuffer(std::span<const DrawRow>(rows), "Indirect list rows");
    const auto [lods_buffer, lods_srv] = MakeUploadBuffer(
      std::span<const std::uint32_t>(shown), "Indirect list LODs");
    const auto runs
      = builder.Upload(ctx_.frame_sequence, ctx_.frame_slot, draws);
    const auto list = BuildList(builder,
      {
        .runs = runs,
        .draw_rows = rows_srv,
        .shown_lods = lods_srv,
        .needed_passes = needed_passes,
      },
      DrawVisibilityProducts {}, DrawVisibilityPredicate::Drawn());
    EXPECT_THAT(ReadList(list), ::testing::ElementsAre(expected));
  }
}

//! The draws of a scene are in a list for each pipeline. Threads that run
//! together can be in different ones.
NOLINT_TEST_F(IndirectListsGpuTest, RunsCanBeInDifferentLists)
{
  constexpr auto kDraws = 700U;
  constexpr auto kSkipped = 5U; // Entries before each run.
  auto builder = IndirectListBuilder(*renderer_, "Indirect list test");
  auto draws = TestList {};
  for (auto draw = 0U; draw < kDraws; ++draw) {
    draws.vertex_counts.push_back(3U * (draw + 1U));
  }
  NextFrame();
  auto buffers = std::vector<std::shared_ptr<Buffer>> {};
  auto runs = std::vector<DrawRun> {};
  auto next = 0U;
  for (const auto count : { 1U, 3U, 40U, 2U, 300U, 354U }) {
    auto entries = std::vector<std::uint32_t>(kSkipped, ~0U);
    for (auto i = 0U; i < count; ++i) {
      entries.push_back(next);
      draws.draws.push_back({ .draw_index = next++, .state = {} });
    }
    const auto [buffer, srv] = MakeDeviceBuffer(
      std::span<const std::uint32_t>(entries), "Indirect list bin");
    buffers.push_back(buffer);
    runs.push_back({ .list = srv, .first = kSkipped, .count = count });
  }
  ASSERT_EQ(next, kDraws);
  const auto [rows, rows_srv] = MakeRows(draws.vertex_counts);
  const auto list = BuildList(builder, { .runs = runs, .draw_rows = rows_srv },
    DrawVisibilityProducts {}, DrawVisibilityPredicate {});
  ExpectListMatchesCpu(list, draws, {}, DrawVisibilityPredicate {});
}

//! The lists keep exactly the draws whose visibility matches the predicate, in
//! their order within every run.
NOLINT_TEST_F(IndirectListsGpuTest, CompactionMatchesCpuFilter)
{
  auto builder = IndirectListBuilder(*renderer_, "Indirect list test");
  for (const auto count : { 300U, 70001U }) {
    TRACE_GCHECK_F(([&] -> void {
      const auto draws = MakeList(count);
      auto noise = Noise {};
      auto visibility = std::vector<std::uint32_t>(count);
      for (auto& bits : visibility) {
        bits = noise.Next() & 0xFU;
      }
      const auto [buffer, srv] = MakeDeviceBuffer(
        std::span<const std::uint32_t>(visibility), "Indirect list visibility");
      const auto products = DrawVisibilityProducts {
        .buffer = oxygen::observer_ptr<const Buffer> { buffer.get() },
        .srv = srv,
        .draw_count = count,
      };
      for (const auto predicate : {
             DrawVisibilityPredicate { DrawVisibilityBit::kPhase1Drawn },
             DrawVisibilityPredicate::Drawn(),
             DrawVisibilityPredicate { DrawVisibilityBit::kInFrustum },
           }) {
        const auto list = BuildList(builder, draws, products, predicate);
        ExpectListMatchesCpu(list, draws, visibility, predicate);
      }
    }()),
      fmt::format("{} draws", count));
  }
}

//! Building the same list twice produces the same commands and counts.
NOLINT_TEST_F(IndirectListsGpuTest, RebuildsAreIdentical)
{
  auto builder = IndirectListBuilder(*renderer_, "Indirect list test");
  constexpr auto kCount = 5000U;
  const auto draws = MakeList(kCount);
  auto noise = Noise {};
  auto visibility = std::vector<std::uint32_t>(kCount);
  for (auto& bits : visibility) {
    bits = noise.Next() & 0x3U;
  }
  const auto [buffer, srv] = MakeDeviceBuffer(
    std::span<const std::uint32_t>(visibility), "Indirect list visibility");
  const auto products = DrawVisibilityProducts {
    .buffer = oxygen::observer_ptr<const Buffer> { buffer.get() },
    .srv = srv,
    .draw_count = kCount,
  };
  const auto predicate
    = DrawVisibilityPredicate { DrawVisibilityBit::kPhase1Drawn };

  const auto first = ReadList(BuildList(builder, draws, products, predicate));
  const auto second = ReadList(BuildList(builder, draws, products, predicate));
  EXPECT_EQ(first, second);
}

//! An orthographic 64 x 64 view: NDC equals world xy, device depth equals
//! world z, and pixel x = (ndc x + 1) * 32.
class DrawCullGpuTest : public IndirectListsGpuTest {
protected:
  static constexpr float kExtent = 64.0F;

  //! The NDC coordinate of pixel-space position `pixel`.
  static constexpr auto Ndc(const float pixel) -> float
  {
    return (pixel / (kExtent * 0.5F)) - 1.0F;
  }

  //! A box spanning the pixel rect (x0, x1, y0, y1) at depth 0.5.
  static auto PixelBox(const glm::vec4& rect) -> DrawRow
  {
    // Pixel y grows down; NDC y grows up.
    const auto min = glm::vec3 { Ndc(rect.x), -Ndc(rect.w), 0.4F };
    const auto max = glm::vec3 { Ndc(rect.y), -Ndc(rect.z), 0.6F };
    return DrawRow {
      .box_center = (min + max) * 0.5F,
      .box_extent = (max - min) * 0.5F,
    };
  }

  //! Culls `rows`, whose shapes are at `worlds`, and returns each draw's
  //! visibility bits.
  auto Cull(const std::span<const DrawRow> rows,
    const std::span<const glm::mat4> worlds, const glm::mat4& view_projection)
    -> std::vector<std::uint32_t>
  {
    const auto draw_count = static_cast<std::uint32_t>(rows.size());
    const auto [rows_buffer, rows_srv]
      = MakeUploadBuffer(rows, "Cull test rows");
    const auto list = std::views::iota(0U, draw_count)
      | std::ranges::to<std::vector<std::uint32_t>>();
    const auto [list_buffer, list_srv] = MakeUploadBuffer(
      std::span<const std::uint32_t>(list), "Cull test list");
    const auto lods = std::vector<std::uint32_t>(worlds.size());
    const auto [lods_buffer, lods_srv] = MakeUploadBuffer(
      std::span<const std::uint32_t>(lods), "Cull test LODs");
    const auto shapes = MakeShapeRows(worlds);
    const auto [shapes_buffer, shapes_srv]
      = MakeUploadBuffer(std::span<const ShapeRow>(shapes), "Cull test shapes");

    const auto runs = std::array {
      DrawRun { .list = list_srv, .count = draw_count },
    };
    auto frame = oxygen::vortex::PreparedSceneFrame {};
    frame.draw_row_count = draw_count;
    frame.bindless_draw_rows_slot = rows_srv;
    frame.bindless_shown_lods_slot = lods_srv;
    frame.bindless_shape_rows_slot = shapes_srv;

    auto pass = DrawCullPass(*renderer_, "Cull test");
    NextFrame();
    const auto products = SubmitCommands(
      "Cull test", [&](CommandRecorder& recorder) -> DrawVisibilityProducts {
        return pass.RunPhase1(recorder,
          DrawCullInputs {
            .frame_sequence = ctx_.frame_sequence,
            .frame_slot = ctx_.frame_slot,
            .prepared_frame
            = oxygen::observer_ptr<const oxygen::vortex::PreparedSceneFrame> {
                &frame,
              },
            .runs = runs,
            .view_projection = view_projection,
            .viewport = {
              .top_left_x = 0.0F,
              .top_left_y = 0.0F,
              .width = kExtent,
              .height = kExtent,
              .min_depth = 0.0F,
              .max_depth = 1.0F,
            },
            .scissors = {
              .left = 0,
              .top = 0,
              .right = static_cast<std::int32_t>(kExtent),
              .bottom = static_cast<std::int32_t>(kExtent),
            },
          });
      });
    WaitForQueueIdle();
    CHECK_F(products.IsValid());
    return ReadUints(*products.buffer, 0U, rows.size());
  }
};

constexpr auto kDrawn = ToUnderlying(DrawVisibilityBit::kInFrustum)
  | ToUnderlying(DrawVisibilityBit::kPhase1Drawn)
  | ToUnderlying(DrawVisibilityBit::kVisible);

//! A box is culled exactly when the rasterizer would produce no pixel for it:
//! outside a clip plane, or with no pixel center inside its projected rect.
NOLINT_TEST_F(DrawCullGpuTest, CullsBoxesThatCoverNoPixelCenter)
{
  const auto nan = std::numeric_limits<float>::quiet_NaN();
  auto non_finite = PixelBox({ 10.0F, 20.0F, 10.0F, 20.0F });
  non_finite.always_visible = 1U;
  non_finite.box_center.x = nan;
  struct Case {
    const char* name { nullptr };
    DrawRow record;
    std::uint32_t transform { 0U };
    std::uint32_t expected { 0U };
  };
  const auto cases = std::array {
    Case {
      .name="covers many pixels", .record=PixelBox({ 10.0F, 20.0F, 10.0F, 20.0F }), .transform=0U, .expected=kDrawn, },
    // Pixel centers sit at k + 0.5.
    Case {
      .name="between centers in x", .record=PixelBox({ 10.6F, 11.4F, 10.0F, 20.0F }), .transform=0U, .expected=0U, },
    Case {
      .name="between centers in y", .record=PixelBox({ 10.0F, 20.0F, 30.6F, 31.4F }), .transform=0U, .expected=0U, },
    Case { .name="thin box over a center", .record=PixelBox({ 10.45F, 10.55F, 30.45F, 30.55F }),
      .transform=0U, .expected=kDrawn, },
    Case { .name="right of the view", .record=PixelBox({ 64.2F, 70.0F, 10.0F, 20.0F }), .transform=0U, .expected=0U },
    Case { .name="over the last column center", .record=PixelBox({ 63.4F, 70.0F, 10.0F, 20.0F }),
      .transform=0U, .expected=kDrawn, },
    Case { .name="behind the far plane",
      .record=DrawRow { .box_center = { 0.0F, 0.0F, -0.5F },
          .box_extent = { 0.2F, 0.2F, 0.1F },
        },
      .transform=0U, .expected=0U, },
    Case { .name="moved into view by its world matrix",
      .record=PixelBox({ 100.0F, 110.0F, 10.0F, 20.0F }), .transform=1U, .expected=kDrawn, },
    Case { .name="non-finite bounds", .record=non_finite, .transform=0U, .expected=kDrawn },
  };

  auto rows = std::vector<DrawRow> {};
  for (const auto& test_case : cases) {
    rows.push_back(test_case.record);
    rows.back().shape_index = ShapeIndex { test_case.transform };
  }
  // Transform 1 moves pixel x 100 to pixel x 20.
  const auto worlds = std::array {
    glm::mat4 { 1.0F },
    glm::translate(
      glm::mat4 { 1.0F }, glm::vec3 { Ndc(20.0F) - Ndc(100.0F), 0.0F, 0.0F }),
  };
  const auto visibility = Cull(rows, worlds, glm::mat4 { 1.0F });
  for (std::size_t index = 0U; index < cases.size(); ++index) {
    EXPECT_EQ(visibility.at(index), cases.at(index).expected)
      << cases.at(index).name;
  }
}

//! A box crossing the near plane is drawn even though its corners behind the
//! camera have no meaningful projection.
NOLINT_TEST_F(DrawCullGpuTest, BoxCrossingTheNearPlaneIsDrawn)
{
  // Columns of an infinite reversed-Z perspective: clip = (x, y, 0.1, -z), so
  // points with z > 0 are behind the camera.
  const auto projection = glm::mat4 {
    glm::vec4 { 1.0F, 0.0F, 0.0F, 0.0F },
    glm::vec4 { 0.0F, 1.0F, 0.0F, 0.0F },
    glm::vec4 { 0.0F, 0.0F, 0.0F, -1.0F },
    glm::vec4 { 0.0F, 0.0F, 0.1F, 0.0F },
  };
  const auto rows = std::array {
    // Straddles the camera, centered off to the side.
    DrawRow {
      .box_center = { 0.5F, 0.0F, 0.0F },
      .box_extent = { 0.2F, 0.2F, 1.0F },
    },
    // Fully behind the camera.
    DrawRow {
      .box_center = { 0.0F, 0.0F, 5.0F },
      .box_extent = { 0.2F, 0.2F, 1.0F },
    },
  };
  const auto worlds = std::array { glm::mat4 { 1.0F } };
  const auto visibility = Cull(rows, worlds, projection);
  EXPECT_EQ(visibility.at(0), kDrawn);
  EXPECT_EQ(visibility.at(1), 0U);
}

} // namespace
