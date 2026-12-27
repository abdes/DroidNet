//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ranges>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Vortex/ScenePrep/PreparedShapes.h>

namespace oxygen::vortex::sceneprep {

auto PreparedShape::DrawsAt(const data::LodIndex lod) const
  -> const PreparedLod*
{
  const auto found = std::ranges::find(lods, lod, &PreparedLod::lod);
  return found != lods.end() && !found->is_outdated ? &*found : nullptr;
}

auto PreparedShapes::Find(const scene::NodeHandle& node) const noexcept
  -> const PreparedShape*
{
  const auto index = std::size_t { node.Index() };
  if (!node.IsValid() || index >= shapes_.size()
    || shapes_[index].node != node) {
    return nullptr;
  }
  return &shapes_[index];
}

auto PreparedShapes::Nodes() const -> std::vector<scene::NodeHandle>
{
  return shapes_ | std::views::transform(&PreparedShape::node)
    | std::views::filter(&scene::NodeHandle::IsValid)
    | std::ranges::to<std::vector>();
}

auto PreparedShapes::Add(PreparedShape shape) -> void
{
  const auto index = std::size_t { shape.node.Index() };
  if (index >= shapes_.size()) {
    shapes_.resize(index + 1U);
  }
  auto& place = shapes_[index];
  CHECK_F(!place.node.IsValid(),
    "the shape that was on node {} is not removed yet", index);
  place = std::move(shape);
  OnChanged(place);
}

auto PreparedShapes::Remove(const scene::NodeHandle& node) -> void
{
  auto& shape = Get(node);
  shape.shown = false;
  OnChanged(shape);
  shape = {};
}

auto PreparedShapes::Get(const scene::NodeHandle& node) -> PreparedShape&
{
  CHECK_F(Find(node) != nullptr, "the node has no shape that was prepared");
  return shapes_[node.Index()];
}

auto PreparedShapes::OnChanged(const PreparedShape& shape) -> void
{
  const auto index = std::size_t { shape.row.index.get() };
  if (index >= made_lods_.size()) {
    made_lods_.resize(index + 1U, kNeedsNothing);
  }
  auto made = shape.shown ? 0U : std::uint32_t { kNeedsNothing };
  for (const auto& lod : shape.lods) {
    made |= lod.is_outdated ? 0U : 1U << lod.lod.get();
  }
  made_lods_[index] = static_cast<std::uint8_t>(made);
  revision_ = PreparedRevision { revision_.get() + 1U };
}

} // namespace oxygen::vortex::sceneprep
