//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <Oxygen/Base/NamedType.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Graphics/Common/Buffer.h>
#include <Oxygen/Graphics/Common/Queues.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/Upload/PersistentStructuredBuffer.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/Upload/UploadPolicy.h>
#include <Oxygen/Vortex/Upload/UploaderTag.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fakes/StagingProvider.h>

namespace oxygen::vortex::upload::internal {
auto UploaderTagFactory::Get() noexcept -> UploaderTag
{
  return UploaderTag {};
}
} // namespace oxygen::vortex::upload::internal

namespace oxygen::vortex::internal {
auto RendererTagFactory::Get() noexcept -> RendererTag
{
  return RendererTag {};
}
} // namespace oxygen::vortex::internal

namespace oxygen::vortex::testing {
namespace {

  using RowIndex = NamedType<std::uint32_t, struct RowIndexTag, Comparable>;

  struct Row {
    std::uint32_t first { 0U };
    std::uint32_t second { 0U };
  };

  using RowBuffer = upload::PersistentStructuredBuffer<Row, RowIndex>;

  //! What the pass records and gives to the GPU. What the GPU then writes is
  //! shown by the GPU test.
  class RowWritePassTest : public ::testing::Test {
  protected:
    auto SetUp() -> void override
    {
      constexpr auto kFrames = frame::SlotCount { 2U };
      constexpr auto kAlignment = 16U;
      gfx_ = std::make_shared<FakeGraphics>();
      gfx_->CreateCommandQueues(graphics::SingleQueueStrategy());
      uploader_ = std::make_unique<upload::UploadCoordinator>(
        observer_ptr { gfx_.get() }, upload::DefaultUploadPolicy());
      staging_ = std::make_shared<FakeStagingProvider>(
        upload::internal::UploaderTagFactory::Get(),
        uploader_->CreateRingBufferStaging(kFrames, kAlignment));
      pass_ = std::make_unique<RowWritePass>(
        observer_ptr { gfx_.get() }, *staging_, nullptr);
      const auto tag = internal::RendererTagFactory::Get();
      const auto sequence = frame::SequenceNumber { 1U };
      const auto slot = frame::Slot { 0U };
      uploader_->OnFrameStart(tag, sequence, slot);
      staging_->NotifyFrameStart(tag, sequence, slot);
      rows_ = std::make_unique<RowBuffer>(observer_ptr { gfx_.get() }, "Rows");
    }

    auto TearDown() -> void override
    {
      rows_.reset();
      pass_.reset();
      staging_.reset();
      uploader_.reset();
    }

    [[nodiscard]] static auto RowAt(const RowIndex index) -> Row
    {
      return { .first = index.get() + 100U, .second = index.get() + 200U };
    }

    [[nodiscard]] auto MakeBatch(RowBuffer& target,
      const std::vector<RowIndex>& indices) -> std::optional<RowBatch>
    {
      return pass_->MakeBatch(target, indices, RowAt);
    }

    [[nodiscard]] auto WriteRows(const std::vector<RowIndex>& indices) -> bool
    {
      const auto batch = MakeBatch(*rows_, indices);
      return batch && pass_->Write(std::array { *batch });
    }

    [[nodiscard]] auto Copies() const
      -> std::vector<BufferCommandLog::CopyEvent>&
    {
      return gfx_->buffer_log_.copies;
    }

    std::shared_ptr<FakeGraphics> gfx_;
    std::unique_ptr<upload::UploadCoordinator> uploader_;
    std::shared_ptr<FakeStagingProvider> staging_;
    std::unique_ptr<RowWritePass> pass_;
    std::unique_ptr<RowBuffer> rows_;
  };

  NOLINT_TEST_F(RowWritePassTest, NothingToWriteOpensNoCommandList)
  {
    EXPECT_TRUE(pass_->Write({}));
    EXPECT_TRUE(gfx_->command_lists_.empty());
  }

  NOLINT_TEST_F(RowWritePassTest, BatchHasEachIndexWithItsRow)
  {
    ASSERT_HAS_VALUE(MakeBatch(*rows_, { RowIndex { 7U }, RowIndex { 3U } }));

    const auto bytes = staging_->LastBytes();
    auto words = std::array<std::uint32_t, 6U> {};
    ASSERT_GE(bytes.size(), sizeof(words));
    std::memcpy(words.data(), bytes.data(), sizeof(words));
    EXPECT_THAT(words, ::testing::ElementsAre(7U, 107U, 207U, 3U, 103U, 203U));
  }

  NOLINT_TEST_F(RowWritePassTest, EachBatchIsOneDispatchOfOneCommandList)
  {
    constexpr auto kMany = 130U;
    auto many = std::vector<RowIndex> {};
    for (auto index = 0U; index < kMany; ++index) {
      many.emplace_back(index);
    }
    auto others = RowBuffer { observer_ptr { gfx_.get() }, "Others" };
    const auto first = MakeBatch(*rows_, many);
    const auto second = MakeBatch(others, { RowIndex { 5U } });
    ASSERT_HAS_VALUE(first);
    ASSERT_HAS_VALUE(second);

    ASSERT_TRUE(pass_->Write(std::array { *first, *second }));

    EXPECT_THAT(gfx_->command_lists_,
      ::testing::ElementsAre(std::string { RowWritePass::kName }));
    const auto& dispatches = gfx_->dispatch_log_.dispatches;
    ASSERT_EQ(dispatches.size(), 2U);
    EXPECT_EQ(dispatches.at(0).thread_group_count_x, 3U);
    EXPECT_EQ(dispatches.at(1).thread_group_count_x, 1U);
  }

  //! Two views make draws for one buffer: it grows once, for both.
  NOLINT_TEST_F(RowWritePassTest, BufferOfSeveralBatchesGrowsOnce)
  {
    ASSERT_TRUE(WriteRows({ RowIndex { 0U } }));
    const auto first = MakeBatch(*rows_, { RowIndex { 50U } });
    const auto second = MakeBatch(*rows_, { RowIndex { 500U } });
    ASSERT_HAS_VALUE(first);
    ASSERT_HAS_VALUE(second);
    Copies().clear();

    ASSERT_TRUE(pass_->Write(std::array { *first, *second }));

    EXPECT_EQ(Copies().size(), 1U);
    EXPECT_GE(rows_->GetBuffer()->GetSize(), 501U * sizeof(Row));
  }

  NOLINT_TEST_F(RowWritePassTest, BufferThatGrowsGetsACopyOfAllRows)
  {
    ASSERT_TRUE(WriteRows({ RowIndex { 9U } }));
    const auto before = rows_->GetSrv();
    const auto size = rows_->GetBuffer()->GetSize();
    Copies().clear();

    ASSERT_TRUE(WriteRows({ RowIndex { 2U } }));
    EXPECT_EQ(rows_->GetSrv(), before);
    EXPECT_TRUE(Copies().empty());

    ASSERT_TRUE(WriteRows({ RowIndex { 1000U } }));
    EXPECT_NE(rows_->GetSrv(), before);
    ASSERT_EQ(Copies().size(), 1U);
    EXPECT_EQ(Copies().front().size, size);
    EXPECT_EQ(Copies().front().src_offset, 0U);
    EXPECT_EQ(Copies().front().dst_offset, 0U);
  }

  //! Readers keep the buffer that they have, and the next write works.
  NOLINT_TEST_F(RowWritePassTest, FailedSubmissionLeavesTheBufferAsItWas)
  {
    ASSERT_TRUE(WriteRows({ RowIndex { 0U } }));
    const auto srv = rows_->GetSrv();
    const auto buffer = rows_->GetBuffer();

    for (const auto recording : { false, true }) {
      SCOPED_TRACE(recording);
      gfx_->SetFailRecording(recording);
      gfx_->SetFailSubmission(!recording);
      EXPECT_FALSE(WriteRows({ RowIndex { 1000U } }));
      EXPECT_EQ(rows_->GetSrv(), srv);
      EXPECT_EQ(rows_->GetBuffer(), buffer);
    }
    gfx_->SetFailRecording(false);
    gfx_->SetFailSubmission(false);

    EXPECT_TRUE(WriteRows({ RowIndex { 1000U } }));
    EXPECT_NE(rows_->GetSrv(), srv);
  }

  NOLINT_TEST_F(RowWritePassTest, WithoutUploadMemoryThereIsNoBatch)
  {
    staging_->SetFails(true);
    EXPECT_FALSE(MakeBatch(*rows_, { RowIndex { 0U } }).has_value());

    staging_->SetFails(false);
    const auto batch = MakeBatch(*rows_, { RowIndex { 0U } });
    ASSERT_HAS_VALUE(batch);
    staging_->SetFails(true);
    EXPECT_FALSE(pass_->Write(std::array { *batch }));
    EXPECT_FALSE(rows_->GetSrv().IsValid());
    EXPECT_TRUE(gfx_->command_lists_.empty());
  }

} // namespace
} // namespace oxygen::vortex::testing
