//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <span>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/NamedType.h>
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
#include <Oxygen/Vortex/Upload/PersistentStructuredBuffer.h>
#include <Oxygen/Vortex/Upload/StagingProvider.h>
#include <Oxygen/Vortex/test/Exposure/Fixtures/ExposureGpuFixture.h>
#include <Oxygen/Vortex/test/Exposure/Fixtures/ExposureTestGraphics.h>

namespace oxygen::vortex::testing::exposure {
namespace {

  using RowIndex = NamedType<std::uint32_t, struct RowIndexTag, Comparable>;

  //! It is no multiple of a vector of four, as a shader likes it.
  struct Row {
    std::array<std::uint32_t, 5U> words {};

    auto operator==(const Row&) const -> bool = default;
  };

  //! Writes rows with the real shader, and remembers what should be there.
  class RowWriteGpuTest : public ExposureGpuTest {
  protected:
    static constexpr auto kRows = 300U;

    using Rows = std::map<std::uint32_t, Row>;
    using Readback = std::shared_ptr<graphics::GpuBufferReadback>;

    auto SetUp() -> void override
    {
      ExposureGpuTest::SetUp();
      const auto gfx = observer_ptr { renderer_->GetGraphics().get() };
      auto& staging = renderer_->GetStagingProvider();
      row_pass_ = std::make_unique<RowWritePass>(gfx, staging,
        observer_ptr { &renderer_->GetInlineTransfersCoordinator() });
      rows_
        = std::make_unique<upload::PersistentStructuredBuffer<Row, RowIndex>>(
          gfx, "RowWriteTest.Rows");
      // All of the test is one frame.
      staging.NotifyFrameStart(vortex::internal::RendererTagFactory::Get(),
        frame::SequenceNumber { 1U }, frame::Slot { 0U });
    }

    auto TearDown() -> void override
    {
      WaitForQueueIdle();
      rows_.reset();
      row_pass_.reset();
      ExposureGpuTest::TearDown();
    }

    //! Gives new values to the rows at `indices`, and has the GPU write them.
    auto Change(const std::span<const RowIndex> indices) -> bool
    {
      auto changed = expected_;
      for (const auto index : indices) {
        std::ranges::generate(changed[index.get()].words, std::ref(random_));
      }
      const auto batch = row_pass_->MakeBatch(
        *rows_, indices, [&](const RowIndex index) -> const Row& {
          return changed.at(index.get());
        });
      if (!batch || !row_pass_->Write(std::array { *batch })) {
        return false;
      }
      expected_ = std::move(changed);
      return true;
    }

    //! Has the GPU copy the rows as they are at this place of the queue.
    [[nodiscard]] auto StartReading() -> Readback
    {
      auto readback
        = GetReadbackManager()->CreateBufferReadback("RowWriteTest.Readback");
      CHECK_NOTNULL_F(readback.get());
      const auto& buffer = *rows_->GetBuffer();
      auto recorder = AcquireRecorder("RowWriteTest.Read");
      CHECK_F(recorder->AdoptKnownResourceState(buffer));
      CHECK_F(readback->EnqueueCopy(*recorder, buffer, { 0U, buffer.GetSize() })
          .has_value());
      return readback;
    }

    //! Rows that were never written can have any value.
    static auto Expect(const Readback& readback, const Rows& expected) -> void
    {
      const auto mapped = readback->MapNow();
      ASSERT_HAS_VALUE(mapped);
      const auto bytes = mapped->Bytes();
      ASSERT_GE(bytes.size(), (expected.rbegin()->first + 1U) * sizeof(Row));
      auto wrong = 0U;
      for (const auto& [index, row] : expected) {
        auto read = Row {};
        std::memcpy(
          &read, bytes.subspan(index * sizeof(Row)).data(), sizeof(Row));
        wrong += read == row ? 0U : 1U;
      }
      EXPECT_EQ(wrong, 0U);
    }

    //! That many of the first `kRows` rows, in any order.
    [[nodiscard]] auto SomeRows(const std::size_t count)
      -> std::vector<RowIndex>
    {
      auto indices = std::vector<RowIndex> {};
      for (auto index = 0U; index < kRows; ++index) {
        indices.emplace_back(index);
      }
      std::ranges::shuffle(indices, random_);
      indices.resize(count, RowIndex { 0U });
      return indices;
    }

    // The same in each run.
    // NOLINTNEXTLINE(bugprone-random-generator-seed,cert-msc51-cpp)
    std::mt19937 random_ { 6U };
    Rows expected_;
    std::unique_ptr<RowWritePass> row_pass_;
    std::unique_ptr<upload::PersistentStructuredBuffer<Row, RowIndex>> rows_;
  };

  //! What was recorded before a write reads the rows as they were, also when
  //! the buffer grows meanwhile.
  NOLINT_TEST_F(RowWriteGpuTest, OnlyTheRowsOfABatchChange)
  {
    constexpr auto kSome = 77U;
    ASSERT_TRUE(Change(SomeRows(kRows)));
    const auto first = StartReading();
    const auto first_expected = expected_;

    ASSERT_TRUE(Change(SomeRows(kSome)));
    const auto second = StartReading();
    const auto second_expected = expected_;

    constexpr auto kFar = std::array {
      RowIndex { 5000U },
      RowIndex { 12U },
      RowIndex { 4999U },
    };
    const auto before = rows_->GetSrv();
    ASSERT_TRUE(Change(kFar));
    EXPECT_NE(rows_->GetSrv(), before);
    const auto third = StartReading();

    Expect(first, first_expected);
    Expect(second, second_expected);
    Expect(third, expected_);
  }

  NOLINT_TEST_F(RowWriteGpuTest, FailedWriteThatHadToGrowChangesNothing)
  {
    constexpr auto kFar = std::array { RowIndex { 900U }, RowIndex { 3U } };
    ASSERT_TRUE(Change(SomeRows(kRows)));

    FailureBackend().fail_recorder_name = RowWritePass::kName;
    EXPECT_FALSE(Change(kFar));
    FailureBackend().fail_recorder_name.clear();
    const auto failed = StartReading();
    Expect(failed, expected_);

    ASSERT_TRUE(Change(kFar));
    const auto repeated = StartReading();
    Expect(repeated, expected_);
  }

} // namespace
} // namespace oxygen::vortex::testing::exposure
