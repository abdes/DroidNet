
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <ranges>
#include <tuple>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_access.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/ResolvedView.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Vortex/Passes/RowWritePass.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/ScenePrep/DrawRows.h>
#include <Oxygen/Vortex/ScenePrep/SceneDraws.h>
#include <Oxygen/Vortex/ScenePrep/ShapeRows.h>
#include <Oxygen/Vortex/ScenePrep/ShownLods.h>
#include <Oxygen/Vortex/ScenePrep/ViewDraws.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>
#include <Oxygen/Vortex/Types/DrawRun.h>

namespace oxygen::vortex::sceneprep {

ViewDepth::ViewDepth(const ResolvedView& view)
  // The view looks along its negative Z.
  : axis_(-glm::row(view.ViewMatrix(), 2))
  , is_perspective_(!view.IsOrthographic())
{
}

auto ViewDepth::Of(const glm::vec4& sphere) const -> float
{
  const auto depth
    = (std::max)(glm::dot(axis_, glm::vec4 { glm::vec3 { sphere }, 1.0F }),
      0.0F);
  return is_perspective_ ? depth + sphere.w : depth;
}

ViewDraws::ViewDraws(const observer_ptr<Graphics> gfx)
  : on_gpu_(gfx, "ScenePrep.TransparentDraws")
{
}

ViewDraws::~ViewDraws() = default;

/*!
 Draws at the same depth, as the parts of one shape, go in an order that does
 not depend on which rows they have.
*/
auto ViewDraws::Sort(const SceneDraws& scene, const ShapeRows& shapes,
  const ShownLods& lods, const ViewDepth& depth) -> void
{
  struct Candidate {
    float depth { 0.0F };
    std::uint32_t node { 0U };
    data::SubmeshIndex submesh;
    data::MeshViewIndex view;
    DrawIndex draw;
  };

  auto candidates = std::vector<Candidate> {};
  for (const auto draw : scene.Bins().Draws(DrawBin::kTransparent)) {
    const auto& part = scene.Rows().At(draw).part;
    if (lods.At(part.shape) != part.lod
      || !scene.HasDraws(part.shape, part.lod)) {
      continue;
    }
    const auto& shape = shapes.At(part.shape);
    candidates.push_back({
      .depth = depth.Of(shape.sphere),
      .node = shape.node.Index(),
      .submesh = part.submesh,
      .view = part.view,
      .draw = draw,
    });
  }
  std::ranges::sort(
    candidates, [](const Candidate& left, const Candidate& right) -> bool {
      if (left.depth != right.depth) {
        return left.depth > right.depth;
      }
      return std::tie(left.node, left.submesh, left.view)
        < std::tie(right.node, right.submesh, right.view);
    });

  const auto in_order = candidates | std::views::transform(&Candidate::draw);
  const auto same_until = static_cast<std::size_t>(std::distance(
    transparent_.begin(), std::ranges::mismatch(transparent_, in_order).in1));
  sent_until_ = (std::min)(sent_until_, same_until);
  transparent_.assign(in_order.begin(), in_order.end());
}

auto ViewDraws::Runs(const DrawRows& rows) const -> std::vector<DrawRun>
{
  auto runs = std::vector<DrawRun> {};
  for (auto i = 0U; i < transparent_.size(); ++i) {
    const auto state = PipelineStateOf(rows.At(transparent_.at(i)).passes);
    if (runs.empty() || runs.back().state != state) {
      runs.push_back({
        .list = on_gpu_.GetSrv(),
        .first = i,
        .state = state,
      });
    }
    ++runs.back().count;
  }
  return runs;
}

auto ViewDraws::TriangleCount(const DrawRows& rows) const -> std::uint64_t
{
  constexpr auto kTriangleVertices = 3U;
  return std::ranges::fold_left(transparent_, std::uint64_t { 0U },
    [&rows](const std::uint64_t count, const DrawIndex draw) -> std::uint64_t {
      return count + (rows.At(draw).vertex_count / kTriangleVertices);
    });
}

auto ViewDraws::AddBatches(
  RowWritePass& row_write_pass, std::vector<RowBatch>& batches) -> bool
{
  if (sent_until_ == transparent_.size()) {
    return true;
  }
  const auto unsent = std::views::iota(static_cast<std::uint32_t>(sent_until_),
                        static_cast<std::uint32_t>(transparent_.size()))
    | std::views::transform(
      [](const std::uint32_t slot) -> DrawSlot { return DrawSlot { slot }; })
    | std::ranges::to<std::vector<DrawSlot>>();
  const auto batch = row_write_pass.MakeBatch(
    on_gpu_, unsent, [this](const DrawSlot slot) -> DrawIndex {
      return transparent_.at(slot.get());
    });
  if (!batch) {
    return false;
  }
  batches.push_back(*batch);
  return true;
}

auto ViewDraws::OnSent() -> void { sent_until_ = transparent_.size(); }

} // namespace oxygen::vortex::sceneprep
