//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Composition/ComponentStore.h>
#include <Oxygen/Composition/Composition.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/SceneFlags.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene {

class Scene;

// Forward declare for GraphNode
namespace detail {
  class GraphData;
}

//! Internal implementation of scene nodes using component composition
//! architecture.
/*!
 SceneNodeImpl serves as the actual data container for scene nodes, employing a
 component-based design for optimal performance and modularity. This class
 stores object metadata, hierarchy relationships, transform data, and scene
 flags as separate components, enabling efficient batch processing and
 cache-friendly memory access patterns. This class is not intended for direct
 public use - access is provided through the SceneNode handle/view pattern which
 ensures resource safety and provides a stable API surface.
 */
class SceneNodeImpl : public Composition, public CloneableMixin<SceneNodeImpl> {
  OXYGEN_TYPED(SceneNodeImpl)
public:
  using Flags = SceneFlags<SceneNodeFlags>;

  //! Default flags for scene nodes, providing a sensible starting point.
  static constexpr auto kDefaultFlags
    = Flags {}
        .SetFlag(
          SceneNodeFlags::kVisible, SceneFlag {}.SetEffectiveValueBit(true))
        .SetFlag(
          SceneNodeFlags::kCastsShadows, SceneFlag {}.SetInheritedBit(true))
        .SetFlag(
          SceneNodeFlags::kReceivesShadows, SceneFlag {}.SetInheritedBit(true))
        .SetFlag(SceneNodeFlags::kRayCastingSelectable,
          SceneFlag {}.SetInheritedBit(true));

  //! Authoring defaults for roots: explicit local Shown/Cast On/Receive On.
  //! Also supplies the scene fallback for those three inherited root flags.
  static constexpr auto kDefaultRootFlags
    = Flags { kDefaultFlags }
        .SetFlag(SceneNodeFlags::kVisible,
          SceneFlag {}.SetEffectiveValueBit(true).SetPendingValueBit(true))
        .SetFlag(SceneNodeFlags::kCastsShadows,
          SceneFlag {}.SetEffectiveValueBit(true).SetPendingValueBit(true))
        .SetFlag(SceneNodeFlags::kReceivesShadows,
          SceneFlag {}.SetEffectiveValueBit(true).SetPendingValueBit(true));

  //! New children inherit visibility and geometry shadow choices.
  static constexpr auto kDefaultChildFlags = Flags { kDefaultFlags }.SetFlag(
    SceneNodeFlags::kVisible, SceneFlag {}.SetInheritedBit(true));

  //! Efficient graph node view over a SceneNodeImpl, for hierarchy traversal
  //! and manipulation.
  /*!
   GraphNode provides a cached, high-performance interface for accessing and
   modifying the hierarchical structure of scene nodes. This nested class acts
   as a view into the graph data component, caching pointers to avoid repeated
   component lookups during tree traversal operations.

   The design employs pointer caching to eliminate the expensive component
   lookup costs that would otherwise occur on every hierarchy operation. Move
   semantics ensure proper invalidation during SceneNodeImpl lifecycle events,
   preventing dangling pointer access while maintaining optimal performance for
   valid operations.

   All hierarchy queries and modifications are validated through the IsValid()
   check, providing graceful degradation when accessing invalidated nodes.

   @note Semantic validation of graph operations, such as preventing cycles or
   self-parenting, cannot be enforced at this level. It is the responsibility of
   the scene graph manager or higher-level API to ensure that.
   */
  class GraphNode {
  public:
    friend class SceneNodeImpl;

    ~GraphNode() = default;

    // Not copyable to prevent dangling pointers
    OXYGEN_MAKE_NON_COPYABLE(GraphNode)

    // Move constructor
    GraphNode(GraphNode&& other) noexcept
      : impl_(std::exchange(other.impl_, nullptr))
      , graph_data_(std::exchange(other.graph_data_, nullptr))
    {
    }

    // Move assignment
    auto operator=(GraphNode&& other) noexcept -> GraphNode&
    {
      if (this != &other) {
        impl_ = std::exchange(other.impl_, nullptr);
        graph_data_ = std::exchange(other.graph_data_, nullptr);
      }
      return *this;
    }

    OXGN_SCN_NDAPI auto GetParent() const noexcept -> const NodeHandle&;
    OXGN_SCN_NDAPI auto GetFirstChild() const noexcept -> const NodeHandle&;
    OXGN_SCN_NDAPI auto GetNextSibling() const noexcept -> const NodeHandle&;
    OXGN_SCN_NDAPI auto GetPrevSibling() const noexcept -> const NodeHandle&;

    OXGN_SCN_API auto SetParent(const NodeHandle& parent) noexcept -> void;
    OXGN_SCN_API auto SetFirstChild(const NodeHandle& child) noexcept -> void;
    OXGN_SCN_API auto SetNextSibling(const NodeHandle& sibling) noexcept
      -> void;
    OXGN_SCN_API auto SetPrevSibling(const NodeHandle& sibling) noexcept
      -> void;

    OXGN_SCN_NDAPI auto IsRoot() const noexcept -> bool;
    OXGN_SCN_NDAPI auto IsValid() const noexcept -> bool
    {
      return impl_ != nullptr && graph_data_ != nullptr;
    }

  private:
    GraphNode(SceneNodeImpl* impl, detail::GraphData* graph_data)
      : impl_(impl)
      , graph_data_(graph_data)
    {
    }

    auto Invalidate() noexcept -> void
    {
      impl_ = nullptr;
      graph_data_ = nullptr;
    }

    SceneNodeImpl* impl_; //!< Back pointer to the SceneNodeImpl instance
    detail::GraphData*
      graph_data_; //!< Cached pointer to the GraphData component
  };

  //! Makes a node of a scene.
  /*!
   @param components Has the components of all nodes of the scene.
   @param number The handle by which the scene finds this node.
  */
  OXGN_SCN_API SceneNodeImpl(ComponentStore& components,
    const ThingNumber& number, const std::string& name, Flags flags);
  //! Makes a node that is in no scene.
  OXGN_SCN_API explicit SceneNodeImpl(
    const std::string& name, Flags flags = kDefaultFlags);

  ~SceneNodeImpl() override = default;

  OXGN_SCN_API SceneNodeImpl(const SceneNodeImpl& other);
  OXGN_SCN_API SceneNodeImpl(SceneNodeImpl&& other) noexcept;
  // To assign would change a node without the scene knowing.
  auto operator=(const SceneNodeImpl&) -> SceneNodeImpl& = delete;
  auto operator=(SceneNodeImpl&&) -> SceneNodeImpl& = delete;

  OXGN_SCN_NDAPI auto GetName() const noexcept -> std::string_view;
  OXGN_SCN_API auto SetName(std::string_view name) noexcept -> void;

  //! Tells which of two nodes of a scene is older: its number is lower.
  /*!
   A handle does not tell, because a new node can take the place of one that is
   gone. Zero for a node that is in no scene.
  */
  [[nodiscard]] auto GetBirthNumber() const noexcept -> std::uint64_t
  {
    return birth_number_;
  }

  //=== Node Flags Accessors ===----------------------------------------------//

  OXGN_SCN_NDAPI auto GetFlags() const noexcept -> const Flags&;

  //! Whether the node is shown, also with regard to what it inherits.
  [[nodiscard]] auto IsVisible() const noexcept -> bool
  {
    return GetFlags().GetEffectiveValue(SceneNodeFlags::kVisible);
  }

  //=== Graph Aware View ===--------------------------------------------------//

  OXGN_SCN_API auto AsGraphNode() noexcept -> GraphNode&;
  OXGN_SCN_API auto AsGraphNode() const noexcept -> const GraphNode&;

  //=== Transform management ===----------------------------------------------//

  //! Checks whether the node's transform requires recalculation.
  OXGN_SCN_NDAPI auto IsTransformDirty() const noexcept -> bool;

  //! Updates the node's world transformation matrices. True when its place in
  //! the world came out differently.
  OXGN_SCN_API auto UpdateTransforms(const Scene& scene) -> bool;

  //=== Cloning Support ===---------------------------------------------------//

  // `Clone` and `CloneInto` come from `CloneableMixin`. A clone is an orphan.

  //=== Dynamic Components Support ===----------------------------------------//

  // SceneNodeImpl supports adding, removing and replacing certain components
  // after construction. A component whose changes the scene has to know of asks
  // for a key, so that only an interface of `SceneNode` can do it.

  template <IsComponent T, typename... Args>
    requires IsTyped<T> && (!detail::IsNoted<T>)
  auto AddComponent(Args&&... args) -> T&
  {
    return Composition::AddComponent<T>(std::forward<Args>(args)...);
  }

  template <IsComponent T, typename... Args>
    requires IsTyped<T> && detail::IsNoted<T>
  auto AddComponent(detail::WriteKey /*key*/, Args&&... args) -> T&
  {
    return Composition::AddComponent<T>(std::forward<Args>(args)...);
  }

  template <IsComponent T>
    requires IsTyped<T> && (!detail::IsNoted<T>)
  auto RemoveComponent() -> void
  {
    Composition::RemoveComponent<T>();
  }

  template <IsComponent T>
    requires IsTyped<T> && detail::IsNoted<T>
  auto RemoveComponent(detail::WriteKey /*key*/) -> void
  {
    Composition::RemoveComponent<T>();
  }

  template <IsComponent Old, IsComponent New = Old, typename... Args>
    requires IsTyped<Old> && IsTyped<New> && (!detail::IsNoted<Old>)
    && (!detail::IsNoted<New>)
  auto ReplaceComponent(Args&&... args) -> New&
  {
    return Composition::ReplaceComponent<Old, New>(std::forward<Args>(args)...);
  }

  template <IsComponent Old, IsComponent New = Old, typename... Args>
    requires IsTyped<Old> && IsTyped<New> && detail::IsNoted<Old>
    && detail::IsNoted<New>
  auto ReplaceComponent(detail::WriteKey /*key*/, Args&&... args) -> New&
  {
    return Composition::ReplaceComponent<Old, New>(std::forward<Args>(args)...);
  }

protected:
  //! A node always has its name, flags, place and links, and one camera at
  //! most.
  OXGN_SCN_NDAPI auto Allows(const ComponentChange& change) const
    -> bool override;

  // The scene has to know of each change, so these are for it. Everybody else
  // goes through `SceneNode`.

  //! Marks the node's transform as requiring recalculation.
  OXGN_SCN_API auto MarkTransformDirty() noexcept -> void;

  //! Marks the node transform matrices as clean, without updating them.
  /*!
   This method is used to reset the dirty state of the node's transform
   matrices without recalculating them. It is typically called after the
   transforms have been updated through other means, such as during scene
   initialization or when the node's transform has been manually set, or when
   testing.

   The proper way remains to call UpdateTransforms() to ensure the transform
   matrices are up to date.
  */
  OXGN_SCN_API auto ClearTransformDirty() noexcept -> void;

private:
  friend class CloneableMixin<SceneNodeImpl>;
  friend class Scene;
  friend class SceneNode;
  OXGN_SCN_API explicit SceneNodeImpl(const CloneOf& clone);

  [[nodiscard]] auto ShouldIgnoreParentTransform() const
  {
    return GetFlags().GetEffectiveValue(SceneNodeFlags::kIgnoreParentTransform);
  }

  // Finds the links of this node without asking for the component. Each
  // constructor sets it, once the components are there.
  GraphNode graph_node_ { nullptr, nullptr };

  // The scene gives it to each node that it makes. A copy gets its own.
  std::uint64_t birth_number_ { 0U };
};

} // namespace oxygen::scene
