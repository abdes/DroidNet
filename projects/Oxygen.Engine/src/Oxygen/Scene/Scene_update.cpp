//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <functional>
#include <utility>

#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Profiling/CpuProfileScope.h>
#include <Oxygen/Scene/Detail/GraphData.h>
#include <Oxygen/Scene/Detail/NodeData.h>
#include <Oxygen/Scene/Detail/RenderableComponent.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/Internal/ComponentKinds.h>
#include <Oxygen/Scene/Internal/IMutationCollector.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>

using oxygen::scene::EffectRevision;
using oxygen::scene::LightRevision;
using oxygen::scene::LookRevision;
using oxygen::scene::PlaceRevision;
using oxygen::scene::Scene;
using oxygen::scene::SceneNodeImpl;
using oxygen::scene::ScriptingComponent;
using oxygen::scene::StartRevision;
using oxygen::scene::detail::CreatedChange;
using oxygen::scene::detail::DestroyedChange;
using oxygen::scene::detail::EffectChange;
using oxygen::scene::detail::EnvironmentChange;
using oxygen::scene::detail::FlagsChange;
using oxygen::scene::detail::GraphData;
using oxygen::scene::detail::LightChange;
using oxygen::scene::detail::LookChange;
using oxygen::scene::detail::NodeData;
using oxygen::scene::detail::ParentChange;
using oxygen::scene::detail::PlaceChange;
using oxygen::scene::detail::RenderableComponent;
using oxygen::scene::detail::SlotChange;
using oxygen::scene::detail::TeleportChange;
using oxygen::scene::internal::CameraKinds;
using oxygen::scene::internal::LightKinds;

//------------------------------------------------------------------------------
// Scene Update Implementation
//------------------------------------------------------------------------------

/*!
 Only what changed since the last update is looked at: the nodes whose flags,
 place or parent changed, and those below them that follow. The cost does not
 depend on how many other nodes the scene has. It takes no memory from the heap
 once it had its largest frame.

 What came out differently gets another revision, and all else keeps the one it
 had. Those who listen hear of lights whose flags changed with the next
 `SyncObservers()`.
*/
// A failure here means a corrupt node table; abort is the only outcome.
// NOLINTNEXTLINE(bugprone-exception-escape)
auto Scene::Update() noexcept -> void
{
  const profiling::CpuProfileScope profile_scope("Scene.Update");

  if (needs_update_) {
    // The flags come first: one of them says whether a node follows its parent.
    // When that one changes, the node joins the changed ones.
    SortChangedNodes();
    for (const auto& node : sorted_nodes_) {
      UpdateFlags(node);
    }
    SortChangedNodes();
    for (const auto& node : sorted_nodes_) {
      UpdatePlaces(node);
    }
    for (const auto& node : sorted_nodes_) {
      CountNoted(node);
    }
    changed_nodes_.clear();

    looks_.CountNoted();
    places_.CountNoted();
    starts_.CountNoted();
    lights_.CountNoted();
    systems_.CountNoted();
    authored_.CountNoted();
    needs_update_ = false;
  }

  // What was removed while somebody looked at it can go now.
  node_components_.Readers().Collect();
}

//------------------------------------------------------------------------------
// What the scene notes
//------------------------------------------------------------------------------

auto Scene::NoteWhoDidIt() noexcept -> void
{
  if (open_authoring_scopes_ > 0) {
    authored_.Note();
    needs_update_ = true;
  }
}

auto Scene::NoteChange(const SceneEnvironment& /*environment*/,
  const EnvironmentChange& change) -> void
{
  NoteWhoDidIt();
  systems_.Of(change.system).Note();
  needs_update_ = true;
}

auto Scene::Remember(const NodeHandle& handle, SceneNodeImpl& impl,
  const CreatedChange /*change*/) -> void
{
  WaitForUpdate(handle, impl);
  RememberActiveSlots(handle, impl, SlotChange::Kind::kStarted);
  NotifyLightChanged(handle, impl);
}

auto Scene::Remember(const NodeHandle& handle, SceneNodeImpl& impl,
  const DestroyedChange /*change*/) -> void
{
  RememberActiveSlots(handle, impl, SlotChange::Kind::kStopped);
  NotifyLightChanged(handle, impl);
  if (const auto collector = AsMutationCollector(); collector != nullptr) {
    collector->CollectNodeDestroyed(handle);
  }
  if (impl.HasComponent<RenderableComponent>()) {
    RememberShapeIsGone();
  }
  LightKinds::VisitOn(
    impl, [&]<typename T> -> void { RememberLightIsGone(T::ClassTypeId()); });
}

auto Scene::Remember(const NodeHandle& handle, SceneNodeImpl& impl,
  const ParentChange /*change*/) -> void
{
  impl.MarkTransformDirty();
  // Where it was below another parent is on no way to where it is.
  impl.GetComponent<GraphData>().LastMoveInTick() = {};
  WaitForUpdate(handle, impl);
  if (const auto collector = AsMutationCollector(); collector != nullptr) {
    collector->CollectParentChanged(handle);
  }
}

auto Scene::Remember(const NodeHandle& handle, SceneNodeImpl& impl,
  const PlaceChange& change) -> void
{
  RememberMove(handle, impl, change, nullptr);
}

auto Scene::RememberMove(const NodeHandle& handle, SceneNodeImpl& impl,
  const PlaceChange& change, const observer_ptr<const ISceneObserver> writer)
  -> void
{
  RememberMoveInTick(handle, impl, change.before);
  WaitForUpdate(handle, impl);
  if (writer != nullptr && !DoOthersHearOfMoves(writer)) {
    return;
  }
  if (const auto collector = AsMutationCollector(); collector != nullptr) {
    collector->CollectTransformChanged(handle, writer);
  }
}

auto Scene::Remember(const NodeHandle& handle, SceneNodeImpl& impl,
  const TeleportChange /*change*/) -> void
{
  impl.GetComponent<GraphData>().Noted().teleport = true;
  impl.GetComponent<GraphData>().LastMoveInTick() = {};
  WaitForUpdate(handle, impl);
  if (const auto collector = AsMutationCollector(); collector != nullptr) {
    collector->CollectTeleported(handle);
  }
}

auto Scene::Remember(const NodeHandle& handle, SceneNodeImpl& impl,
  const FlagsChange /*change*/) -> void
{
  WaitForUpdate(handle, impl);
}

auto Scene::Remember(const NodeHandle& handle, SceneNodeImpl& impl,
  const LookChange /*change*/) -> void
{
  if (!impl.HasComponent<RenderableComponent>()) {
    RememberShapeIsGone();
    return;
  }
  impl.GetComponent<GraphData>().Noted().look = true;
  WaitForUpdate(handle, impl);
}

auto Scene::Remember(const NodeHandle& handle, SceneNodeImpl& impl,
  const EffectChange /*change*/) -> void
{
  impl.GetComponent<GraphData>().Noted().effect = true;
  WaitForUpdate(handle, impl);
}

auto Scene::Remember(const NodeHandle& handle, SceneNodeImpl& impl,
  const LightChange& change) -> void
{
  if (const auto collector = AsMutationCollector(); collector != nullptr) {
    collector->CollectLightChanged(handle);
  }
  bool is_there = false;
  LightKinds::VisitOn(impl,
    [&]<typename T> -> void { is_there = change.light == T::ClassTypeId(); });
  if (!is_there) {
    RememberLightIsGone(change.light);
    return;
  }
  impl.GetComponent<GraphData>().Noted().light = true;
  WaitForUpdate(handle, impl);
}

auto Scene::Remember(const NodeHandle& handle, SceneNodeImpl& /*impl*/,
  const SlotChange& change) -> void
{
  const auto collector = AsMutationCollector();
  if (collector == nullptr) {
    return;
  }
  switch (change.kind) {
  case SlotChange::Kind::kStarted:
    collector->CollectScriptSlotActivated(handle, change.slot);
    return;
  case SlotChange::Kind::kChanged:
    collector->CollectScriptSlotChanged(handle, change.slot);
    return;
  case SlotChange::Kind::kStopped:
    collector->CollectScriptSlotDeactivated(handle, change.slot);
    return;
  }
}

//! The same for all scripts of a node that run.
auto Scene::RememberActiveSlots(const NodeHandle& handle, SceneNodeImpl& impl,
  const SlotChange::Kind kind) -> void
{
  if (!impl.HasComponent<ScriptingComponent>()) {
    return;
  }
  for (const auto& slot : impl.GetComponent<ScriptingComponent>().Slots()) {
    if (slot.IsActive()) {
      Remember(handle, impl, SlotChange { .slot = slot.Id(), .kind = kind });
    }
  }
}

auto Scene::RememberShapeIsGone() noexcept -> void
{
  looks_.Note();
  places_.Note();
  starts_.Note();
  needs_update_ = true;
}

auto Scene::RememberLightIsGone(const TypeId light) -> void
{
  lights_.Of(light).Note();
  needs_update_ = true;
}

auto Scene::WaitForUpdate(const NodeHandle& handle, SceneNodeImpl& impl) -> void
{
  needs_update_ = true;
  if (auto& noted = impl.GetComponent<GraphData>().Noted(); !noted.waits) {
    noted.waits = true;
    changed_nodes_.push_back(handle);
  }
}

//------------------------------------------------------------------------------
// What follows from it
//------------------------------------------------------------------------------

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

//! Finds the nodes that changed, and puts parents before what is below them.
auto Scene::SortChangedNodes() -> void
{
  sorted_nodes_.clear();
  for (const auto& handle : changed_nodes_) {
    // It may have been destroyed after it changed.
    if (nodes_->Contains(handle)) {
      auto& impl = NodeToEdit(handle);
      sorted_nodes_.push_back(LiveNode {
        .handle = handle,
        .impl = &impl,
        .ancestors = CountAncestors(impl),
        .position = sorted_nodes_.size(),
      });
    }
  }
  SortByAncestors();
}

auto Scene::SortByAncestors() -> void
{
  // Not `stable_sort`, which takes memory each time.
  std::ranges::sort(
    sorted_nodes_, std::less {}, [](const LiveNode& node) -> auto {
      return std::pair { node.ancestors, node.position };
    });
}

//! Updates the flags of a node, and of those below it that inherit a change.
auto Scene::UpdateFlags(const LiveNode& changed) -> void
{
  waiting_nodes_.assign(1U, changed);
  while (!waiting_nodes_.empty()) {
    const auto node = waiting_nodes_.back();
    waiting_nodes_.pop_back();
    if (ApplyFlags(node)) {
      ForEachChild(*node.impl, [&](const LiveNode& child) -> void {
        waiting_nodes_.push_back(child);
      });
    }
  }
}

//! Makes the pending flags of one node effective. True when a value came out
//! differently, so that a child that inherits it has to be looked at as well.
auto Scene::ApplyFlags(const LiveNode& node) -> bool
{
  InheritFlags(*node.impl);
  const auto different
    = node.impl->GetComponent<NodeData>().ApplyPending(detail::WriteKey {});

  if (different.HasAnyOf(SceneNodeFlags::kIgnoreParentTransform)
    && node.impl->AsGraphNode().GetParent().IsValid()) {
    // The node now stands somewhere else, though nobody moved it.
    Remember(node.handle, *node.impl, ParentChange {});
  }
  if (different.HasAnyOf(SceneNodeFlags::kVisible, SceneNodeFlags::kStatic,
        SceneNodeFlags::kCastsShadows, SceneNodeFlags::kReceivesShadows)) {
    CountLook(*node.impl);
  }
  if (different.HasAnyOf(
        SceneNodeFlags::kVisible, SceneNodeFlags::kCastsShadows)) {
    CountLight(*node.impl);
    NotifyLightChanged(node.handle, *node.impl);
  }
  return different.HasAny();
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
  const auto is_teleported = [](SceneNodeImpl& node) -> bool {
    return node.GetComponent<GraphData>().Noted().teleport;
  };
  waiting_nodes_.assign(1U, changed);
  waiting_nodes_.back().starts_anew = is_teleported(*changed.impl);
  while (!waiting_nodes_.empty()) {
    const auto node = waiting_nodes_.back();
    waiting_nodes_.pop_back();
    if (node.impl->UpdateTransforms(*this)) {
      CountPlace(*node.impl);
      CountLight(*node.impl);
    }
    if (node.starts_anew) {
      CountStart(*node.impl);
    }
    ForEachChild(*node.impl, [&](LiveNode child) -> void {
      if (!child.impl->ShouldIgnoreParentTransform()) {
        child.starts_anew = node.starts_anew || is_teleported(*child.impl);
        waiting_nodes_.push_back(child);
      }
    });
  }
}

//! Counts what was noted of a node that changed, and what is new on it.
auto Scene::CountNoted(const LiveNode& node) -> void
{
  auto& impl = *node.impl;
  auto& noted = impl.GetComponent<GraphData>().Noted();
  if (impl.HasComponent<RenderableComponent>()) {
    const auto& shape = impl.GetComponent<RenderableComponent>();
    if (noted.look || shape.GetLookRevision() == LookRevision {}) {
      CountLook(impl);
    }
    if (noted.effect || shape.GetEffectRevision() == EffectRevision {}) {
      CountEffect(impl);
    }
    if (shape.GetPlaceRevision() == PlaceRevision {}) {
      CountPlace(impl);
    }
    if (shape.GetStartRevision() == StartRevision {}) {
      CountStart(impl);
    }
  }
  bool is_new_light = false;
  LightKinds::VisitOn(impl, [&]<typename T> -> void {
    is_new_light = impl.GetComponent<T>().GetRevision() == LightRevision {};
  });
  if (noted.light || is_new_light) {
    CountLight(impl);
  }
  noted = {};
}

//! Gives the shape of a node, if it has one, the next number for its look.
auto Scene::CountLook(SceneNodeImpl& node) -> void
{
  if (node.HasComponent<RenderableComponent>()) {
    node.GetComponent<RenderableComponent>().SetLookRevision(
      detail::WriteKey {}, looks_.Next());
  }
}

auto Scene::CountEffect(SceneNodeImpl& node) -> void
{
  if (node.HasComponent<RenderableComponent>()) {
    node.GetComponent<RenderableComponent>().SetEffectRevision(
      detail::WriteKey {}, effects_.Next());
  }
}

auto Scene::CountPlace(SceneNodeImpl& node) -> void
{
  if (node.HasComponent<RenderableComponent>()) {
    node.GetComponent<RenderableComponent>().SetPlaceRevision(
      detail::WriteKey {}, places_.Next());
  }
}

auto Scene::CountStart(SceneNodeImpl& node) -> void
{
  if (node.HasComponent<RenderableComponent>()) {
    node.GetComponent<RenderableComponent>().SetStartRevision(
      detail::WriteKey {}, starts_.Next());
  }
  CameraKinds::VisitOn(node, [&]<typename T> -> void {
    node.GetComponent<T>().SetStartRevision(
      detail::WriteKey {}, starts_.Next());
  });
}

auto Scene::CountLight(SceneNodeImpl& node) -> void
{
  LightKinds::VisitOn(node, [&]<typename T> -> void {
    node.GetComponent<T>().SetRevision(
      detail::WriteKey {}, lights_.Of(T::ClassTypeId()).Next());
  });
}

auto Scene::NotifyLightChanged(
  const NodeHandle& handle, const SceneNodeImpl& impl) const -> void
{
  if (const auto collector = AsMutationCollector();
    collector != nullptr && LightKinds::IsOn(impl)) {
    collector->CollectLightChanged(handle);
  }
}
