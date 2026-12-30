//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Profiling/CpuProfileScope.h>
#include <Oxygen/Scene/Detail/GraphData.h>
#include <Oxygen/Scene/Detail/Places.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/WorldPlace.h>

using oxygen::observer_ptr;
using oxygen::scene::Scene;
using oxygen::scene::WorldPlace;
using oxygen::scene::detail::Between;
using oxygen::scene::detail::GraphData;
using oxygen::scene::detail::ToWorld;
using oxygen::scene::detail::TransformComponent;
using oxygen::scene::detail::WriteKey;

auto Scene::BeginTick() -> void
{
  ++tick_;
  is_in_tick_ = true;
  moved_nodes_.clear();
}

auto Scene::EndTick() noexcept -> void { is_in_tick_ = false; }

auto Scene::RememberMoveInTick(const NodeHandle& handle, SceneNodeImpl& impl,
  const LocalPlace& before) -> void
{
  auto& last = impl.GetComponent<GraphData>().LastMoveInTick();
  if (!is_in_tick_) {
    last = {};
    return;
  }
  // Without a place in the world, it is new, and was never in a picture.
  if (last.tick == tick_
    || !impl.GetComponent<TransformComponent>().HasWorldTransform()) {
    return;
  }
  last = {
    .tick = tick_,
    .index = static_cast<std::uint32_t>(moved_nodes_.size()),
  };
  moved_nodes_.push_back(MovedNode { .handle = handle, .before = before });
}

auto Scene::IsMovedInTick(SceneNodeImpl& node) const -> bool
{
  return tick_ != 0
    && node.GetComponent<GraphData>().LastMoveInTick().tick == tick_;
}

/*!
 It looks only at what the last tick has moved, and at what hangs below that. It
 takes no memory from the heap once it had its largest frame.

 A picture between two ticks shows such a node at another place than the picture
 before, though nothing has moved in the game. So its shape and its lights get
 another revision each time.
*/
auto Scene::UpdateDrawnPlaces(const float part) -> void
{
  const profiling::CpuProfileScope profile_scope("Scene.UpdateDrawnPlaces");

  DrawWhereTheyAre();

  sorted_nodes_.clear();
  for (const auto& moved : moved_nodes_) {
    auto* const impl = nodes_->FindExclusive(moved.handle);
    if (impl != nullptr && IsMovedInTick(*impl)) {
      sorted_nodes_.push_back(LiveNode {
        .handle = moved.handle,
        .impl = impl,
        .ancestors = CountAncestors(*impl),
        .position = sorted_nodes_.size(),
      });
    }
  }
  SortByAncestors();
  for (const auto& moved : sorted_nodes_) {
    // One above it may have taken it along already.
    if (!moved.impl->GetComponent<GraphData>().LastMoveInTick().is_drawn) {
      DrawWithAllBelow(moved, part);
    }
  }

  // Only now, since the list has grown meanwhile.
  for (const auto& drawn : drawn_nodes_) {
    drawn.impl->GetComponent<TransformComponent>().DrawAt(
      WriteKey {}, observer_ptr { &drawn.place });
    CountPlace(*drawn.impl);
    CountLight(*drawn.impl);
  }
}

//! What was drawn somewhere else is where it is again.
auto Scene::DrawWhereTheyAre() -> void
{
  for (const auto& drawn : drawn_nodes_) {
    // It may have been destroyed since.
    if (auto* const impl = nodes_->FindExclusive(drawn.handle)) {
      impl->GetComponent<TransformComponent>().DrawAt(WriteKey {}, nullptr);
      impl->GetComponent<GraphData>().LastMoveInTick().is_drawn = false;
      CountPlace(*impl);
      CountLight(*impl);
    }
  }
  drawn_nodes_.clear();
}

auto Scene::DrawWithAllBelow(const LiveNode& moved, const float part) -> void
{
  const auto draw
    = [&](const LiveNode& node, const WorldPlace& parent) -> void {
    auto place = node.impl->GetComponent<TransformComponent>().GetLocalPlace();
    auto& last = node.impl->GetComponent<GraphData>().LastMoveInTick();
    if (IsMovedInTick(*node.impl)) {
      place = Between(moved_nodes_[last.index].before, place, part);
    }
    last.is_drawn = true;
    drawn_nodes_.push_back(DrawnNode {
      .handle = node.handle,
      .impl = node.impl,
      .place = ToWorld(parent, place),
    });
  };

  // Nothing above it is drawn somewhere else, or it would have been taken
  // along.
  auto parent_place = WorldPlace {};
  if (const auto& parent = moved.impl->AsGraphNode().GetParent();
    parent.IsValid() && !moved.impl->ShouldIgnoreParentTransform()) {
    parent_place = GetNodeImplRef(parent)
                     .GetComponent<TransformComponent>()
                     .GetWorldPlace();
  }

  auto next = drawn_nodes_.size();
  draw(moved, parent_place);
  for (; next < drawn_nodes_.size(); ++next) {
    const auto above = drawn_nodes_[next];
    auto child = above.impl->AsGraphNode().GetFirstChild();
    while (child.IsValid()) {
      auto& impl = NodeToEdit(child);
      if (!impl.ShouldIgnoreParentTransform()) {
        draw(LiveNode { .handle = child, .impl = &impl }, above.place);
      }
      child = impl.AsGraphNode().GetNextSibling();
    }
  }
}
