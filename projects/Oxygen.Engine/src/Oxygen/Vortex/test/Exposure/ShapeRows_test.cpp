//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstring>
#include <ranges>
#include <vector>

#include <glm/ext/matrix_float4x4.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/ReadbackManager.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Renderer.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/Upload/PersistentStructuredBuffer.h>
#include <Oxygen/Vortex/Upload/StagingProvider.h>
#include <Oxygen/Vortex/test/Exposure/Fixtures/ExposureGpuFixture.h>

namespace oxygen::vortex::testing::exposure {
namespace {

  using ShapeBuffer = upload::PersistentStructuredBuffer<ShapeRow, ShapeIndex>;

  //! Turned, and with another scale on each axis.
  auto PlaceAt(const float x, const glm::vec3& scale) -> glm::mat4
  {
    const auto moved
      = glm::translate(glm::mat4 { 1.0F }, glm::vec3 { x, -2.0F, 3.5F });
    const auto turned = glm::rotate(
      moved, 0.7F, glm::normalize(glm::vec3 { 1.0F, 2.0F, 3.0F }));
    return glm::scale(turned, scale);
  }

  auto NormalsOf(const glm::mat4& world) -> glm::mat4
  {
    return glm::mat4 { glm::transpose(glm::inverse(glm::mat3 { world })) };
  }

  auto RowAt(const glm::mat4& world, const glm::mat4& last_world) -> ShapeRow
  {
    return {
      .world = world,
      .last_world = last_world,
      .normals = NormalsOf(world),
    };
  }

  auto IsNear(const glm::mat4& value, const glm::mat4& expected) -> bool
  {
    constexpr auto kError = 1.0e-4F;
    for (auto column = 0; column < 4; ++column) {
      if (glm::distance(value[column], expected[column]) > kError) {
        return false;
      }
    }
    return true;
  }

  //! What becomes of the last place, the normals that the GPU makes, and what
  //! is known of its past.
  NOLINT_TEST_F(ExposureGpuTest, ShapeRowsKeepTheirLastPlace)
  {
    const auto gfx = observer_ptr { renderer_->GetGraphics().get() };
    auto& staging = renderer_->GetStagingProvider();
    auto pass = RowWritePass { gfx, staging,
      observer_ptr { &renderer_->GetInlineTransfersCoordinator() } };
    auto shapes = ShapeBuffer { gfx, "ShapeRowsTest.Rows" };
    staging.NotifyFrameStart(vortex::internal::RendererTagFactory::Get(),
      frame::SequenceNumber { 1U }, frame::Slot { 0U });
    const auto write = [&](const std::vector<PlaceWrite>& places) -> bool {
      const auto batch = pass.MakeBatch(shapes, places);
      return batch && pass.Write(std::array { *batch });
    };

    constexpr auto kScale = glm::vec3 { 0.5F, 2.0F, 3.0F };
    constexpr auto kMirror = glm::vec3 { -1.0F, 2.0F, 1.0F };
    constexpr auto kFlat = glm::vec3 { 1.0F, 0.0F, 1.0F };
    const auto a = PlaceAt(1.0F, kScale);
    const auto b = PlaceAt(20.0F, kMirror);
    const auto c = PlaceAt(-5.0F, kScale);
    const auto flat = PlaceAt(4.0F, kFlat);
    // The index is what happens to the shape. The last two are new.
    constexpr auto kShapes = 6U;
    auto first = std::vector<PlaceWrite> {};
    for (auto index = 0U; index < 4U; ++index) {
      first.push_back({ .shape = ShapeIndex { index }, .world = a });
    }
    ASSERT_TRUE(write(first));
    ASSERT_TRUE(write({
      { .shape = ShapeIndex { 3U }, .change = PlaceChange::kRest },
      { .shape = ShapeIndex { 1U }, .change = PlaceChange::kMove, .world = b },
      { .shape = ShapeIndex { 0U }, .change = PlaceChange::kReset, .world = b },
      { .shape = ShapeIndex { 2U }, .change = PlaceChange::kMove, .world = b },
      { .shape = ShapeIndex { 4U }, .world = flat },
      { .shape = ShapeIndex { 5U }, .world = c },
    }));
    ASSERT_TRUE(write({
      { .shape = ShapeIndex { 1U },
        .change = PlaceChange::kRest,
        .has_moved = 1U },
      { .shape = ShapeIndex { 2U },
        .change = PlaceChange::kCorrect,
        .has_moved = 1U,
        .world = c },
      { .shape = ShapeIndex { 5U },
        .change = PlaceChange::kKeep,
        .has_moved = 1U },
    }));

    auto readback
      = GetReadbackManager()->CreateBufferReadback("ShapeRowsTest.Readback");
    ASSERT_NE(readback, nullptr);
    {
      const auto& buffer = *shapes.GetBuffer();
      auto recorder = AcquireRecorder("ShapeRowsTest.Read");
      ASSERT_TRUE(recorder->AdoptKnownResourceState(buffer));
      ASSERT_TRUE(
        readback->EnqueueCopy(*recorder, buffer, { 0U, buffer.GetSize() })
          .has_value());
    }
    const auto mapped = readback->MapNow();
    ASSERT_HAS_VALUE(mapped);
    auto rows = std::array<ShapeRow, kShapes> {};
    ASSERT_GE(mapped->Bytes().size(), sizeof(rows));
    std::memcpy(rows.data(), mapped->Bytes().data(), sizeof(rows));
    WaitForQueueIdle();

    constexpr auto kHasMoved = std::array { 0U, 1U, 1U, 0U, 0U, 1U };
    // What is flat has no normals of its own.
    const auto expected = std::array<ShapeRow, kShapes> {
      RowAt(b, b),
      RowAt(b, b),
      RowAt(c, a),
      RowAt(a, a),
      ShapeRow { .world = flat, .last_world = flat },
      RowAt(c, c),
    };
    for (const auto& [index, row, wanted, has_moved] :
      std::views::zip(std::views::iota(0U), rows, expected, kHasMoved)) {
      SCOPED_TRACE(index);
      EXPECT_EQ(row.world, wanted.world);
      EXPECT_EQ(row.last_world, wanted.last_world);
      EXPECT_TRUE(IsNear(row.normals, wanted.normals));
      EXPECT_EQ(row.has_moved, has_moved);
    }
  }

} // namespace
} // namespace oxygen::vortex::testing::exposure
