//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <memory>
#include <optional>
#include <utility>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/ScenePrep/ChangedRows.h>
#include <Oxygen/Vortex/ScenePrep/PreparedScene.h>
#include <Oxygen/Vortex/ScenePrep/SceneStages.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>

namespace oxygen::vortex::sceneprep {

PreparedScene::PreparedScene(
  const observer_ptr<Graphics> gfx, std::weak_ptr<const scene::Scene> scene)
  : scene_(std::move(scene))
  , rows_(gfx)
{
}

PreparedScene::~PreparedScene() = default;

auto PreparedScene::OnFrameStart(const frame::Slot slot) -> void
{
  rows_.OnFrameStart(slot);
}

auto PreparedScene::Prepare(const frame::SequenceNumber frame) -> void
{
  const auto scene = scene_.lock();
  CHECK_F(scene != nullptr, "a scene that has ended is prepared");

  const auto was_sent = std::exchange(sent_, false);
  if (!was_sent) {
    ForgetUnsent();
  }

  auto changed_last = ChangedRows<ShapeIndex> {};
  if (!frame_ || frame_->number != frame) {
    // Shadows still have to know what changed when the scene was not drawn.
    changed_last = was_sent ? std::exchange(changed_, {}) : changed_;
    frame_ = SceneFrame {
      .number = frame,
      .follows_last = frame_ && frame_->number.get() + 1U == frame.get(),
    };
  }
  const auto outdated = FindOutdated(*scene);
  writes_ = TransformResolveStage(
    *frame_, outdated, changed_last, shapes_, rows_, changed_);
  UpdateLodInputs(outdated, shapes_, rows_, lod_inputs_);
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

auto PreparedScene::SendChanges(RowWritePass& row_write_pass) -> bool
{
  if (!writes_.empty()) {
    const auto batch = row_write_pass.MakeBatch(rows_.OnGpu(), writes_);
    if (!batch || !row_write_pass.Write(std::array { *batch })) {
      LOG_F(ERROR,
        "The places of {} shapes cannot be sent, and are tried again",
        writes_.size());
      return false;
    }
    sent_bytes_ += writes_.size() * sizeof(PlaceWrite);
    writes_.clear();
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
