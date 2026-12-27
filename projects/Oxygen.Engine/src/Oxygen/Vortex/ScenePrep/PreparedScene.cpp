//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/ScenePrep/ChangedRows.h>
#include <Oxygen/Vortex/ScenePrep/PreparedScene.h>
#include <Oxygen/Vortex/ScenePrep/SceneDraws.h>
#include <Oxygen/Vortex/ScenePrep/SceneStages.h>
#include <Oxygen/Vortex/ScenePrep/ViewDraws.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/ShadowCaster.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>

namespace oxygen::vortex::sceneprep {

PreparedScene::PreparedScene(
  const observer_ptr<Graphics> gfx, std::weak_ptr<const scene::Scene> scene)
  : gfx_(gfx)
  , scene_(std::move(scene))
  , rows_(gfx)
  , draws_(gfx)
{
}

PreparedScene::~PreparedScene() = default;

auto PreparedScene::OnFrameStart(const frame::Slot slot) -> void
{
  rows_.OnFrameStart(slot);
  draws_.OnFrameStart(slot);
  for (const auto view : passing_views_) {
    views_.erase(view);
  }
  passing_views_.clear();
}

auto PreparedScene::Prepare(const frame::SequenceNumber frame) -> void
{
  const auto scene = scene_.lock();
  CHECK_F(scene != nullptr, "a scene that has ended is prepared");

  const auto was_sent = std::exchange(sent_, false);
  if (!was_sent) {
    ForgetUnsent();
  }

  const auto outdated = FindOutdated(*scene);

  auto changed_last = ChangedRows<ShapeIndex> {};
  if (!frame_ || frame_->number != frame) {
    // Shadows still have to know what changed when the scene was not drawn.
    changed_last = was_sent ? std::exchange(changed_, {}) : changed_;
    frame_ = SceneFrame {
      .number = frame,
      .follows_last = frame_ && frame_->number.get() + 1U == frame.get(),
    };
  }
  writes_ = TransformResolveStage(
    *frame_, outdated, changed_last, shapes_, rows_, changed_);
  UpdateLodInputs(outdated, shapes_, rows_, lod_inputs_);
  draws_.Update(outdated, shapes_);
}

auto PreparedScene::FindOutdated(const scene::Scene& scene) -> OutdatedShapes
{
  const auto now = SceneRevisions {
    .looks = scene.GetLookRevision(),
    .places = scene.GetPlaceRevision(),
    .starts = scene.GetStartRevision(),
  };
  if (seen_ == now) {
    return {};
  }
  auto outdated = ExtractionPreFilter(scene, shapes_);
  // Those that wait are looked at again, whatever the scene says then.
  seen_ = outdated.some_wait ? std::nullopt : std::optional { now };
  return outdated;
}

//! The next run finds these rows out of date, and writes them without a motion.
auto PreparedScene::ForgetUnsent() -> void
{
  for (const auto& write : writes_) {
    shapes_.ForgetPlace(rows_.At(write.shape).node);
  }
  writes_.clear();
  seen_.reset();
}

auto PreparedScene::StartView(const ViewId view, const bool keeps_state)
  -> SceneView&
{
  if (!keeps_state) {
    views_.erase(view);
    passing_views_.push_back(view);
  }
  return views_.try_emplace(view, gfx_).first->second;
}

auto PreparedScene::PrepareDraws(
  SceneView& view, const ViewDepth& depth, const DrawContent& content) -> void
{
  const auto scene = scene_.lock();
  CHECK_F(scene != nullptr, "a scene that has ended is prepared");
  draws_.MakeMissing(*scene, rows_, view.lods, content, changed_);
  view.draws.Sort(draws_, rows_, view.lods, depth);
}

auto PreparedScene::MakeBatches(RowWritePass& row_write_pass)
  -> std::optional<std::vector<RowBatch>>
{
  auto batches = std::vector<RowBatch> {};
  if (!writes_.empty()) {
    const auto places = row_write_pass.MakeBatch(rows_.OnGpu(), writes_);
    if (!places) {
      return std::nullopt;
    }
    batches.push_back(*places);
  }
  auto has_memory = draws_.AddBatches(row_write_pass, batches);
  for (auto& [_, view] : views_) {
    has_memory = has_memory && view.draws.AddBatches(row_write_pass, batches)
      && view.lods_on_gpu.AddBatches(view.lods, row_write_pass, batches);
  }
  return has_memory ? std::optional { std::move(batches) } : std::nullopt;
}

auto PreparedScene::SendChanges(RowWritePass& row_write_pass) -> bool
{
  draws_.ReleaseOutdated();
  const auto batches = MakeBatches(row_write_pass);
  if (!batches || !row_write_pass.Write(*batches)) {
    LOG_F(ERROR,
      "The places of {} shapes and the rows of {} draws cannot be sent, and "
      "are tried again",
      writes_.size(), draws_.Rows().UnsentCount());
    return false;
  }
  sent_bytes_ += writes_.size() * sizeof(PlaceWrite);
  writes_.clear();
  draws_.OnSent();
  for (auto& [_, view] : views_) {
    view.draws.OnSent();
    view.lods_on_gpu.OnSent();
  }
  sent_ = true;
  return true;
}

auto PreparedScene::FindShape(const scene::NodeHandle& node) const noexcept
  -> ShapeIndex
{
  const auto* const shape = shapes_.Find(node);
  return shape != nullptr ? shape->row.index : kInvalidShapeIndex;
}

auto PreparedScene::DrawsOf(const SceneView& view,
  const scene::NodeHandle& node) const -> std::vector<DrawIndex>
{
  const auto shape = FindShape(node);
  return shape != kInvalidShapeIndex
    ? draws_.DrawsOf(shape, view.lods.At(shape))
    : std::vector<DrawIndex> {};
}

auto PreparedScene::ShadowCastersOf(const ViewId view)
  -> std::shared_ptr<const std::vector<ShadowCaster>>
{
  auto& shown = views_.at(view);
  auto& casters = shown.shadow_casters;
  const auto lods = shown.lods.All();
  if (casters.draws != draws_.Revision()
    || !std::ranges::equal(casters.lods, lods)) {
    casters.all = std::make_shared<const std::vector<ShadowCaster>>(
      draws_.ShadowCasters(shown.lods, rows_, shapes_));
    casters.draws = draws_.Revision();
    casters.lods.assign_range(lods);
  }
  return casters.all;
}

auto PreparedScene::GetStats() const -> resources::ResidencyStats
{
  const auto added = rows_.AddedCount();
  const auto released = rows_.ReleasedCount();
  return {
    .ready = added - released - writes_.size(),
    .coming = writes_.size(),
    .bytes = rows_.OnGpu().GetSize(),
    .most = rows_.RowCount(),
    .added = added,
    .evicted = released,
    .sent_bytes = sent_bytes_,
  };
}

} // namespace oxygen::vortex::sceneprep
