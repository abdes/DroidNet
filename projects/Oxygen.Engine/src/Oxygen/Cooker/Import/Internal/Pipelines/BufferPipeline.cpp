//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stop_token>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Sha256.h> // IWYU pragma: keep
#include <Oxygen/Cooker/Import/HashedBytes.h>
#include <Oxygen/Cooker/Import/ImportReport.h>
#include <Oxygen/Cooker/Import/Internal/ImportPipeline.h>
#include <Oxygen/Cooker/Import/Internal/Pipelines/BufferPipeline.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/ThreadPool.h>

namespace oxygen::content::import {

namespace {

  [[nodiscard]] auto IsStopRequested(const std::stop_token& token) noexcept
    -> bool
  {
    return token.stop_possible() && token.stop_requested();
  }

} // namespace

BufferPipeline::BufferPipeline(co::ThreadPool& thread_pool)
  : BufferPipeline(thread_pool, Config {})
{
}

BufferPipeline::BufferPipeline(co::ThreadPool& thread_pool, Config config)
  : thread_pool_(thread_pool)
  , config_(config)
  , input_channel_(config.queue_capacity)
  , output_channel_(config.queue_capacity)
{
}

BufferPipeline::~BufferPipeline()
{
  if (started_) {
    DLOG_IF_F(
      WARNING, HasPending(), "Destroyed with {} pending items", PendingCount());
  }

  input_channel_.Close();
  output_channel_.Close();
}

auto BufferPipeline::Start(co::Nursery& nursery) -> void
{
  DCHECK_F(!started_, "BufferPipeline::Start() called more than once");
  started_ = true;

  const auto worker_count = std::max(1U, config_.worker_count);
  running_workers_ = worker_count;
  for (uint32_t i = 0; i < worker_count; ++i) {
    nursery.Start([this] -> co::Co<> { co_await Worker(); });
  }
}

auto BufferPipeline::Submit(WorkItem item) -> co::Co<>
{
  const auto source_id = item.source_id;
  if (!co_await counters_.Send(input_channel_, std::move(item))) {
    LOG_F(
      WARNING, "BufferPipeline::Submit after close dropped '{}'", source_id);
  }
}

auto BufferPipeline::TrySubmit(WorkItem item) -> bool
{
  return counters_.TrySend(input_channel_, std::move(item));
}

auto BufferPipeline::Collect() -> co::Co<WorkResult>
{
  auto maybe_result = co_await CollectNext();
  if (!maybe_result.has_value()) {
    co_return WorkResult {
      .source_id = {},
      .cooked = {},
      .diagnostics = {},
      .success = false,
    };
  }
  co_return std::move(*maybe_result);
}

auto BufferPipeline::CollectNext() -> co::Co<std::optional<WorkResult>>
{
  auto maybe_result = co_await output_channel_.Receive();
  if (!maybe_result.has_value()) {
    co_return std::nullopt;
  }

  counters_.OnCollected(maybe_result->success);
  co_return maybe_result;
}

auto BufferPipeline::Close() -> void { input_channel_.Close(); }

auto BufferPipeline::HasPending() const noexcept -> bool
{
  return counters_.HasPending();
}

auto BufferPipeline::PendingCount() const noexcept -> size_t
{
  return counters_.PendingCount();
}

auto BufferPipeline::GetProgress() const noexcept -> PipelineProgress
{
  return counters_.Progress();
}

auto BufferPipeline::Worker() -> co::Co<>
{
  const auto MakeDuration
    = [](const std::chrono::steady_clock::time_point start,
        const std::chrono::steady_clock::time_point end)
    -> std::chrono::microseconds {
    return std::chrono::duration_cast<std::chrono::microseconds>(end - start);
  };

  while (true) {
    auto maybe_item = co_await input_channel_.Receive();
    if (!maybe_item.has_value()) {
      break;
    }

    auto item = std::move(*maybe_item);

    if (IsStopRequested(item.stop_token)) {
      co_await ReportCancelled(std::move(item));
      continue;
    }

    if (item.on_started) {
      item.on_started();
    }

    DLOG_F(1, "processing {}", item.source_id);
    const auto cook_start = std::chrono::steady_clock::now();

    const auto hashed = co_await HashBytes(item);

    if (!hashed || IsStopRequested(item.stop_token)) {
      co_await ReportCancelled(std::move(item));
      continue;
    }

    WorkResult result {
      .source_id = std::move(item.source_id),
      .cooked = std::move(item.cooked),
      .diagnostics = {},
      .telemetry = ImportWorkItemTelemetry {
        .cook_duration = MakeDuration(
          cook_start, std::chrono::steady_clock::now()),
      },
      .success = true,
    };
    if (item.on_finished) {
      item.on_finished();
    }
    co_await output_channel_.Send(std::move(result));
  }

  // No worker is left to send: the results queued so far stay collectable.
  --running_workers_;
  if (running_workers_ == 0U) {
    output_channel_.Close();
  }
  co_return;
}

auto BufferPipeline::ReportCancelled(WorkItem item) -> co::Co<>
{
  // A cancelled item cooks nothing, even when its bytes were hashed before
  // the stop arrived.
  WorkResult canceled {
    .source_id = std::move(item.source_id),
    .cooked = {},
    .diagnostics = {},
    .success = false,
  };
  if (item.on_finished) {
    item.on_finished();
  }
  co_await output_channel_.Send(std::move(canceled));
}

auto BufferPipeline::HashBytes(WorkItem& item) -> co::Co<bool>
{
  if (IsStopRequested(item.stop_token)) {
    co_return false;
  }

  const std::string source_id = item.source_id;
  auto hashed = co_await thread_pool_.Run(
    [bytes = std::move(item.bytes), stop_token = item.stop_token, source_id](
      co::ThreadPool::CancelToken canceled) mutable noexcept
      -> std::optional<HashedBytes> {
      if (IsStopRequested(stop_token) || canceled) {
        return std::nullopt;
      }

      auto result = HashedBytes(std::move(bytes));
      DLOG_F(
        2, "hashed {} -> {}", source_id, base::ToHexString(result.Sha256()));
      return result;
    });
  if (!hashed) {
    co_return false;
  }
  item.cooked.data = std::move(*hashed);
  co_return true;
}

} // namespace oxygen::content::import
