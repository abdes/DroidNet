//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <fmt/format.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Graphics/Common/CommandRecorder.h>
#include <Oxygen/Graphics/Common/CommandRecording.h>
#include <Oxygen/Graphics/Common/Graphics.h>
#include <Oxygen/Graphics/Common/ReadbackErrors.h>
#include <Oxygen/Graphics/Common/ReadbackManager.h>
#include <Oxygen/Graphics/Common/ReadbackTypes.h>
#include <Oxygen/Graphics/Common/Texture.h>
#include <Oxygen/Graphics/Common/Types/QueueRole.h>
#include <Oxygen/Host/HostViews.h>
#include <Oxygen/Host/Internal/ISnapshotSource.h>
#include <Oxygen/Host/Internal/PngEncoder.h>
#include <Oxygen/Host/Internal/ViewSnapshots.h>
#include <Oxygen/Host/ViewPublisher.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/Diagnostics/ViewModeCatalog.h>
#include <Oxygen/Vortex/Types/ViewRenderStatus.h>

namespace oxygen::host {

namespace {

  constexpr std::string_view kSnapshotViewName = "Snapshot";

  //! The view the request names, or the main view.
  auto FindView(const HostViews& views, const std::string_view name)
    -> const vortex::CompositionView*
  {
    const auto found = std::ranges::find_if(
      views.views, [&](const vortex::CompositionView& view) -> bool {
        const bool wanted
          = name.empty() ? views.main == view.id : view.name == name;
        return wanted && view.camera.has_value();
      });
    return found == views.views.end() ? nullptr : std::to_address(found);
  }

  auto NoSuchView(const HostViews& views, const std::string_view name)
    -> std::string
  {
    if (views.views.empty()) {
      return "no scene is shown";
    }
    if (name.empty()) {
      return "there is no main view; name one";
    }
    auto known = std::string {};
    for (const auto& view : views.views) {
      if (view.camera.has_value()) {
        known += known.empty() ? "" : ", ";
        known += view.name;
      }
    }
    return fmt::format("no view is named '{}'; there are: {}", name, known);
  }

  //! Copies the mapped rows without the padding between them.
  auto PackRows(const graphics::MappedTextureReadback& mapped) -> RgbaImage
  {
    const auto& layout = mapped.Layout();
    const auto row_bytes
      = std::size_t { layout.width } * RgbaImage::kBytesPerPixel;
    const auto pitch = static_cast<std::size_t>(layout.row_pitch.get());
    const auto source = std::span(mapped.Data(), pitch * layout.height);
    auto image = RgbaImage {
      .bytes = {},
      .width = layout.width,
      .height = layout.height,
    };
    image.bytes.reserve(row_bytes * layout.height);
    for (std::size_t row = 0U; row < layout.height; ++row) {
      image.bytes.append_range(source.subspan(row * pitch, row_bytes));
    }
    return image;
  }

  //! A copy of `source` that renders in `mode`, for nobody but a snapshot.
  /*!
   It is exposed as its source is, so that a dark scene is as dark in both. Its
   temporal state is its own and goes with it, so the source keeps its history.
  */
  auto MakeSnapshotView(const vortex::CompositionView& source, const ViewId id,
    const vortex::ViewModeInfo& mode) -> vortex::CompositionView
  {
    auto view = source;
    view.name = kSnapshotViewName;
    view.id = id;
    view.render_settings.render_mode = mode.render_mode;
    view.render_settings.shader_debug_mode = mode.shader_debug_mode;
    if (source.view_state_handle
      != vortex::CompositionView::kInvalidViewStateHandle) {
      // Only a view with a state of its own may use the exposure of another.
      view.view_state_handle
        = vortex::CompositionView::ViewStateHandle { id.get() };
      if (source.exposure_source_view_id == kInvalidViewId) {
        view.exposure_source_view_id = source.id;
      }
    }
    // The outputs belong to the source; two views cannot produce them.
    view.produced_aux_outputs.clear();
    view.consumed_aux_outputs.clear();
    return view;
  }

  //! Whether the image of a view is the one of `frame`. The renderer keeps the
  //! outcome, and the image, of an earlier frame when it skips a view.
  auto ShowsFrame(const std::optional<vortex::ViewRenderStatus>& status,
    const frame::SequenceNumber frame) -> bool
  {
    return status && status->state == vortex::ViewRenderState::kSubmitted
      && status->frame_sequence == frame;
  }

} // namespace

//! A request on its way: asked for, rendered by a frame, then copied.
struct ViewSnapshots::Job {
  SnapshotRequest request;
  std::shared_ptr<Snapshot> snapshot;
  //! The view whose image is taken; invalid until a frame serves the request.
  ViewId view { kInvalidViewId };
  //! The copy on its way from the GPU; null until it is recorded.
  std::shared_ptr<graphics::GpuTextureReadback> readback;

  auto Fail(std::string why) const -> void
  {
    snapshot->failure = std::move(why);
    snapshot->done.Trigger();
  }
  [[nodiscard]] auto IsDone() const noexcept -> bool
  {
    return snapshot->done.Triggered();
  }
};

ViewSnapshots::ViewSnapshots(
  const observer_ptr<ViewPublisher> publisher, std::weak_ptr<Graphics> gfx)
  : publisher_(publisher)
  , gfx_weak_(std::move(gfx))
{
  CHECK_NOTNULL_F(publisher_);
}

ViewSnapshots::~ViewSnapshots() { Shutdown(); }

auto ViewSnapshots::Take(SnapshotRequest request) -> std::shared_ptr<Snapshot>
{
  auto job = std::make_unique<Job>();
  job->request = std::move(request);
  job->snapshot = std::make_shared<Snapshot>();
  auto snapshot = job->snapshot;
  jobs_.push_back(std::move(job));
  return snapshot;
}

auto ViewSnapshots::AddViews(
  HostViews& views, const frame::SequenceNumber frame) -> void
{
  bool added = false;
  for (const auto& job : jobs_) {
    if (job->view != kInvalidViewId || job->IsDone()) {
      continue;
    }
    const auto is_shown_image = job->request.mode == kShownMode;
    if (added && !is_shown_image) {
      // Its turn comes in the next frame.
      continue;
    }
    const auto* const source = FindView(views, job->request.view);
    if (source == nullptr) {
      job->Fail(NoSuchView(views, job->request.view));
      continue;
    }
    job->snapshot->view = std::string(source->name);
    job->snapshot->frame = frame;
    if (is_shown_image) {
      job->view = source->id;
      continue;
    }
    const auto* const mode = vortex::FindViewModeInfo(job->request.mode);
    if (mode == nullptr || !mode->supported) {
      job->Fail(fmt::format("'{}' is not a view mode", job->request.mode));
      continue;
    }
    job->view = UnusedViewId();
    views.offscreen.push_back(MakeSnapshotView(*source, job->view, *mode));
    added = true;
  }
}

auto ViewSnapshots::Collect() -> void
{
  for (const auto& job : jobs_) {
    if (job->IsDone() || job->view == kInvalidViewId) {
      continue;
    }
    if (job->readback == nullptr) {
      RecordCopy(*job);
    } else {
      FinishCopy(*job);
    }
  }
  std::erase_if(jobs_, [](const auto& job) -> bool { return job->IsDone(); });
}

auto ViewSnapshots::Shutdown() -> void
{
  for (const auto& job : jobs_) {
    if (!job->IsDone()) {
      job->Fail("the application is shutting down");
    }
  }
  jobs_.clear();
}

auto ViewSnapshots::RecordCopy(Job& job) -> void
{
  const auto status = publisher_->GetViewStatus(job.view);
  const auto texture = publisher_->GetViewImage(job.view);
  if (!ShowsFrame(status, job.snapshot->frame) || texture == nullptr) {
    job.Fail("the view was not rendered; the log says why");
    return;
  }
  if (texture->GetDescriptor().format != Format::kRGBA8UNorm) {
    job.Fail("the view's image has a format that cannot be saved");
    return;
  }
  const auto gfx = gfx_weak_.lock();
  const auto readbacks = gfx ? gfx->GetReadbackManager() : nullptr;
  if (!readbacks) {
    job.Fail("this graphics backend cannot read images back");
    return;
  }

  auto readback = readbacks->CreateTextureReadback("Host.Snapshot");
  auto recording = gfx->AcquireCommandRecorder(
    gfx->QueueKeyFor(graphics::QueueRole::kGraphics), "Host Snapshot");
  if (readback == nullptr || !recording) {
    job.Fail("the image could not be copied from the GPU");
    return;
  }
  if (!recording->AdoptKnownResourceState(*texture)) {
    recording->BeginTrackingResourceState(
      *texture, texture->GetDescriptor().initial_state);
  }
  if (const auto ticket = readback->EnqueueCopy(*recording, *texture);
    !ticket) {
    job.Fail(fmt::format("the image could not be copied from the GPU: {}",
      graphics::to_string(ticket.error())));
    return;
  }
  job.readback = std::move(readback);
}

auto ViewSnapshots::FinishCopy(Job& job) -> void
{
  const auto ready = job.readback->IsReady();
  if (ready && !*ready) {
    return;
  }
  if (ready) {
    if (const auto mapped = job.readback->TryMap()) {
      job.snapshot->image = PackRows(*mapped);
      job.snapshot->done.Trigger();
      return;
    }
  }
  job.Fail("the image could not be read back from the GPU");
}

auto ViewSnapshots::UnusedViewId() const -> ViewId
{
  // Ids belong to names for good, so the names are used again.
  for (std::size_t index = 0U;; ++index) {
    const auto id = publisher_->GetOrCreateViewId(
      fmt::format("{}.{}", kSnapshotViewName, index));
    if (!std::ranges::contains(
          jobs_, id, [](const auto& job) -> ViewId { return job->view; })) {
      return id;
    }
  }
}

} // namespace oxygen::host
