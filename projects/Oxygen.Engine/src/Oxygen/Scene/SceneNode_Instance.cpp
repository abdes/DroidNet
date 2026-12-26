//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/SceneComposition.h>
#include <Oxygen/Data/SceneIds.h>
#include <Oxygen/Scene/Detail/SceneNode_safecall_impl.h> // IWYU pragma: keep
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneInstanceComponent.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneNodeImpl.h>

namespace oxygen::scene {

auto SceneNode::GetInstance() & noexcept -> Instance { return Instance(*this); }

auto SceneNode::GetInstance() const& noexcept -> Instance
{
  // NOLINTNEXTLINE(*-pro-type-const-cast)
  return Instance(const_cast<SceneNode&>(*this));
}

auto SceneNode::Instance::IsInstanceRoot() const noexcept -> bool
{
  return node_->Read<SceneInstanceComponent>().has_value();
}

auto SceneNode::Instance::Source() const noexcept
  -> std::shared_ptr<const data::SceneAsset>
{
  const auto component = node_->Read<SceneInstanceComponent>();
  return component ? component->get().Source() : nullptr;
}

auto SceneNode::Instance::Changes() const noexcept
  -> std::span<const data::SceneChange>
{
  const auto component = node_->Read<SceneInstanceComponent>();
  return component ? component->get().Changes()
                   : std::span<const data::SceneChange> {};
}

auto SceneNode::Instance::Find(const std::span<const data::NodeId> path) const
  -> std::optional<SceneNode>
{
  const auto component = node_->Read<SceneInstanceComponent>();
  const auto scene = node_->scene_weak_.lock();
  if (!component || path.empty() || !scene) {
    return std::nullopt;
  }
  const auto handle = component->get().FindNode(path.front());
  if (!handle.has_value()) {
    return std::nullopt;
  }
  auto found = scene->GetNode(*handle);
  if (!found.has_value() || path.size() == 1U) {
    return found;
  }
  return found->GetInstance().Find(path.subspan(1U));
}

auto SceneNode::Instance::Attach(SceneInstance instance) noexcept -> bool
{
  return SafeCall(
    node_->NodeIsValidAndInScene(), [&](const SafeCallState& state) -> bool {
      if (state.node_impl->HasComponent<SceneInstanceComponent>()) {
        ReplaceComponent<SceneInstanceComponent, SceneInstanceComponent>(
          *state.node_impl, std::move(instance));
      } else {
        AttachComponent<SceneInstanceComponent>(
          *state.node_impl, std::move(instance));
      }
      return true;
    });
}

auto SceneNode::Instance::Detach() noexcept -> bool
{
  return TryDetach<SceneInstanceComponent>();
}

auto SceneNode::Instance::SetHostNodes(std::vector<SceneNode> nodes) noexcept
  -> bool
{
  return Write(node_->NodeHas<SceneInstanceComponent>(),
    &SceneInstanceComponent::SetHostNodes, std::move(nodes));
}

auto SceneNode::Instance::SetHostLodPolicies(
  std::vector<data::pak::geometry::LodPolicyRecord> policies) noexcept -> bool
{
  return Write(node_->NodeHas<SceneInstanceComponent>(),
    &SceneInstanceComponent::SetHostLodPolicies, std::move(policies));
}

auto SceneNode::Instance::SetChange(
  data::SceneChange change, const bool by_host) noexcept -> bool
{
  return Write(node_->NodeHas<SceneInstanceComponent>(),
    &SceneInstanceComponent::SetChange, std::move(change), by_host);
}

auto SceneNode::Instance::ClearChange(
  const data::ChangeAddress& address) noexcept -> bool
{
  return Write(node_->NodeHas<SceneInstanceComponent>(),
    &SceneInstanceComponent::ClearChange, address);
}

} // namespace oxygen::scene
