//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

#include <Oxygen/Composition/Component.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/SceneComposition.h>
#include <Oxygen/Data/SceneIds.h>
#include <Oxygen/Scene/Detail/TransformComponent.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/NodeHandle.h>

namespace oxygen::scene {

//! What an instance root remembers of the scene that it instances.
struct SceneInstance {
  std::shared_ptr<const data::SceneAsset> source;
  //! The scene that makes the changes; null when a host made the instance.
  std::shared_ptr<const data::SceneAsset> requester;
  //! The requester's live nodes by node index, shared by the instance roots of
  //! one requester; null for a host's instance.
  std::shared_ptr<const std::vector<SceneNode>> requester_nodes;
  //! The changes below the root.
  std::vector<data::SceneChange> changes;
  //! The nodes that the source brought in.
  std::unordered_map<data::NodeId, NodeHandle> nodes;
  //! The nodes a host's node values name, by position.
  std::vector<SceneNode> host_nodes;
  //! The LOD policies a host's LOD policy changes name, by position.
  std::vector<data::pak::geometry::LodPolicyRecord> host_lod_policies;
};

//! Makes its node an instance root: the root nodes of a source scene are its
//! children.
/*!
 Holds the source scene, kept loaded so a change can be cleared by reading the
 source again; the changes made below the root; and the nodes the source
 brought in, by node ID, one level deep. A nested instance root has its own
 component.

 A change is the instancing scene's, the requester, whose tables its values
 use and whose live nodes, by node index, its node values name; or a host's,
 whose values name no table: its node values name the host nodes, and its
 LOD policies the host policies, by position. Every change of an instance a
 host made is a host's.
*/
class SceneInstanceComponent final : public Component {
  OXYGEN_COMPONENT(SceneInstanceComponent)
  OXYGEN_COMPONENT_REQUIRES(detail::TransformComponent)

public:
  //! It is edited through `SceneNode::GetInstance()`, and nobody has to know.
  using Change = detail::NotNoted;

  explicit SceneInstanceComponent(SceneInstance instance)
    : instance_(std::move(instance))
  {
  }

  ~SceneInstanceComponent() override = default;

  //! The copy still names the nodes of the original: see `FollowClones`.
  SceneInstanceComponent(const SceneInstanceComponent&) = default;
  // To assign would change it without the scene knowing.
  auto operator=(const SceneInstanceComponent&)
    -> SceneInstanceComponent& = delete;
  SceneInstanceComponent(SceneInstanceComponent&&) noexcept = default;
  auto operator=(SceneInstanceComponent&&) -> SceneInstanceComponent& = delete;

  [[nodiscard]] auto Source() const noexcept
    -> const std::shared_ptr<const data::SceneAsset>&
  {
    return instance_.source;
  }

  //! The scene that makes the changes; null when a host made the instance.
  [[nodiscard]] auto Requester() const noexcept
    -> const std::shared_ptr<const data::SceneAsset>&
  {
    return instance_.requester;
  }

  //! The requester's live nodes, by node index; empty for a host's instance.
  [[nodiscard]] auto RequesterNodes() const noexcept
    -> std::span<const SceneNode>
  {
    return instance_.requester_nodes
      ? std::span<const SceneNode>(*instance_.requester_nodes)
      : std::span<const SceneNode> {};
  }

  //! The nodes a host's node values name, by position.
  [[nodiscard]] auto HostNodes() const noexcept -> std::span<const SceneNode>
  {
    return instance_.host_nodes;
  }

  //! Replaces the host nodes; positions a held change names must stay.
  auto SetHostNodes(detail::WriteKey /*key*/, std::vector<SceneNode> nodes)
    -> detail::WriteResult<Change>
  {
    instance_.host_nodes = std::move(nodes);
    return detail::WriteResult<Change>::Changed();
  }

  //! The LOD policies a host's LOD policy changes name, by position.
  [[nodiscard]] auto HostLodPolicies() const noexcept
    -> std::span<const data::pak::geometry::LodPolicyRecord>
  {
    return instance_.host_lod_policies;
  }

  //! Replaces the host LOD policies; positions a held change names must stay.
  auto SetHostLodPolicies(detail::WriteKey /*key*/,
    std::vector<data::pak::geometry::LodPolicyRecord> policies)
    -> detail::WriteResult<Change>
  {
    instance_.host_lod_policies = std::move(policies);
    return detail::WriteResult<Change>::Changed();
  }

  //! Makes the root of a copied hierarchy know the copied nodes, by those of
  //! the original. A node of the source that was not copied is not there.
  auto FollowClones(detail::WriteKey /*key*/,
    const std::unordered_map<NodeHandle, NodeHandle>& clones)
    -> detail::WriteResult<Change>
  {
    std::erase_if(instance_.nodes, [&clones](auto& node) -> bool {
      const auto clone = clones.find(node.second);
      if (clone == clones.end()) {
        return true;
      }
      node.second = clone->second;
      return false;
    });
    return detail::WriteResult<Change>::Changed();
  }

  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }
  [[nodiscard]] auto Clone() const -> std::unique_ptr<Component> override
  {
    return std::make_unique<SceneInstanceComponent>(*this);
  }

  //! The changes below the root.
  [[nodiscard]] auto Changes() const noexcept
    -> std::span<const data::SceneChange>
  {
    return instance_.changes;
  }

  //! True when a host made the change with `address`.
  [[nodiscard]] auto IsHostChange(const data::ChangeAddress& address) const
    -> bool
  {
    // The C++20 editor interop reads this header: no `std::ranges::contains`.
    // NOLINTBEGIN(*contains*)
    return !instance_.requester
      || std::ranges::find(by_host_, address) != by_host_.end();
    // NOLINTEND(*contains*)
  }

  //! Adds `change`, or replaces the change with its address; `by_host` says a
  //! host made it.
  auto SetChange(detail::WriteKey /*key*/, data::SceneChange change,
    const bool by_host) -> detail::WriteResult<Change>
  {
    const auto address = data::AddressOf(change);
    std::erase(by_host_, address);
    if (by_host) {
      by_host_.push_back(address);
    }
    const auto found = std::ranges::find_if(
      instance_.changes, [&address](const data::SceneChange& entry) -> bool {
        return data::AddressOf(entry) == address;
      });
    if (found != instance_.changes.end()) {
      *found = std::move(change);
    } else {
      instance_.changes.push_back(std::move(change));
    }
    return detail::WriteResult<Change>::Changed();
  }

  //! Removes the change with `address`; refused when there is none.
  auto ClearChange(detail::WriteKey /*key*/, const data::ChangeAddress& address)
    -> detail::WriteResult<Change>
  {
    std::erase(by_host_, address);
    const auto removed = std::erase_if(
      instance_.changes, [&address](const data::SceneChange& entry) -> bool {
        return data::AddressOf(entry) == address;
      });
    if (removed == 0U) {
      return detail::WriteResult<Change>::Refused(
        { .field = "address", .message = "The instance has no such change" });
    }
    return detail::WriteResult<Change>::Changed();
  }

  //! The node the source's node `id` became, if it was created.
  [[nodiscard]] auto FindNode(const data::NodeId& id) const
    -> std::optional<NodeHandle>
  {
    const auto found = instance_.nodes.find(id);
    if (found == instance_.nodes.end()) {
      return std::nullopt;
    }
    return found->second;
  }

  //! The node ID of the source's node that became `handle`, if it is one.
  [[nodiscard]] auto IdOf(const NodeHandle& handle) const
    -> std::optional<data::NodeId>
  {
    const auto found = std::ranges::find(instance_.nodes, handle,
      [](const auto& entry) -> auto { return entry.second; });
    if (found == instance_.nodes.end()) {
      return std::nullopt;
    }
    return found->first;
  }

private:
  SceneInstance instance_;
  //! The addresses of the changes a host made, for a requester's instance.
  std::vector<data::ChangeAddress> by_host_;
};

} // namespace oxygen::scene
