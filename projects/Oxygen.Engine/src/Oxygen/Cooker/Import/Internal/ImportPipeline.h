//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <atomic>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>

#include <Oxygen/Base/ScopeGuard.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/OxCo/Channel.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>

namespace oxygen::content::import {

//! Kinds of import plan items.
enum class PlanItemKind : uint8_t {
  kTextureResource,
  kBufferResource,
  kMaterialAsset,
  kMeshBuild,
  kGeometryAsset,
  kSceneAsset,
};

//! Convert a plan item kind to a string view.
[[nodiscard]] inline auto to_string(PlanItemKind kind) noexcept
  -> std::string_view
{
  switch (kind) {
  case PlanItemKind::kTextureResource:
    return "Texture";
  case PlanItemKind::kBufferResource:
    return "Buffer";
  case PlanItemKind::kMaterialAsset:
    return "Material";
  case PlanItemKind::kMeshBuild:
    return "MeshBuild";
  case PlanItemKind::kGeometryAsset:
    return "Geometry";
  case PlanItemKind::kSceneAsset:
    return "Scene";
  }

  return "Unknown";
}

inline constexpr size_t kPlanKindCount = 6;

//! Progress counters for a resource pipeline.
/*!
 Tracks submitted and completed work items to enable progress reporting.

 ### Invariants

 - All counters are non-negative and use zero as a valid default state.
 - `submitted` counts the work items the input channel took or is taking; an
   item it refuses, or whose submission is cancelled, is not counted.
 - `completed` is monotonically non-decreasing and increments on successful
   results.
 - `failed` is monotonically non-decreasing and increments on failed results.
 - `in_flight = submitted - completed - failed`.
 - When the pipeline is drained: `in_flight == 0` and
   `submitted == completed + failed`.
*/
struct PipelineProgress {
  size_t submitted = 0;
  size_t completed = 0;
  size_t failed = 0;
  size_t in_flight = 0;
  float throughput = 0.0F;
};

//! Counts a pipeline's work items and reports its `PipelineProgress`.
/*!
 The one owner of the progress rules for every pipeline. `Send` and `TrySend`
 count an item into the input channel, and `OnCollected` counts each result
 taken from the output channel.

 An item is counted before it waits on the channel, so a result collected
 while its submission resumes never finds the counts behind it; an item the
 channel refuses, or whose wait is cancelled, is withdrawn.
*/
class PipelineCounters final {
public:
  //! Sends `item` into `channel`, counting it while the channel holds it.
  //! @return Whether the channel took the item.
  template <typename Item>
  auto Send(co::Channel<Item>& channel, Item item) -> co::Co<bool>
  {
    OnSubmitted();
    bool sent = false;
    const ScopeGuard withdraw_unsent([this, &sent] noexcept {
      if (!sent) {
        OnWithdrawn();
      }
    });
    sent = co_await channel.Send(std::move(item));
    co_return sent;
  }

  //! Sends `item` into `channel` without waiting, counting it when taken.
  //! @return Whether the channel took the item.
  template <typename Item>
  auto TrySend(co::Channel<Item>& channel, Item item) -> bool
  {
    if (channel.Closed() || channel.Full()) {
      return false;
    }
    OnSubmitted();
    const bool sent = channel.TrySend(std::move(item));
    if (!sent) {
      OnWithdrawn();
    }
    return sent;
  }

  //! Counts a result taken from the output channel.
  auto OnCollected(const bool success) noexcept -> void
  {
    (success ? completed_ : failed_).fetch_add(1U);
    pending_.fetch_sub(1U);
  }

  //! Whether a counted item has no collected result yet.
  [[nodiscard]] auto HasPending() const noexcept -> bool
  {
    return pending_.load() > 0U;
  }

  //! The counted items without a collected result.
  [[nodiscard]] auto PendingCount() const noexcept -> size_t
  {
    return pending_.load();
  }

  //! The counts. `completed` and `failed` are read before `submitted`, which
  //! counts every item before its result, so `in_flight` never underflows.
  [[nodiscard]] auto Progress() const noexcept -> PipelineProgress
  {
    const auto completed = completed_.load();
    const auto failed = failed_.load();
    const auto submitted = submitted_.load();
    return PipelineProgress {
      .submitted = submitted,
      .completed = completed,
      .failed = failed,
      .in_flight = submitted - completed - failed,
      .throughput = 0.0F,
    };
  }

private:
  auto OnSubmitted() noexcept -> void
  {
    pending_.fetch_add(1U);
    submitted_.fetch_add(1U);
  }

  auto OnWithdrawn() noexcept -> void
  {
    submitted_.fetch_sub(1U);
    pending_.fetch_sub(1U);
  }

  std::atomic<size_t> pending_ { 0U };
  std::atomic<size_t> submitted_ { 0U };
  std::atomic<size_t> completed_ { 0U };
  std::atomic<size_t> failed_ { 0U };
};

//! Concept defining the required API surface of an import pipeline.
/*!
 Every pipeline a job runs (texture, buffer, material, mesh build, geometry,
 scene, script, scripting sidecar, physics and input) satisfies this concept
 with its own `WorkItem` and `WorkResult` types. The planner registers a
 pipeline for a `PlanItemKind` it is given; a pipeline names no kind itself.
*/
template <typename T>
concept ImportPipeline = oxygen::IsTyped<T>
  && std::movable<typename T::WorkItem> && std::movable<typename T::WorkResult>
  && requires(T& pipeline, T::WorkItem item, co::Nursery& nursery) {
       typename T::WorkItem;
       typename T::WorkResult;

       { pipeline.Start(nursery) } -> std::same_as<void>;
       { pipeline.Submit(std::move(item)) } -> std::same_as<co::Co<>>;
       { pipeline.Collect() } -> std::same_as<co::Co<typename T::WorkResult>>;

       { pipeline.HasPending() } -> std::convertible_to<bool>;
       { pipeline.PendingCount() } -> std::convertible_to<size_t>;
       { pipeline.GetProgress() } -> std::same_as<PipelineProgress>;
       { pipeline.OutputQueueSize() } -> std::convertible_to<size_t>;
       { pipeline.OutputQueueCapacity() } -> std::convertible_to<size_t>;
     };

} // namespace oxygen::content::import
