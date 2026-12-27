//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstdint>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Bindless/Generated.RootSignature.D3D12.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/ShaderType.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/CommandRecording.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/PipelineState.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Vortex/Internal/BindlessRootBindings.h>
#include <Oxygen/Vortex/Passes/Generated.RowWriteContracts.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/Upload/InlineTransfersCoordinator.h>
#include <Oxygen/Vortex/Upload/PersistentStructuredBuffer.h>
#include <Oxygen/Vortex/Upload/StagingProvider.h>

namespace oxygen::vortex {

namespace {

  namespace bindless_d3d12 = oxygen::bindless::generated::d3d12;

  constexpr auto kRootConstants
    = static_cast<std::uint32_t>(bindless_d3d12::RootParam::kRootConstants);
  //! Threads of a group of both kernels, one for each row.
  constexpr auto kRowsPerGroup = 64U;

  auto MakePipeline(std::string kernel) -> graphics::ComputePipelineDesc
  {
    return graphics::ComputePipelineDesc::Builder {}
      .SetComputeShader({
        .stage = ShaderType::kCompute,
        .source_path = "Vortex/RendererCore/RowWrite.hlsl",
        .entry_point = std::move(kernel),
      })
      .SetRootBindings(internal::BuildVortexRootBindings())
      .SetDebugName(std::string { RowWritePass::kName })
      .Build();
  }

} // namespace

RowWritePass::RowWritePass(const observer_ptr<Graphics> gfx,
  upload::StagingProvider& staging,
  const observer_ptr<upload::InlineTransfersCoordinator> inline_transfers)
  : gfx_(gfx)
  , entries_(gfx, staging, std::uint32_t { sizeof(std::uint32_t) },
      inline_transfers, "RowWrite.Entries")
  , constants_(gfx, staging, std::uint32_t { sizeof(RowWriteBatch) },
      inline_transfers, "RowWrite.Constants")
{
}

RowWritePass::~RowWritePass() = default;

auto RowWritePass::MakeBatch(
  upload::PersistentStructuredBuffer<ShapeRow, ShapeIndex>& target,
  const std::span<const PlaceWrite> places) -> std::optional<RowBatch>
{
  auto batch = RowBatch {};
  batch.kernel_ = RowBatch::Kernel::kPlaces;
  batch.target_ = observer_ptr<upload::PersistentBuffer> { &target };
  batch.row_words_ = sizeof(ShapeRow) / sizeof(std::uint32_t);
  batch.row_count_ = static_cast<std::uint32_t>(places.size());
  const auto entries = AllocateEntries(batch, kPlaceWriteWords);
  if (entries.empty()) {
    return std::nullopt;
  }
  std::ranges::copy(
    std::as_bytes(places), std::as_writable_bytes(entries).begin());
  batch.room_
    = std::ranges::max(places, {}, &PlaceWrite::shape).shape.get() + 1U;
  return batch;
}

auto RowWritePass::AllocateEntries(
  RowBatch& batch, const std::uint32_t entry_words) -> std::span<std::uint32_t>
{
  CHECK_NE_F(batch.row_count_, 0U, "a batch without rows");
  if (batch.row_count_ > kMaxBatchRows) {
    LOG_F(ERROR, "{} rows are too many for one batch, which can have {}",
      batch.row_count_, kMaxBatchRows);
    return {};
  }
  const auto words = batch.row_count_ * entry_words;
  const auto allocation = entries_.Allocate(words);
  if (!allocation) {
    return {};
  }
  batch.entries_ = allocation->srv;
  return { static_cast<std::uint32_t*>(allocation->mapped_ptr), words };
}

auto RowWritePass::Write(const std::span<const RowBatch> batches) -> bool
{
  if (batches.empty()) {
    return true;
  }
  const auto has_room
    = std::ranges::all_of(batches, [](const RowBatch& batch) -> bool {
        return batch.target_->Reserve(batch.room_);
      });
  const auto written = has_room && Submit(batches);
  for (const auto& batch : batches) {
    if (written) {
      batch.target_->Commit();
    } else {
      batch.target_->Rollback();
    }
  }
  return written;
}

auto RowWritePass::PublishConstants(const std::span<const RowBatch> batches)
  -> ShaderVisibleIndex
{
  auto constants = std::vector<RowWriteBatch> {};
  constants.reserve(batches.size());
  for (const auto& batch : batches) {
    constants.push_back({
      .entries_srv = batch.entries_,
      .rows_uav = batch.target_->GetUav(),
      .row_words = batch.row_words_,
      .row_count = batch.row_count_,
    });
  }
  const auto allocation
    = constants_.Allocate(static_cast<std::uint32_t>(constants.size()));
  return allocation && allocation->TryWriteRange(std::span { constants })
    ? allocation->srv
    : kInvalidShaderVisibleIndex;
}

auto RowWritePass::Submit(const std::span<const RowBatch> batches) -> bool
{
  const auto constants = PublishConstants(batches);
  if (!constants.IsValid()) {
    return false;
  }
  auto recorder = gfx_->AcquireCommandRecorder(
    gfx_->QueueKeyFor(graphics::QueueRole::kGraphics), kName);
  if (!recorder) {
    LOG_F(ERROR, "The rows that changed cannot be recorded");
    return false;
  }

  // Several batches can go to one buffer, which grows once.
  auto targets = std::vector<observer_ptr<upload::PersistentBuffer>> {};
  targets.reserve(batches.size());
  for (const auto& batch : batches) {
    if (!std::ranges::contains(targets, batch.target_)) {
      targets.push_back(batch.target_);
    }
  }

  for (const auto& target : targets) {
    target->BeginWrite(*recorder);
  }
  recorder->FlushBarriers();

  static const auto kWriteRows = MakePipeline("VortexWriteRowsCS");
  static const auto kWritePlaces = MakePipeline("VortexWritePlacesCS");
  for (const auto& [index, batch] : std::views::enumerate(batches)) {
    recorder->SetPipelineState(
      batch.kernel_ == RowBatch::Kernel::kPlaces ? kWritePlaces : kWriteRows);
    recorder->SetComputeRoot32BitConstant(kRootConstants, constants.get(), 1U);
    recorder->SetComputeRoot32BitConstant(
      kRootConstants, static_cast<std::uint32_t>(index), 0U);
    recorder->Dispatch(
      (batch.row_count_ + kRowsPerGroup - 1U) / kRowsPerGroup, 1U, 1U);
  }

  for (const auto& target : targets) {
    target->EndWrite(*recorder);
  }
  return recorder.Submit();
}

} // namespace oxygen::vortex
