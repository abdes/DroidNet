//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <ranges>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/Resources/GeometryResidency.h>
#include <Oxygen/Vortex/Resources/MaterialResidency.h>
#include <Oxygen/Vortex/Resources/ResidencyStats.h>
#include <Oxygen/Vortex/Resources/ResidentMaterials.h>
#include <Oxygen/Vortex/Resources/ResidentMeshes.h>
#include <Oxygen/Vortex/ScenePrep/ChangedRows.h>
#include <Oxygen/Vortex/ScenePrep/PreparedScene.h>
#include <Oxygen/Vortex/ScenePrep/PreparedShapes.h>
#include <Oxygen/Vortex/ScenePrep/SceneStages.h>
#include <Oxygen/Vortex/ScenePrep/ViewStages.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/Generated.DrawContracts.h>
#include <Oxygen/Vortex/Types/ShadowCaster.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>

namespace oxygen::vortex::sceneprep {

PreparedScene::PreparedScene(const observer_ptr<Graphics> gfx,
  std::weak_ptr<const scene::Scene> scene, const DrawContent& content)
  : gfx_(gfx)
  , scene_(std::move(scene))
  , content_(content)
  , shapes_(gfx)
  , draws_(gfx)
  , bins_(gfx)
{
}

PreparedScene::~PreparedScene() = default;

auto PreparedScene::OnFrameStart(const frame::Slot slot) -> void
{
  shapes_.OnFrameStart(slot);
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
    *frame_, outdated, changed_last, prepared_, shapes_, changed_);
  UpdateLodInputs(outdated, prepared_, shapes_, lod_inputs_);
  ReleaseGoneDraws(outdated.gone, draws_, bins_);
  outdated_draws_.append_range(DrawsPreFilter(FindShapesToCompare(outdated),
    shapes_, content_.meshes->Meshes(), content_.materials->Materials(),
    prepared_, bins_, changed_));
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
  auto outdated = ExtractionPreFilter(scene, prepared_);
  // Those that wait are looked at again, whatever the scene says then.
  seen_ = outdated.some_wait ? std::nullopt : std::optional { now };
  return outdated;
}

auto PreparedScene::FindShapesToCompare(const OutdatedShapes& outdated)
  -> std::vector<scene::NodeHandle>
{
  const auto now = ContentRevisions {
    .meshes = content_.meshes->Meshes().LatestRevision(),
    .materials = content_.materials->Materials().LatestRevision(),
  };
  if (std::exchange(seen_content_, now) != now) {
    return prepared_.Nodes();
  }
  return outdated.different | std::views::transform(&OutdatedShape::handle)
    | std::ranges::to<std::vector>();
}

//! The next run finds these rows out of date, and writes them without a motion.
auto PreparedScene::ForgetUnsent() -> void
{
  for (const auto& write : writes_) {
    prepared_.Change(shapes_.At(write.shape).node,
      [](PreparedShape& shape) -> void { shape.place.reset(); });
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

auto PreparedScene::PrepareView(
  const ViewId view, const bool keeps_state, const ResolvedView& camera) -> void
{
  const auto scene = scene_.lock();
  CHECK_F(scene != nullptr, "a scene that has ended is prepared");

  auto& shown = StartView(view, keeps_state);
  ChooseLods(lod_inputs_,
    {
      .position = camera.CameraPosition(),
      .focal_length = camera.FocalLengthPixels(),
    },
    shown.lods);
  for (const auto& mesh : MeshResolver(*scene, prepared_, shapes_,
         *content_.meshes, *content_.materials, shown.lods)) {
    const auto parts
      = SubMeshVisibilityFilter(*mesh.look, mesh.lod, *mesh.mesh);
    EmitPerVisibleSubmesh(mesh, parts, shapes_, *content_.materials, prepared_,
      draws_, bins_, changed_);
  }
  shown.draws.Put(SortTransparent(
    bins_, draws_, prepared_, shapes_, shown.lods, ViewDepth { camera }));
}

auto PreparedScene::MakeBatches(RowWritePass& row_write_pass)
  -> std::optional<std::vector<RowBatch>>
{
  auto batches = std::vector<RowBatch> {};
  if (!writes_.empty()) {
    const auto places = row_write_pass.MakeBatch(shapes_.OnGpu(), writes_);
    if (!places) {
      return std::nullopt;
    }
    batches.push_back(*places);
  }
  auto has_memory = draws_.AddBatches(row_write_pass, batches)
    && bins_.AddBatches(row_write_pass, batches);
  for (auto& [_, view] : views_) {
    has_memory = has_memory && view.draws.AddBatches(row_write_pass, batches)
      && view.lods_on_gpu.AddBatches(view.lods, row_write_pass, batches);
  }
  return has_memory ? std::optional { std::move(batches) } : std::nullopt;
}

auto PreparedScene::SendChanges(RowWritePass& row_write_pass) -> bool
{
  ReleaseOutdatedDraws(outdated_draws_, prepared_, draws_, bins_);
  outdated_draws_.clear();
  const auto batches = MakeBatches(row_write_pass);
  if (!batches || !row_write_pass.Write(*batches)) {
    LOG_F(ERROR,
      "The places of {} shapes and the rows of {} draws cannot be sent, and "
      "are tried again",
      writes_.size(), draws_.UnsentCount());
    return false;
  }
  sent_shape_bytes_ += writes_.size() * sizeof(PlaceWrite);
  writes_.clear();
  sent_draw_bytes_ += (draws_.UnsentCount() * sizeof(DrawRow))
    + (bins_.UnsentCount() * sizeof(DrawIndex));
  draws_.OnSent();
  bins_.OnSent();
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
  const auto* const shape = prepared_.Find(node);
  return shape != nullptr ? shape->row.index : kInvalidShapeIndex;
}

auto PreparedScene::DrawsOf(const SceneView& view,
  const scene::NodeHandle& node) const -> std::vector<DrawIndex>
{
  const auto shape = FindShape(node);
  return shape != kInvalidShapeIndex ? DrawsOf(node, view.lods.At(shape))
                                     : std::vector<DrawIndex> {};
}

auto PreparedScene::DrawsOf(const scene::NodeHandle& node,
  const data::LodIndex lod) const -> std::vector<DrawIndex>
{
  const auto* const shape = prepared_.Find(node);
  const auto* const made
    = shape != nullptr && shape->shown ? shape->DrawsAt(lod) : nullptr;
  if (made == nullptr) {
    return {};
  }
  return made->draws
    | std::views::transform(
      [](const PreparedDraw& draw) -> DrawIndex { return draw.row.index; })
    | std::ranges::to<std::vector>();
}

auto PreparedScene::ShadowCastersOf(const ViewId view)
  -> std::shared_ptr<const std::vector<ShadowCaster>>
{
  auto& shown = views_.at(view);
  auto& casters = shown.shadow_casters;
  const auto lods = shown.lods.All();
  if (casters.prepared != prepared_.Revision()
    || !std::ranges::equal(casters.lods, lods)) {
    casters.all = std::make_shared<const std::vector<ShadowCaster>>(
      FindShadowCasters(prepared_, shapes_, draws_, shown.lods));
    casters.prepared = prepared_.Revision();
    casters.lods.assign_range(lods);
  }
  return casters.all;
}

auto PreparedScene::GetShapeStats() const -> resources::ResidencyStats
{
  const auto added = shapes_.AddedCount();
  const auto released = shapes_.ReleasedCount();
  return {
    .ready = added - released - writes_.size(),
    .coming = writes_.size(),
    .bytes = shapes_.OnGpu().GetSize(),
    .most = shapes_.RowCount(),
    .added = added,
    .evicted = released,
    .sent_bytes = sent_shape_bytes_,
  };
}

auto PreparedScene::GetDrawStats() const -> resources::ResidencyStats
{
  const auto added = draws_.AddedCount();
  const auto released = draws_.ReleasedCount();
  const auto coming = draws_.UnsentCount();
  return {
    .ready = static_cast<std::size_t>(added - released) - coming,
    .coming = coming,
    .bytes = draws_.OnGpu().GetSize() + bins_.GetSize(),
    .most = draws_.RowCount(),
    .added = added,
    .evicted = released,
    .sent_bytes = sent_draw_bytes_,
  };
}

} // namespace oxygen::vortex::sceneprep
