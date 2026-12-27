//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <stop_token>
#include <string>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Cooker/Import/ImportReport.h>
#include <Oxygen/Cooker/Import/Internal/ImportPipeline.h>
#include <Oxygen/Cooker/api_export.h>
#include <Oxygen/OxCo/Channel.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/Serio/ByteBuffer.h>

namespace oxygen::content::import {

class ImportSession;

//! Pipeline that cooks one input source (`*.input.json`) per work item.
/*!
 The source declares actions and mapping contexts. Each one is cooked under
 the source's identity, its path without `.json`: the action `Jump` of
 `/Content/Input/Player.input.json` becomes
 `/Content/Input/Player.input/Jump.oiact`, and contexts get `.oimap`.

 A mapping names its action by a name this source declares, or by a virtual
 path ending in `.oiact` that resolves through the request's cooked root and
 its cooked context roots. Every trigger of a mapping is cooked into the
 context, including the action a chord or chain trigger links to.

 The item fails, with the reason in the session's diagnostics, when the
 request has no input payload, the source breaks its schema or contract, a
 referenced action does not resolve or is not an action, or a descriptor
 cannot be written. Nothing is written when an action does not resolve.
*/
class InputImportPipeline final : public Object {
  OXYGEN_TYPED(InputImportPipeline)

public:
  struct Config final {
    size_t queue_capacity = 64;
    uint32_t worker_count = 2;
  };

  struct WorkItem final {
    std::string source_id;
    serio::ByteBuffer source_bytes;
    observer_ptr<ImportSession> session;
    std::stop_token stop_token;
  };

  struct WorkResult final {
    std::string source_id;
    ImportWorkItemTelemetry telemetry;
    bool success = false;
  };

  OXGN_COOK_API InputImportPipeline();
  OXGN_COOK_API explicit InputImportPipeline(Config config);
  OXGN_COOK_API ~InputImportPipeline() override;

  OXYGEN_MAKE_NON_COPYABLE(InputImportPipeline)
  OXYGEN_MAKE_NON_MOVABLE(InputImportPipeline)

  OXGN_COOK_API auto Start(co::Nursery& nursery) -> void;
  OXGN_COOK_NDAPI auto Submit(WorkItem item) -> co::Co<>;
  OXGN_COOK_NDAPI auto TrySubmit(WorkItem item) -> bool;
  OXGN_COOK_NDAPI auto Collect() -> co::Co<WorkResult>;
  OXGN_COOK_API auto Close() -> void;

  OXGN_COOK_NDAPI auto HasPending() const noexcept -> bool;
  OXGN_COOK_NDAPI auto PendingCount() const noexcept -> size_t;
  OXGN_COOK_NDAPI auto GetProgress() const noexcept -> PipelineProgress;
  OXGN_COOK_NDAPI auto OutputQueueSize() const noexcept -> size_t
  {
    return output_channel_.Size();
  }
  OXGN_COOK_NDAPI auto OutputQueueCapacity() const noexcept -> size_t
  {
    return config_.queue_capacity;
  }

private:
  [[nodiscard]] auto Worker() -> co::Co<>;
  [[nodiscard]] auto Process(WorkItem& item) -> co::Co<bool>;
  auto ReportCancelled(WorkItem item) -> co::Co<>;

  Config config_ {};
  co::Channel<WorkItem> input_channel_;
  co::Channel<WorkResult> output_channel_;
  PipelineCounters counters_;
  bool started_ = false;
};

static_assert(ImportPipeline<InputImportPipeline>);

} // namespace oxygen::content::import
