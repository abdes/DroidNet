//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <functional>
#include <vector>

#include <Oxygen/Profiling/CpuProfileScope.h>
#include <Oxygen/Scene/Detail/GraphData.h>
#include <Oxygen/Scene/Detail/NodeData.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/Internal/IMutationCollector.h>
#include <Oxygen/Scene/Light/DirectionalLight.h>
#include <Oxygen/Scene/Light/PointLight.h>
#include <Oxygen/Scene/Light/SpotLight.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>

using oxygen::scene::Scene;
using oxygen::scene::SceneNodeImpl;
using oxygen::scene::detail::GraphData;
using oxygen::scene::detail::NodeData;

//------------------------------------------------------------------------------
// Scene Update Implementation
//------------------------------------------------------------------------------

/*!
 Only what changed since the last update is looked at: the nodes whose flags,
 place or parent changed, and those below them that follow. The cost does not
 depend on how many other nodes the scene has.

 Those who watch the scene hear about lights whose flags changed with the next
 `SyncObservers()`.
*/
// A failure here means a corrupt node table; abort is the only outcome.
// NOLINTNEXTLINE(bugprone-exception-escape)
auto Scene::Update() noexcept -> void
{
  const profiling::CpuProfileScope profile_scope("Scene.Update");

  // The flags come first: one of them says whether a node follows its parent.
  // When that one changes, the node has moved, and joins the changed ones.
  for (const auto& node : ChangedNodesParentsFirst()) {
    UpdateFlags(node);
  }
  const auto changed = ChangedNodesParentsFirst();
  for (const auto& node : changed) {
    UpdatePlaces(node);
  }

  for (const auto& node : changed) {
    node.impl->GetComponent<GraphData>().SetWaitsForUpdate(false);
  }
  changed_nodes_.clear();
  UpdateEnvironmentRevisions();

  // What was removed while somebody looked at it can go now.
  node_components_.Readers().Collect();
}

auto Scene::NoteChange(const NodeHandle& handle, SceneNodeImpl& impl) -> void
{
  auto& links = impl.GetComponent<GraphData>();
  if (!links.WaitsForUpdate()) {
    links.SetWaitsForUpdate(true);
    changed_nodes_.push_back(handle);
  }
}

auto Scene::NoteMoved(const NodeHandle& handle, SceneNodeImpl& impl) -> void
{
  impl.MarkTransformDirty();
  NoteChange(handle, impl);
}

template <typename Visit>
auto Scene::ForEachChild(const SceneNodeImpl& parent, const Visit& visit)
  -> void
{
  auto child = parent.AsGraphNode().GetFirstChild();
  while (child.IsValid()) {
    auto& impl = NodeToEdit(child);
    visit(LiveNode { .handle = child, .impl = &impl });
    child = impl.AsGraphNode().GetNextSibling();
  }
}

auto Scene::CountAncestors(const SceneNodeImpl& node) const -> std::size_t
{
  std::size_t count = 0;
  for (auto parent = node.AsGraphNode().GetParent(); parent.IsValid();
    parent = GetNodeImplRef(parent).AsGraphNode().GetParent()) {
    ++count;
  }
  return count;
}

auto Scene::ChangedNodesParentsFirst() -> std::vector<LiveNode>
{
  std::vector<LiveNode> nodes;
  nodes.reserve(changed_nodes_.size());
  for (const auto& handle : changed_nodes_) {
    // It may have been destroyed after it changed.
    if (nodes_->Contains(handle)) {
      auto& impl = NodeToEdit(handle);
      nodes.push_back(LiveNode {
        .handle = handle,
        .impl = &impl,
        .ancestors = CountAncestors(impl),
      });
    }
  }
  std::ranges::stable_sort(nodes, std::less {}, &LiveNode::ancestors);
  return nodes;
}

//! Updates the flags of a node, and of those below it that inherit a change.
auto Scene::UpdateFlags(const LiveNode& changed) -> void
{
  std::vector<LiveNode> waiting { changed };
  while (!waiting.empty()) {
    const auto node = waiting.back();
    waiting.pop_back();
    if (ApplyFlags(node)) {
      ForEachChild(*node.impl,
        [&](const LiveNode& child) -> void { waiting.push_back(child); });
    }
  }
}

//! Makes the pending flags of one node effective. True when a value changed, so
//! that a child that inherits it has to change as well.
auto Scene::ApplyFlags(const LiveNode& node) -> bool
{
  auto& flags
    = node.impl->GetComponent<NodeData>().EffectiveFlags(detail::WriteKey {});
  const auto ignored_parent
    = flags.GetEffectiveValue(SceneNodeFlags::kIgnoreParentTransform);

  InheritFlags(*node.impl);

  bool applied = false;
  bool value_changed = false;
  for (const auto flag : flags.dirty_flags()) {
    flags.ProcessDirtyFlag(flag);
    applied = true;
    value_changed = value_changed
      || flags.GetEffectiveValue(flag) != flags.GetPreviousValue(flag);
  }

  if (ignored_parent
    != flags.GetEffectiveValue(SceneNodeFlags::kIgnoreParentTransform)) {
    // The node now stands somewhere else, though nobody moved it.
    NoteMoved(node.handle, *node.impl);
    if (node.impl->AsGraphNode().GetParent().IsValid()) {
      NotifyParentChanged(node.handle);
    }
  }
  if (applied) {
    NotifyLightFlagsChanged(node);
  }
  return value_changed;
}

//! Takes the inherited flags of a node from its parent. A root has none, and
//! takes three of them from the defaults of the scene.
auto Scene::InheritFlags(SceneNodeImpl& node) const -> void
{
  auto& flags
    = node.GetComponent<NodeData>().EffectiveFlags(detail::WriteKey {});
  if (const auto& parent = node.AsGraphNode().GetParent(); parent.IsValid()) {
    const auto& parent_flags = GetNodeImplRef(parent).GetFlags();
    for (const auto flag : flags.inherited_flags()) {
      flags.UpdateValueFromParent(flag, parent_flags);
    }
    return;
  }
  for (const auto flag : {
         SceneNodeFlags::kVisible,
         SceneNodeFlags::kCastsShadows,
         SceneNodeFlags::kReceivesShadows,
       }) {
    if (flags.IsInherited(flag)) {
      flags.UpdateValueFromParent(flag, SceneNodeImpl::kDefaultRootFlags);
    }
  }
}

//! Computes the place of a node that moved, and of all that move with it.
auto Scene::UpdatePlaces(const LiveNode& changed) -> void
{
  if (!changed.impl->IsTransformDirty()) {
    // Only its flags changed, or it has moved together with its parent.
    return;
  }
  std::vector<LiveNode> waiting { changed };
  while (!waiting.empty()) {
    const auto node = waiting.back();
    waiting.pop_back();
    node.impl->UpdateTransforms(*this);
    ForEachChild(*node.impl, [&](const LiveNode& child) -> void {
      if (!child.impl->ShouldIgnoreParentTransform()) {
        waiting.push_back(child);
      }
    });
  }
}

auto Scene::NotifyParentChanged(const NodeHandle& handle) const -> void
{
  if (const auto collector = AsMutationCollector(); collector != nullptr) {
    collector->CollectParentChanged(handle);
  }
}

auto Scene::NotifyLightFlagsChanged(const LiveNode& node) const -> void
{
  const auto has_light = node.impl->HasComponent<DirectionalLight>()
    || node.impl->HasComponent<PointLight>()
    || node.impl->HasComponent<SpotLight>();
  if (const auto collector = AsMutationCollector();
    has_light && collector != nullptr) {
    collector->CollectLightChanged(node.handle);
  }
}
