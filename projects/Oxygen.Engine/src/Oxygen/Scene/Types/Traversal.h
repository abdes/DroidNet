//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <deque>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene {

class SceneNodeImpl;

//=== Traversal Control Enums ===---------------------------------------------//

//! Filter result controlling node visitation and subtree traversal
enum class FilterResult : uint8_t {
  kAccept, //!< Visit node and traverse children
  kReject, //!< Skip node, but traverse children
  kRejectSubTree, //!< Skip node and skip its entire subtree
};
OXGN_SCN_API auto to_string(FilterResult value) -> const char*;

//! Visitor result controlling traversal continuation
enum class VisitResult : uint8_t {
  kContinue, //!< Continue traversal as normal
  kSkipSubtree, //!< Do not traverse this node's children
  kStop, //!< Stop traversal entirely
};
OXGN_SCN_API auto to_string(VisitResult value) -> const char*;

//! Enumeration of supported traversal orders
enum class TraversalOrder : uint8_t {
  kBreadthFirst, //!< Visit nodes level by level (first child to last sibling)
  kPreOrder, //!< Visit nodes before their children (depth-first pre-order)
  kPostOrder, //!< Visit nodes after their children (depth-first post-order)
};
OXGN_SCN_API auto to_string(TraversalOrder value) -> const char*;

//=== Traversal Data Structure ===--------------------------------------------//

//! Context structure providing both handle and implementation for traversal
//! visitors.
/*!
 This structure provides visitors with access to both the NodeHandle and
 SceneNodeImpl for a node during traversal. This enables scenarios where the
 visitor needs the handle for operations like cloning, mapping, or external
 resource management, while still providing efficient access to the node data.

 Key use cases:
 - Node cloning operations that need to maintain handle mappings
 - External resource synchronization that uses handles as keys
 - Debugging and logging that benefits from handle identification
 - Custom operations that need both handle identity and node data
 */
struct ConstVisitedNode {
  //! Handle to the node being visited
  NodeHandle handle;
  //! Reference to the node implementation
  observer_ptr<const SceneNodeImpl> node_impl;
  //! Hierarchical depth of this node (0 = root level)
  std::size_t depth { 0 };
};

//! Result of a traversal operation
struct TraversalResult {
  std::size_t nodes_visited = 0; //!< Number of nodes visited
  std::size_t nodes_filtered = 0; //!< Number of nodes filtered out
  bool completed = true; //!< true if fully completed, false if stopped early
};

//=== Concept for Traversal Filters ===---------------------------------------//

//! Concept for a filter that can be used in scene traversal.
template <typename Filter>
concept SceneFilter = requires(Filter f, const ConstVisitedNode& visited_node,
  FilterResult parent_result) /* filter result from parent node */ {
  { f(visited_node, parent_result) } -> std::convertible_to<FilterResult>;
};

//=== Common Filters ===------------------------------------------------------//

//! Filter that accepts all nodes.
struct AcceptAllFilter {
  constexpr auto operator()(const auto& /*visited_node*/,
    FilterResult /*parent_filter_result*/) const noexcept -> FilterResult
  {
    return FilterResult::kAccept;
  }
};
static_assert(SceneFilter<AcceptAllFilter>);

//! Filter that accepts only visible SceneNodeImpl objects.
/*!
 This filter accepts only nodes that are marked as visible, and will block the
 entire sub-tree below a node if it's not visible.
*/
struct VisibleFilter {
  [[nodiscard]] auto operator()(const auto& visited_node,
    FilterResult /*parent_filter_result*/) const noexcept -> FilterResult
  {
    return visited_node.node_impl->IsVisible() ? FilterResult::kAccept
                                               : FilterResult::kReject;
  }
};
static_assert(SceneFilter<VisibleFilter>);

//=== Visited Nodes Container Template & Specializations //===----------------//

//! Container type selection based on traversal order. Will select a
//! std::vector (better memory locality) for depth-first traversals and a
//! std::deque (more efficient front removal) for breadth-first traversal.
template <TraversalOrder Order> struct ContainerTraits;

template <> struct ContainerTraits<TraversalOrder::kBreadthFirst> {
  template <typename T> using container_type = std::deque<T>;

  template <typename Container>
  static constexpr void push(
    Container& container, const Container::value_type& value)
  {
    container.push_back(value);
  }

  template <typename Container>
  static constexpr auto pop(Container& container) -> Container::value_type
  {
    auto item = container.front();
    container.pop_front();
    return item;
  }

  template <typename Container>
  static constexpr auto peek(Container& container) -> Container::value_type&
  {
    return container.front();
  }

  template <typename Container>
  static constexpr auto empty(const Container& container) -> bool
  {
    return container.empty();
  }
};

// Pre-order and post-order use stack-like behavior (vector)
template <> struct ContainerTraits<TraversalOrder::kPreOrder> {
  template <typename T> using container_type = std::vector<T>;

  template <typename Container>
  static constexpr void push(
    Container& container, const Container::value_type& value)
  {
    container.push_back(value);
  }

  template <typename Container>
  static constexpr auto pop(Container& container) -> Container::value_type
  {
    auto item = container.back();
    container.pop_back();
    return item;
  }

  template <typename Container>
  static constexpr auto peek(Container& container) -> Container::value_type&
  {
    return container.back();
  }

  template <typename Container>
  static constexpr auto empty(const Container& container) -> bool
  {
    return container.empty();
  }
};

template <>
struct ContainerTraits<TraversalOrder::kPostOrder>
  : ContainerTraits<TraversalOrder::kPreOrder> { };

} // namespace oxygen::scene
