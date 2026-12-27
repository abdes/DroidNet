//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Host/HostViews.h>
#include <Oxygen/Host/PngEncoder.h>
#include <Oxygen/Host/api_export.h>
#include <Oxygen/OxCo/Event.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/Diagnostics/ViewModeCatalog.h>
#include <Oxygen/Vortex/Types/ViewRenderStatus.h>

namespace oxygen {
class Graphics;
} // namespace oxygen

namespace oxygen::host {

class ViewPublisher;

//! The mode that takes a view's own image, as it is shown.
inline constexpr std::string_view kShownMode = "shown";

//! A view to take an image of, and how to render it.
struct SnapshotRequest {
  //! The view's name; empty for the main view.
  std::string view;
  //! `kShownMode`, or the name of a view mode the scene is rendered in once
  //! more, through the same camera and in the same frame.
  std::string mode { kShownMode };
};

//! The outcome of a snapshot, valid once `done` is triggered.
struct Snapshot {
  co::Event done;
  //! Why there is no image; empty when there is one.
  std::string failure;
  RgbaImage image;
  //! The name of the view and the frame the image shows.
  std::string view;
  frame::SequenceNumber frame { 0U };
};

//! A copy of `source` that renders in `mode`, for nobody but a snapshot.
/*!
 It is exposed as its source is, so that a dark scene is as dark in both. Its
 temporal state is its own and goes with it, so the source keeps its history.
*/
OXGN_HOST_NDAPI auto MakeSnapshotView(const vortex::CompositionView& source,
  ViewId id, const vortex::ViewModeInfo& mode) -> vortex::CompositionView;

//! Whether the image of a view is the one of `frame`. The renderer keeps the
//! outcome, and the image, of an earlier frame when it skips a view.
OXGN_HOST_NDAPI auto ShowsFrame(
  const std::optional<vortex::ViewRenderStatus>& status,
  frame::SequenceNumber frame) -> bool;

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
class ViewSnapshots final {
public:
  //! The publisher must outlive the snapshots.
  OXGN_HOST_API ViewSnapshots(
    observer_ptr<ViewPublisher> publisher, std::weak_ptr<Graphics> gfx);
  OXGN_HOST_API ~ViewSnapshots();

  OXYGEN_MAKE_NON_COPYABLE(ViewSnapshots)
  OXYGEN_MAKE_NON_MOVABLE(ViewSnapshots)

  //! Asks for an image. The caller waits for `done`; it needs nothing else of
  //! this object, which may be gone by then.
  OXGN_HOST_NDAPI auto Take(SnapshotRequest request)
    -> std::shared_ptr<Snapshot>;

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
