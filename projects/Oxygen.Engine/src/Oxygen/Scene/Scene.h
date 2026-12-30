//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/NamedType.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/ReadingDomain.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentStore.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Scene/Detail/RevisionCounter.h>
#include <Oxygen/Scene/Detail/WriteKey.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/Environment/EnvironmentSystem.h>
#include <Oxygen/Scene/Light/LightCommon.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Scene/Types/RuntimeScriptSlotId.h>
#include <Oxygen/Scene/Types/WorldPlace.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen {
template <typename T> class ResourceTable;
} // namespace oxygen

namespace oxygen::scene {

enum class SceneMutationMask : uint32_t {
  kNone = 0,
  kScriptSlotActivated = 1U << 0U,
  kScriptSlotChanged = 1U << 1U,
  kScriptSlotDeactivated = 1U << 2U,
  kLightChanged = 1U << 3U,
  // Coalesced by node during dispatch.
  kTransformChanged = 1U << 4U,
  // Not coalesced; each destroy record is delivered.
  kNodeDestroyed = 1U << 5U,
  // Coalesced by node during dispatch.
  kParentChanged = 1U << 6U,
  // Coalesced by node during dispatch, together with kTransformChanged.
  kTeleported = 1U << 7U,
  kAllScriptSlotMutations = kScriptSlotActivated | kScriptSlotChanged
    | kScriptSlotDeactivated,
  kAllMutations = kAllScriptSlotMutations | kLightChanged | kTransformChanged
    | kNodeDestroyed | kParentChanged | kTeleported,
};

constexpr auto operator|(const SceneMutationMask lhs,
  const SceneMutationMask rhs) noexcept -> SceneMutationMask
{
  return static_cast<SceneMutationMask>(
    static_cast<uint32_t>(lhs) | static_cast<uint32_t>(rhs));
}

constexpr auto operator&(const SceneMutationMask lhs,
  const SceneMutationMask rhs) noexcept -> SceneMutationMask
{
  return static_cast<SceneMutationMask>(
    static_cast<uint32_t>(lhs) & static_cast<uint32_t>(rhs));
}

class SceneQuery;
class BackgroundInterface;
class FogInterface;
class PostProcessVolumeInterface;
class SceneEnvironment;
class SkyAtmosphereInterface;
class SkyLightInterface;
class SkySphereInterface;
class VolumetricCloudsInterface;
class DirectionalLightResolver;
class SceneTraversal;
namespace internal {
  class IMutationCollector;
  class IScriptSlotMutationProcessor;
  class IMutationDispatcher;
}

class ISceneObserver {
public:
  ISceneObserver() = default;
  virtual ~ISceneObserver() = default;

  OXYGEN_DEFAULT_COPYABLE(ISceneObserver)
  OXYGEN_DEFAULT_MOVABLE(ISceneObserver)

  virtual auto OnScriptSlotActivated(const NodeHandle& /*node_handle*/,
    RuntimeScriptSlotId /*slot_id*/,
    const ScriptingComponent::Slot& /*slot*/) noexcept -> void
  {
  }

  virtual auto OnScriptSlotChanged(const NodeHandle& /*node_handle*/,
    RuntimeScriptSlotId /*slot_id*/,
    const ScriptingComponent::Slot& /*slot*/) noexcept -> void
  {
  }

  virtual auto OnScriptSlotDeactivated(const NodeHandle& /*node_handle*/,
    RuntimeScriptSlotId /*slot_id*/) noexcept -> void
  {
  }

  virtual auto OnLightChanged(const NodeHandle& /*node_handle*/) noexcept
    -> void
  {
  }

  virtual auto OnTransformChanged(const NodeHandle& /*node_handle*/) noexcept
    -> void
  {
  }

  //! The node is at another place without having moved there. Then there is no
  //! `OnTransformChanged` for it, also when it was moved before or after.
  virtual auto OnTeleported(const NodeHandle& /*node_handle*/) noexcept -> void
  {
  }

  //! The node follows another parent, or none, or it began or ceased to ignore
  //! its parent. Nobody moved it, but it may stand somewhere else.
  virtual auto OnParentChanged(const NodeHandle& /*node_handle*/) noexcept
    -> void
  {
  }

  virtual auto OnNodeDestroyed(const NodeHandle& /*node_handle*/) noexcept
    -> void
  {
  }
};

//! As long as it lives, all changes of the scene are noted as those of a
//! person, and not of the game.
class [[nodiscard]] AuthoringScope {
public:
  OXGN_SCN_API ~AuthoringScope();

  OXYGEN_MAKE_NON_COPYABLE(AuthoringScope)
  AuthoringScope(AuthoringScope&&) noexcept = default;
  auto operator=(AuthoringScope&&) -> AuthoringScope& = delete;

private:
  friend class Scene;
  explicit AuthoringScope(const std::shared_ptr<Scene>& scene) noexcept;

  std::weak_ptr<Scene> scene_;
};

//! Root of the Oxygen scene graph.
/*!
 Scene is the root of the Oxygen scene graph and the central manager for all
 scene node data, relationships, and hierarchy. It manages scene nodes via a
 resource table, where SceneNode is a lightweight handle/view to a node,
 while SceneNodeImpl holds the actual data.

 - All node data and hierarchy are owned and managed by Scene.
 - SceneNode provides navigation and logical queries, using Scene as
   context.
 - All mutating operations (creation, destruction, re-parenting, etc.) are
   routed through Scene.
 - Root node management is automated and robust; users do not manage root
   nodes directly.
 - Designed for game/3D engine use cases with hierarchy-focused operations
   that move complete subtrees to preserve relationships, safe destruction
   that prevents accidental orphaning of children, optional world transform
   preservation during hierarchy changes.
 - Atomic cross-scene operations, that either fully succeed or leave scenes
   completely unchanged.
 - Many handles or SceneNode instances may exist, referring to the same node
   data (SceneNodeImpl). The scene graph does not provide immediate
   invalidation for existing handles/SceneNode instances when a node is
   destroyed. Instead it relies on "lazy invalidation". The next time a
   handle or a SceneNode wrapper is used in a context where its underlying
   node does not exist anymore, the operation fails and the handle/SceneNode
   is invalidated.
 - API is exception free, and will return a boolean failure status when no
   return value is expected, or std::nullopt when a return value is expected
   but will not be provided.

 <b>Usage</b>:
 \code
   auto scene = std::make_shared<Scene>("MyScene");
   SceneNode node = scene->CreateNode("NodeA");
   if (node.IsValid()) {
      // ... use node
   }
 \endcode
*/
class Scene : public Composition, public std::enable_shared_from_this<Scene> {
  OXYGEN_TYPED(Scene)

  //! Implementation of a scene node, stored in a resource table.
  using SceneNodeImpl = SceneNodeImpl;

public:
  using NodeTable = ResourceTable<SceneNodeImpl>;
  using SceneId = NodeHandle::SceneId;
  using LifetimeId = NamedType<std::uint64_t, struct SceneLifetimeIdTag,
    Comparable, Hashable, Printable>;

  using OptionalConstRefToImpl
    = std::optional<std::reference_wrapper<const SceneNodeImpl>>;

  //=== Basic API ===---------------------------------------------------------//

  OXGN_SCN_API explicit Scene(const std::string& name);

  OXGN_SCN_API ~Scene() override;

  OXYGEN_MAKE_NON_COPYABLE(Scene)
  OXYGEN_MAKE_NON_MOVABLE(Scene)

  OXGN_SCN_NDAPI auto GetName() const noexcept -> std::string_view;
  OXGN_SCN_API void SetName(std::string_view name) noexcept;

  //! Gets the unique ID of this scene (0-255).
  OXGN_SCN_NDAPI auto GetId() const noexcept { return scene_id_; }

  //! Process-unique identity for this scene lifetime; never recycled.
  [[nodiscard]] auto GetLifetimeId() const noexcept -> LifetimeId
  {
    return lifetime_id_;
  }

  //=== Environment ===------------------------------------------------------//

  //! Whether the environment has any system.
  OXGN_SCN_NDAPI auto HasEnvironment() const noexcept -> bool;

  //! The environment, to read it; null when it has no system.
  OXGN_SCN_NDAPI auto GetEnvironment() const noexcept
    -> observer_ptr<const SceneEnvironment>;

  //! Gets the interface that gives the scene this system, or changes the one
  //! that it has. They are in `Environment/EnvironmentInterfaces.h`.
  OXGN_SCN_NDAPI auto GetBackground() & noexcept -> BackgroundInterface;
  OXGN_SCN_NDAPI auto GetFog() & noexcept -> FogInterface;
  OXGN_SCN_NDAPI auto GetPostProcessVolume() & noexcept
    -> PostProcessVolumeInterface;
  OXGN_SCN_NDAPI auto GetSkyAtmosphere() & noexcept -> SkyAtmosphereInterface;
  OXGN_SCN_NDAPI auto GetSkyLight() & noexcept -> SkyLightInterface;
  OXGN_SCN_NDAPI auto GetSkySphere() & noexcept -> SkySphereInterface;
  OXGN_SCN_NDAPI auto GetVolumetricClouds() & noexcept
    -> VolumetricCloudsInterface;

  //=== Revisions ===--------------------------------------------------------//

  // The update counts them. Each is another one when one of its kind is
  // different, new or gone since the update before. Those of a single shape or
  // light are in its component.

  [[nodiscard]] auto GetLookRevision() const noexcept -> LookRevision
  {
    return looks_.Last();
  }
  [[nodiscard]] auto GetEffectRevision() const noexcept -> EffectRevision
  {
    return effects_.Last();
  }
  [[nodiscard]] auto GetPlaceRevision() const noexcept -> PlaceRevision
  {
    return places_.Last();
  }
  [[nodiscard]] auto GetStartRevision() const noexcept -> StartRevision
  {
    return starts_.Last();
  }
  template <LightType T>
  [[nodiscard]] auto GetLightRevision() const noexcept -> LightRevision
  {
    return lights_.Last(T::ClassTypeId());
  }
  template <EnvironmentSystemType T>
  [[nodiscard]] auto GetEnvironmentRevision() const noexcept
    -> EnvironmentRevision
  {
    return systems_.Last(T::ClassTypeId());
  }

  //! Whoever opens the scene for a person says so, once, around all that the
  //! person does.
  /*!
   Such objects can be made inside of each other. When something was changed
   meanwhile, the next update also gives another `GetAuthoredRevision()`.
  */
  OXGN_SCN_NDAPI auto BeginAuthoring() -> AuthoringScope;
  [[nodiscard]] auto GetAuthoredRevision() const noexcept -> AuthoredRevision
  {
    return authored_.Last();
  }

  //=== Cameras ===----------------------------------------------------------//

  //! Makes `node` the camera the scene is viewed through.
  /*!
   @return False, leaving the active camera unchanged, when `node` is not a
   live node of this scene with a camera component.
  */
  OXGN_SCN_API auto SetActiveCamera(SceneNode& node) noexcept -> bool;

  //! Leaves the scene without an active camera.
  OXGN_SCN_API auto ClearActiveCamera() noexcept -> void;

  //! Returns the active camera node.
  /*!
   @return The node, or nothing when none was set, or once that node is
   destroyed or no longer has a camera component.
  */
  OXGN_SCN_NDAPI auto ActiveCamera() const noexcept -> std::optional<SceneNode>;

  //=== Node Factories - Creation ===-----------------------------------------//

  //! Creates a new root node with the given \p name and default flags.
  OXGN_SCN_NDAPI auto CreateNode(const std::string& name) -> SceneNode;

  //! Creates a new root node with the given \p name and \p flags.
  OXGN_SCN_NDAPI auto CreateNode(
    const std::string& name, SceneNode::Flags flags) -> SceneNode;

  //! Creates a new child node with the given \p name and default flags, under
  //! the given \p parent.
  OXGN_SCN_NDAPI auto CreateChildNode(SceneNode& parent,
    const std::string& name) noexcept -> std::optional<SceneNode>;

  //! Creates a new child node with the given \p name and \p flags, under the
  //! given \p parent.
  OXGN_SCN_NDAPI auto CreateChildNode(
    SceneNode& parent, const std::string& name, SceneNode::Flags flags) noexcept
    -> std::optional<SceneNode>;

  //! Creates a new root node by cloning the given \p original node.
  OXGN_SCN_NDAPI auto CreateNodeFrom(SceneNode& original,
    const std::string& new_name) -> std::optional<SceneNode>;

  //! Creates a new child node by cloning the given original node under
  //! the specified parent.
  OXGN_SCN_NDAPI auto CreateChildNodeFrom(
    SceneNode& parent, SceneNode& original, const std::string& new_name)
    -> std::optional<SceneNode>;

  //! Creates a new root node by cloning an entire node hierarchy from the
  //! given root.
  OXGN_SCN_NDAPI auto CreateHierarchyFrom(const SceneNode& original_root,
    const std::string& new_root_name) -> SceneNode;

  //! Creates a new child hierarchy by cloning an entire node hierarchy
  //! under the given parent.
  OXGN_SCN_NDAPI auto CreateChildHierarchyFrom(SceneNode& parent,
    const SceneNode& original_root, const std::string& new_root_name)
    -> std::optional<SceneNode>;

  //=== Node Factories - Destruction ===--------------------------------------//

  //! Destroys the given node if it has no children, and invalidates it.
  OXGN_SCN_API auto DestroyNode(SceneNode& node) noexcept -> bool;

  //! Destroys multiple leaf nodes in a batch operation. Failure of on node does
  //! not affect others.
  OXGN_SCN_API auto DestroyNodes(std::span<SceneNode> nodes) noexcept
    -> std::vector<uint8_t>;

  //! Destroys the given node and all its descendants.
  OXGN_SCN_API auto DestroyNodeHierarchy(SceneNode& root) noexcept -> bool;

  //! Recursively destroys multiple node hierarchies.
  /*!
   Batch operation for destroying multiple complete node hierarchies.
   Each hierarchy is destroyed entirely, including all descendants.

   \param hierarchy_roots Roots of hierarchies to destroy
   \return Vector indicating success (true) or failure (false) for each
           hierarchy at the same index

   \note **Partial Success:** Invalid roots are skipped and do not affect
         other hierarchies.
  */
  OXGN_SCN_API auto DestroyNodeHierarchies(
    std::span<SceneNode> hierarchy_roots) noexcept -> std::vector<uint8_t>;

  //=== Graph Queries ===-----------------------------------------------------//

  //! Checks if the data object for the given \p node is still in the
  //! scene.
  /*!
   This method will return true if the node data exists, and false if it
   does not. If the node data does not exist anymore, it will not
   invalidate the \p node, assuming that this is a genuine check for the
   node existence.
  */
  OXGN_SCN_NDAPI auto Contains(const SceneNode& node) const noexcept -> bool;

  // Statistics and Management
  OXGN_SCN_NDAPI auto GetNodeCount() const noexcept -> size_t;
  OXGN_SCN_NDAPI auto IsEmpty() const noexcept -> bool;
  //! Visit each node that has a component of this type.
  /*!
   Only these nodes are looked at, however many others there are. They come in
   no order that means anything, but in the same one while nothing changes.

   @param visit Gets the `NodeHandle`, the `SceneNodeImpl` and the component.
  */
  template <IsListedComponent T, typename Visit>
  auto ForEachNodeWith(const Visit& visit) const -> void
  {
    node_components_.ForEach<T>(ReadingScope(node_components_.Readers()),
      [&](const ThingNumber& number, const T& component) -> void {
        const NodeHandle handle { number, GetId() };
        if (const auto node = TryGetNodeImpl(handle)) {
          visit(handle, *node, component);
        }
      });
  }

  //! From now on, only this thread may add, remove and replace nodes and what
  //! is on them. A debug build stops the program when another one does. A
  //! default `std::thread::id` opens the scene to all again.
  auto BelongsTo(const std::thread::id thread) -> void
  {
    node_components_.BelongsTo(thread);
  }

  // Hierarchy management

  OXGN_SCN_NDAPI auto GetParent(SceneNode& node) const noexcept
    -> std::optional<SceneNode>;
  OXGN_SCN_NDAPI auto HasParent(SceneNode& node) const noexcept -> bool;
  OXGN_SCN_NDAPI auto HasChildren(SceneNode& node) const noexcept -> bool;
  OXGN_SCN_NDAPI auto GetFirstChild(SceneNode& node) const noexcept
    -> std::optional<SceneNode>;
  OXGN_SCN_NDAPI auto GetNextSibling(SceneNode& node) const noexcept
    -> std::optional<SceneNode>;
  OXGN_SCN_NDAPI auto GetPrevSibling(SceneNode& node) const noexcept
    -> std::optional<SceneNode>;

  OXGN_SCN_NDAPI auto GetParentUnsafe(SceneNode& node,
    const SceneNodeImpl* node_impl) const -> std::optional<SceneNode>;
  OXGN_SCN_NDAPI auto HasParentUnsafe(
    SceneNode& node, const SceneNodeImpl* node_impl) const -> bool;
  OXGN_SCN_NDAPI auto HasChildrenUnsafe(
    SceneNode& node, const SceneNodeImpl* node_impl) const -> bool;
  OXGN_SCN_NDAPI auto GetFirstChildUnsafe(SceneNode& node,
    const SceneNodeImpl* node_impl) const -> std::optional<SceneNode>;
  OXGN_SCN_NDAPI auto GetNextSiblingUnsafe(SceneNode& node,
    const SceneNodeImpl* node_impl) const -> std::optional<SceneNode>;
  OXGN_SCN_NDAPI auto GetPrevSiblingUnsafe(SceneNode& node,
    const SceneNodeImpl* node_impl) const -> std::optional<SceneNode>;

  OXGN_SCN_NDAPI auto GetRootNodes() const -> std::vector<SceneNode>;
  OXGN_SCN_NDAPI auto GetRootHandles() const -> std::span<const NodeHandle>;

  OXGN_SCN_NDAPI auto GetChildrenCount(const SceneNode& parent) const noexcept
    -> size_t;
  OXGN_SCN_NDAPI auto GetChildren(const SceneNode& parent) const
    -> std::vector<NodeHandle>;

  //! Creates a high-performance query interface for this scene.
  OXGN_SCN_API auto Query() const -> SceneQuery;

  //=== Observer Sync ===-----------------------------------------------------//

  struct MutationDispatchCounters final {
    uint64_t sync_calls { 0 };
    uint64_t frames_with_mutations { 0 };
    uint64_t drained_records { 0 };
    uint64_t script_records_dispatched { 0 };
    uint64_t light_records_coalesced_in { 0 };
    uint64_t light_records_dispatched { 0 };
    uint64_t transform_records_coalesced_in { 0 };
    uint64_t transform_records_dispatched { 0 };
    uint64_t parent_records_coalesced_in { 0 };
    uint64_t parent_records_dispatched { 0 };
    uint64_t node_destroyed_records_dispatched { 0 };
  };

  //! Registers an observer with an explicit mutation mask.
  /*!
   Delivery contract:
   - Notifications are deferred until SyncObservers().
   - Observers receive only future mutations that were collected after
     registration.
   - No historical backfill/snapshot is sent on registration.
   - Systems that require initial state (for example scripting) must register
     before state mutations they depend on are produced.
  */
  OXGN_SCN_API auto RegisterObserver(observer_ptr<ISceneObserver> observer,
    SceneMutationMask mutation_mask) noexcept -> bool;
  //! Registers an observer for all currently defined mutation types.
  OXGN_SCN_API auto RegisterObserver(
    observer_ptr<ISceneObserver> observer) noexcept -> bool;
  OXGN_SCN_API auto UnregisterObserver(
    observer_ptr<ISceneObserver> observer) noexcept -> bool;
  //! Dispatches deferred mutations to registered observers.
  /*!
   Performance contract:
   - If there are no observers, mutation collection can be disabled and this
     call fast-returns.
   - While collection is disabled, mutations are intentionally dropped.

   Ordering contract:
   - Script slot mutations are dispatched in collected order.
   - Non-coalesced domain mutations (for example node destroyed) are dispatched
     during drain in collected order.
   - Coalesced domain mutations (parent/transform/light) are dispatched
     during flush after drain and are ordered by first-seen node key within
     domain.
   - Therefore, in a mixed frame, non-coalesced domains may be observed before
     coalesced domains.
  */
  OXGN_SCN_API auto SyncObservers() -> void;
  OXGN_SCN_NDAPI auto GetMutationDispatchCounters() const noexcept
    -> MutationDispatchCounters;
  //! Start collecting deferred mutations even when no observers are registered.
  /*!
   Intended for staged/offscreen scene hydration. This collects future

   * mutations until CollectMutationsEnd() is called.
  */
  OXGN_SCN_API auto CollectMutationsStart() noexcept -> void;
  //! End forced mutation collection started by CollectMutationsStart().
  /*!
   Stops collecting new mutations when no observers are registered, while

   * preserving already queued mutations for the next observer sync.
  */
  OXGN_SCN_API auto CollectMutationsEnd() noexcept -> void;
  OXGN_SCN_API auto GetDirectionalLightResolver() const noexcept
    -> const DirectionalLightResolver&;

  //=== Node Re-parenting API (Same-Scene Only) ===-------------------------//

  //! Re-parents a node hierarchy to a new parent within this scene, preserving
  //! all internal relationships within the moved hierarchy.
  OXGN_SCN_NDAPI auto ReparentNode(SceneNode& node, SceneNode& new_parent,
    bool preserve_world_transform = true) noexcept -> bool;

  //! Re-parent multiple node hierarchies to the same new parent within this
  //! scene.
  OXGN_SCN_NDAPI auto ReparentNodes(std::span<SceneNode> nodes,
    SceneNode& new_parent, bool preserve_world_transform = true) noexcept
    -> std::vector<uint8_t>;

  //! Makes a node a root node within this scene, moving the entire hierarchy
  //! rooted at that node to become a top-level hierarchy.
  OXGN_SCN_NDAPI auto MakeNodeRoot(
    SceneNode& node, bool preserve_world_transform = true) noexcept -> bool;

  //! Make multiple nodes root nodes within this scene, moving their entire
  //! hierarchies to become top-level hierarchies.
  OXGN_SCN_NDAPI auto MakeNodesRoot(std::span<SceneNode> nodes,
    bool preserve_world_transform = true) noexcept -> std::vector<uint8_t>;

  // Logging for SafeCall errors using DLOG_F (debug builds only).
  OXGN_SCN_API static void LogSafeCallError(const char* reason) noexcept;

  //=== Traversal ===---------------------------------------------------------//

  // High-performance traversal access.
  OXGN_SCN_NDAPI auto Traverse() const -> SceneTraversal;

  //! Puts a node at a place in the world, below the parent that it has. It
  //! keeps its scale.
  /*!
   For those who compute where things are, such as a simulation, and move many
   of them in each step.

   @param writer Who does it, when it listens to the scene itself. All others
     are told that the node has moved, and it is not. May be null.
   @return False when the node is gone, or when the place is not finite.
  */
  OXGN_SCN_API auto PutInWorld(const NodeHandle& node, const Vec3& position,
    const Quat& rotation, observer_ptr<const ISceneObserver> writer) noexcept
    -> bool;

  //! Makes the changed flags effective, gives all that moved its place in the
  //! world, and all that is different another revision.
  OXGN_SCN_API auto Update() noexcept -> void;

  //=== Ticks and Pictures ===-----------------------------------------------//

  // The loop calls these three. What is moved in a tick is drawn on its way
  // between the places that it had after the last two. So it goes evenly,
  // though there are more pictures than ticks, or fewer. What is moved outside
  // a tick is drawn where it is.

  //! From now on, a move belongs to the tick.
  OXGN_SCN_API auto BeginTick() -> void;

  //! The tick is over, and a move is for the picture again.
  OXGN_SCN_API auto EndTick() noexcept -> void;

  //! Works out where things are in the next picture.
  /*!
   A node that the last tick has moved is drawn between where it was before and
   where it is, and all below it follow. A node that is new, was teleported or
   has another parent is drawn where it is. The places of the last `Update()`
   stay as they are: nothing in the game sees any of this.

   @param part How much of a tick has gone by since the last one, from 0 to 1.
  */
  OXGN_SCN_API auto UpdateDrawnPlaces(float part) -> void;

  //! Whether something changed that the next `Update()` has to look at.
  [[nodiscard]] auto NeedsUpdate() const noexcept -> bool
  {
    return needs_update_;
  }

  //=== Low-level Access ===--------------------------------------------------//

  // These give out a node to read it. It is edited through the interfaces of
  // `SceneNode`.

  //! Get the SceneNodeImpl for the given SceneNode.
  /*!
   If the node data does not exist anymore, this method will return
   std::nullopt, and will invalidate the node.

   Expects the node to be valid, or it will terminate the program.
  */
  OXGN_SCN_NDAPI auto GetNodeImpl(const SceneNode& node) const noexcept
    -> OptionalConstRefToImpl;

  //! Get the SceneNodeImpl for the given handle.
  /*!
   Expects the handle to be valid, and the node to exist, or it will
   terminate the program.
  */
  OXGN_SCN_NDAPI auto GetNodeImplRef(
    const ResourceHandle& handle) const noexcept -> const SceneNodeImpl&;

  //! Get the SceneNodeImpl for the given handle, or null when there is none.
  OXGN_SCN_NDAPI auto TryGetNodeImpl(
    const ResourceHandle& handle) const noexcept
    -> observer_ptr<const SceneNodeImpl>;

  //! Provides a SceneNode for a NodeHandle, or std::nullopt if the \p
  //! handle does not correspond to an existing node.
  OXGN_SCN_NDAPI auto GetNode(const NodeHandle& handle) const noexcept
    -> std::optional<SceneNode>;

protected:
  //! The node, for the scene itself to edit. It has to exist: anything else is
  //! a caller bug and aborts.
  OXGN_SCN_NDAPI auto NodeToEdit(const ResourceHandle& handle) noexcept
    -> SceneNodeImpl&;

  //! The components of all nodes.
  [[nodiscard]] auto GetNodeComponents() noexcept -> ComponentStore&
  {
    return node_components_;
  }

private:
  //! Check result for partial failure of a batch operation.
  void LogPartialFailure(const std::vector<uint8_t>& results,
    const std::string& operation_name) const;

  //! Puts a new node into the node table, and nowhere else.
  template <typename... Args> auto EmplaceNode(Args&&... args) -> NodeHandle;

  //! Puts a clone into the node table, and nowhere else. It is an orphan.
  auto EmplaceClone(const SceneNodeImpl& original, std::string_view name)
    -> NodeHandle;

  //! Creates a new node implementation with the given name and (optional)
  //! flags.
  template <typename... Args>
  auto CreateNodeImpl(Args&&... args) noexcept -> SceneNode;

  //! Creates a new node implementation with the given name and (optional)
  //! flags, then links it to the given parent node as a child.
  template <typename... Args>
  auto CreateChildNodeImpl(SceneNode& parent, Args&&... args) noexcept
    -> std::optional<SceneNode>;

  //! Clones the given original node to create an orphaned node, for later being
  //! linked to a parent node or added to the roots collection.
  auto CloneNode(SceneNode& original, const std::string& new_name)
    -> std::optional<std::pair<NodeHandle, SceneNodeImpl*>>;

  //! Makes a freshly cloned node part of this scene, and notes that it is new.
  /*!
   Its scripts report under the handle of the clone, and their node bindings
   follow the clones; see `ScriptingComponent::RemapNodeBindings()`. A light
   gives up its atmosphere slot when another light of this scene owns it.
  */
  auto ConnectClone(const NodeHandle& clone,
    const std::unordered_map<NodeHandle, NodeHandle>& clones, bool same_scene)
    -> void;

  //! The node, other than \p except, whose directional light owns the given
  //! atmosphere slot.
  [[nodiscard]] auto FindAtmosphereLightOwner(AtmosphereLightSlot slot,
    const NodeHandle& except) const -> std::optional<NodeHandle>;

  //! Clones an entire hierarchy starting from the given original node to create
  //! an orphaned sub-tree, for later being attached to a target scene as a root
  //! or a child of an existing node.
  auto CloneHierarchy(const SceneNode& starting_node)
    -> std::optional<std::pair<NodeHandle, SceneNodeImpl*>>;

  //! Links a child node to a parent node in the hierarchy. Both of them must be
  //! valid and belong to this scene. The child node must be an orphan, newly
  //! created or resulting from a prior call to UnlinkNode().
  void LinkChild(const NodeHandle& parent_handle, SceneNodeImpl* parent_impl,
    const NodeHandle& child_handle, SceneNodeImpl* child_impl) noexcept;

  //! Un-links a node_handle from its parent and siblings, making it an orphan.
  //! Follow-up action is required to destroy it, add it to the roots, or
  //! re-parent it.
  void UnlinkNode(
    const NodeHandle& node_handle, SceneNodeImpl* node_impl) noexcept;

  void AddRootNode(const NodeHandle& node);
  void RemoveRootNode(const NodeHandle& node);
  void EnsureRootNodesValid() const noexcept;

  auto RelativeIsAlive(const NodeHandle& relative,
    const SceneNode& target) const -> std::optional<SceneNode>;

  auto RelativeIsAliveOrInvalidateTarget(const NodeHandle& relative,
    SceneNode& target) const -> std::optional<SceneNode>;

  //! Check if re-parenting would create a cycle in the hierarchy
  [[nodiscard]] auto WouldCreateCycle(
    const SceneNode& node, const SceneNode& new_parent) const noexcept -> bool;

  //! A node of this scene, found.
  struct LiveNode {
    NodeHandle handle;
    SceneNodeImpl* impl { nullptr };
    std::size_t ancestors { 0 };
    //! Its position among those that changed.
    std::size_t position { 0 };
    //! It was teleported, or one above it that it follows.
    bool starts_anew { false };
  };

  //! Notes what somebody has changed on a node. This and the one for the
  //! environment are the only way in: whoever changes something calls one of
  //! them, and nothing else.
  template <typename Change>
  auto NoteChange(
    const NodeHandle& handle, SceneNodeImpl& impl, const Change& change) -> void
  {
    NoteWhoDidIt();
    Remember(handle, impl, change);
  }
  auto NoteChange(const SceneEnvironment& environment,
    const detail::EnvironmentChange& change) -> void;
  auto NoteWhoDidIt() noexcept -> void;

  // They put down what waits for the update, and what the listeners will hear.
  // A kind of change that none of them takes does not compile.
  auto Remember(const NodeHandle& handle, SceneNodeImpl& impl,
    detail::CreatedChange change) -> void;
  auto Remember(const NodeHandle& handle, SceneNodeImpl& impl,
    detail::DestroyedChange change) -> void;
  auto Remember(const NodeHandle& handle, SceneNodeImpl& impl,
    detail::ParentChange change) -> void;
  auto Remember(const NodeHandle& handle, SceneNodeImpl& impl,
    const detail::PlaceChange& change) -> void;
  //! Remembers that a node has another place, and for whom this is news.
  auto RememberMove(const NodeHandle& handle, SceneNodeImpl& impl,
    const detail::PlaceChange& change,
    observer_ptr<const ISceneObserver> writer) -> void;
  //! Remembers where a node was before the tick has moved it.
  auto RememberMoveInTick(const NodeHandle& handle, SceneNodeImpl& impl,
    const LocalPlace& before) -> void;
  auto Remember(const NodeHandle& handle, SceneNodeImpl& impl,
    detail::TeleportChange change) -> void;
  auto Remember(const NodeHandle& handle, SceneNodeImpl& impl,
    detail::FlagsChange change) -> void;
  auto Remember(const NodeHandle& handle, SceneNodeImpl& impl,
    detail::LookChange change) -> void;
  auto Remember(const NodeHandle& handle, SceneNodeImpl& impl,
    detail::EffectChange change) -> void;
  auto Remember(const NodeHandle& handle, SceneNodeImpl& impl,
    const detail::LightChange& change) -> void;
  auto Remember(const NodeHandle& handle, SceneNodeImpl& impl,
    const detail::SlotChange& change) -> void;
  auto RememberActiveSlots(const NodeHandle& handle, SceneNodeImpl& impl,
    detail::SlotChange::Kind kind) -> void;
  auto RememberShapeIsGone() noexcept -> void;
  auto RememberLightIsGone(TypeId light) -> void;
  auto WaitForUpdate(const NodeHandle& handle, SceneNodeImpl& impl) -> void;

  auto SortChangedNodes() -> void;
  auto SortByAncestors() -> void;
  [[nodiscard]] auto CountAncestors(const SceneNodeImpl& node) const
    -> std::size_t;
  template <typename Visit>
  auto ForEachChild(const SceneNodeImpl& parent, const Visit& visit) -> void;

  auto UpdateFlags(const LiveNode& changed) -> void;
  [[nodiscard]] auto ApplyFlags(const LiveNode& node) -> bool;
  auto InheritFlags(SceneNodeImpl& node) const -> void;
  auto UpdatePlaces(const LiveNode& changed) -> void;
  auto CountNoted(const LiveNode& node) -> void;
  auto CountLook(SceneNodeImpl& node) -> void;
  auto CountEffect(SceneNodeImpl& node) -> void;
  auto CountPlace(SceneNodeImpl& node) -> void;
  auto CountStart(SceneNodeImpl& node) -> void;
  auto CountLight(SceneNodeImpl& node) -> void;

  //! Whether the last tick has moved it, and nobody since.
  [[nodiscard]] auto IsMovedInTick(SceneNodeImpl& node) const -> bool;
  auto DrawWithAllBelow(const LiveNode& moved, float part) -> void;
  auto DrawWhereTheyAre() -> void;

  //! Where a node stands in the world, with all edits made so far.
  [[nodiscard]] auto ComputeWorldPlace(const SceneNodeImpl& node) const
    -> WorldPlace;
  //! The same for what the node hangs on.
  [[nodiscard]] auto ComputeParentPlace(const SceneNodeImpl& node) const
    -> WorldPlace;
  //! How a node has to stand below the parent that it has now, to be at a place
  //! in the world.
  [[nodiscard]] auto ComputeLocalPlace(
    const SceneNodeImpl& node, const WorldPlace& world) const -> LocalPlace;
  //! Puts a node at a place in the world, below the parent that it has now.
  auto StandAt(SceneNodeImpl& node, const WorldPlace& world) const -> void;

  //! The node, for the scene itself to edit; null when it is gone, and then
  //! \p node is invalidated. An invalid node is a caller bug.
  auto FindToEdit(const SceneNode& node) const noexcept
    -> observer_ptr<SceneNodeImpl>;

  //! Unique ID for this scene (1-255). It is in the handle of each node.
  SceneId scene_id_;
  //! Ends after the nodes, whose components it has.
  mutable ComponentStore node_components_;
  std::shared_ptr<NodeTable> nodes_;
  //! How many nodes were ever made here.
  std::uint64_t births_ { 0U };
  //!< Set of root nodes for robust, duplicate-free management.
  std::vector<NodeHandle> root_nodes_;
  //! Those that changed since the last update, each of them once.
  std::vector<NodeHandle> changed_nodes_;
  bool needs_update_ { false };

  // The update works with these, and keeps them for their memory.
  std::vector<LiveNode> sorted_nodes_;
  std::vector<LiveNode> waiting_nodes_;

  //! A node that the last tick has moved.
  struct MovedNode {
    NodeHandle handle;
    LocalPlace before;
  };
  //! A node that is drawn at another place than where it is.
  struct DrawnNode {
    NodeHandle handle;
    SceneNodeImpl* impl { nullptr };
    WorldPlace place;
  };
  std::uint64_t tick_ { 0 };
  bool is_in_tick_ { false };
  std::vector<MovedNode> moved_nodes_;
  std::vector<DrawnNode> drawn_nodes_;

  detail::RevisionCounter<LookRevision> looks_;
  detail::RevisionCounter<EffectRevision> effects_;
  detail::RevisionCounter<PlaceRevision> places_;
  detail::RevisionCounter<StartRevision> starts_;
  detail::CountersByType<LightRevision> lights_;
  detail::CountersByType<EnvironmentRevision> systems_;
  detail::RevisionCounter<AuthoredRevision> authored_;
  int open_authoring_scopes_ { 0 };

  //! What the interfaces of the environment ask of the scene.
  class EnvironmentIsThere;
  template <EnvironmentSystemType T> class EnvironmentHas;
  [[nodiscard]] auto MustExist() const -> EnvironmentIsThere;
  template <EnvironmentSystemType T>
  [[nodiscard]] auto MustHave() const -> EnvironmentHas<T>;
  template <EnvironmentSystemType T> struct ComponentCallState;
  //! The system, to read it.
  template <EnvironmentSystemType T>
  [[nodiscard]] auto Read() const noexcept
    -> std::optional<std::reference_wrapper<const T>>;

  //! Always there. Others only see it when it has a system.
  std::unique_ptr<SceneEnvironment> environment_;
  //! Camera node the scene is viewed through; see ActiveCamera().
  NodeHandle active_camera_;

  LifetimeId lifetime_id_ { 0U };

  struct ObserverSubscription final {
    observer_ptr<ISceneObserver> observer;
    SceneMutationMask mutation_mask { SceneMutationMask::kAllMutations };
    uint64_t first_sequence { 0 };
  };

  [[nodiscard]] auto AsMutationCollector() const noexcept
    -> observer_ptr<internal::IMutationCollector>;
  auto NotifyLightChanged(
    const NodeHandle& handle, const SceneNodeImpl& impl) const -> void;
  auto NotifyObservers(SceneMutationMask mutation_type,
    const NodeHandle& node_handle, RuntimeScriptSlotId slot_id,
    observer_ptr<const ScriptingComponent::Slot> slot, uint64_t sequence,
    observer_ptr<const ISceneObserver> writer = {}) const -> void;
  //! Whether somebody hears that a node has moved, now or later, besides
  //! \p writer.
  [[nodiscard]] auto DoOthersHearOfMoves(
    observer_ptr<const ISceneObserver> writer) const noexcept -> bool;
  [[nodiscard]] auto ResolveScriptSlot(
    const NodeHandle& node_handle, RuntimeScriptSlotId slot_id) const noexcept
    -> observer_ptr<const ScriptingComponent::Slot>;
  auto UpdateMutationCollectionState(bool log_transition = true) -> void;

  //! While events are handed out, one that does not listen any more is null.
  std::vector<ObserverSubscription> observers_;
  bool is_handing_out_events_ { false };
  bool hydration_mutation_collection_enabled_ { false };
  std::optional<uint64_t> hydration_first_sequence_;
  std::unique_ptr<internal::IMutationCollector> mutation_collector_;
  std::unique_ptr<internal::IScriptSlotMutationProcessor>
    script_slot_processor_;
  std::unique_ptr<internal::IMutationDispatcher> mutation_dispatcher_;
  std::unique_ptr<DirectionalLightResolver> directional_light_resolver_;

  friend class AuthoringScope;
  friend class SceneNode;
  template <typename Derived, typename Owner> friend class SubInterfaceBase;
  template <typename Derived, typename Owner, typename T>
  friend class SettingsInterface;

  //=== Validation Helpers ===------------------------------------------------//

  // State struct to hold validated pointers and eliminate redundant
  // lookups
  struct SafeCallState {
    SceneNode* node { nullptr };
    SceneNodeImpl* node_impl { nullptr };
  };

  //! Hears from `SafeCall` why an edit of the environment failed.
  struct SafeCallReport {
    observer_ptr<const Scene> owner;
    EditError* error { nullptr }; // may be null

    auto LogSafeCallError(const char* reason) const noexcept -> void;
  };

  //! Validates, and then runs an operation of the scene.
  template <typename Validator, typename Func>
  auto SafeCall(Validator&& validator, Func&& func) const noexcept;

  //! Checks if the given node is owned by this scene.
  /*!
   This method checks if the given node has been created by this scene. It
   does not check if the node is valid or still alive.
  */
  [[nodiscard]] auto IsOwnerOf(const SceneNode& node) const -> bool;

  class BaseNodeValidator; // Mutating due to lazy invalidation
  class NodeIsValidValidator; // Mutating due to lazy invalidation
  class NodeIsValidAndInSceneValidator; // Mutating due to lazy invalidation
  class LeafNodeCanBeDestroyedValidator; // Mutating due to lazy invalidation

  OXGN_SCN_NDAPI auto NodeIsValidAndMine(SceneNode& node) const
    -> NodeIsValidAndInSceneValidator;
  OXGN_SCN_NDAPI auto NodeIsValidAndInScene(SceneNode& node) const
    -> NodeIsValidAndInSceneValidator;
  OXGN_SCN_NDAPI auto LeafNodeCanBeDestroyed(SceneNode& node) const
    -> LeafNodeCanBeDestroyedValidator;
};

} // namespace oxygen::scene
