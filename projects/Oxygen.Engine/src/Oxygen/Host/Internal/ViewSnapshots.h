//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Host/HostViews.h>
#include <Oxygen/Host/Internal/ISnapshotSource.h>
#include <Oxygen/Host/api_export.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::host {

class ViewPublisher;

//! Takes images of the views a host renders, as the renderer drew them.
/*!
 A request is served by the next frame. `AddViews` finds the view it names, or
 adds an offscreen copy in another view mode; `Collect`, at the start of the
 frame after, copies the finished image out of its texture, and hands it over
 as soon as the GPU has done so. No frame waits for it. A frame renders at most
 one such copy, because each one costs a whole view; the others follow in the
 next frames.

 Used on the engine thread only.
*/
class ViewSnapshots final : public ISnapshotSource {
public:
  //! The publisher must outlive the snapshots.
  OXGN_HOST_API ViewSnapshots(
    observer_ptr<ViewPublisher> publisher, std::weak_ptr<Graphics> gfx);
  OXGN_HOST_API ~ViewSnapshots() override;

  OXYGEN_MAKE_NON_COPYABLE(ViewSnapshots)
  OXYGEN_MAKE_NON_MOVABLE(ViewSnapshots)

  OXGN_HOST_NDAPI auto Take(SnapshotRequest request)
    -> std::shared_ptr<Snapshot> override;

  //! Serves the open requests with the views of `frame`.
  OXGN_HOST_API auto AddViews(HostViews& views, frame::SequenceNumber frame)
    -> void;

  //! Moves the snapshots of earlier frames on; at frame start, before the
  //! publisher begins its frame.
  OXGN_HOST_API auto Collect() -> void;

  //! Fails every open request.
  OXGN_HOST_API auto Shutdown() -> void;

private:
  struct Job;

  auto RecordCopy(Job& job) -> void;
  auto FinishCopy(Job& job) -> void;
  [[nodiscard]] auto UnusedViewId() const -> ViewId;

  observer_ptr<ViewPublisher> publisher_;
  std::weak_ptr<Graphics> gfx_weak_;
  std::vector<std::unique_ptr<Job>> jobs_;
};

} // namespace oxygen::host
