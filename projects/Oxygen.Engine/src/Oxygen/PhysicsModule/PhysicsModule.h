//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/ReadingDomain.h>
#include <Oxygen/Base/ResourceHandle.h>
#include <Oxygen/Base/ResourceTable.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Physics/Aggregate/AggregateAuthority.h>
#include <Oxygen/Physics/Events/PhysicsEvents.h>
#include <Oxygen/Physics/Handles.h>
#include <Oxygen/Physics/PhysicsError.h>
#include <Oxygen/Physics/System/IAggregateApi.h>
#include <Oxygen/Physics/System/IBodyApi.h>
#include <Oxygen/Physics/System/ICharacterApi.h>
#include <Oxygen/Physics/System/IEventApi.h>
#include <Oxygen/Physics/System/IJointApi.h>
#include <Oxygen/Physics/System/IPhysicsSystem.h>
#include <Oxygen/Physics/System/IQueryApi.h>
#include <Oxygen/PhysicsModule/CookedScenePhysics.h>
#include <Oxygen/PhysicsModule/api_export.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen {
class IAsyncEngine;
}

namespace oxygen::physics {
namespace internal {
  struct ScenePhysicsTagFactory;
} // namespace internal

class ScenePhysicsTag {
  friend struct internal::ScenePhysicsTagFactory;
  ScenePhysicsTag() noexcept = default;
};

namespace internal {
  struct ScenePhysicsTagFactory {
    static auto Get() noexcept -> ScenePhysicsTag;
  };
} // namespace internal

/*!
 Scene/physics bridge module with strict phase ownership.

 Responsibilities:
 - Own physics backend lifetime (`IPhysicsSystem`) and one simulation world.
 - Maintain a physics-managed subset of scene nodes via a generation-safe
   binding table (`ResourceTable`) indexed by `ResourceHandle`, with O(1) lookup
   indices by node and body.
 - Reconcile scene lifecycle changes (transform changed / node destroyed)
   through the deferred scene mutation stream.
 - Preserve domain separation: scene mapping remains local to this module while
   backend domains remain handle-only and backend-agnostic.

 Phase contract:
 - `kFrameStart`: notice another scene, before anybody works with it.
 - `kFixedSimulation`: make structural changes that wait, push scene-authored
   transforms to tracked bodies, then step the physics world.
 - `kSceneMutation`: pull active physics transforms to tracked scene nodes and
   reconcile deferred lifecycle events.

 Integration contract:
 - Producers (scripts, game modules) mutate scene only in `kGameplay` or
   `kSceneMutation`.
 - Physics does not replace `kTransformPropagation`; scene transform propagation
   remains exclusively `Scene::Update()`.
 - Newly attached/changed bodies are allowed to become simulation-visible on the
   next fixed-simulation step (one-frame latency by design).
 - Aggregate extension domains (articulation/vehicle/soft-body) are integrated
   through `IPhysicsSystem` optional accessors without leaking scene types into
   backend APIs.

 Motion authority contract:
 - `body::BodyType::kStatic`: scene transform writes are ignored by the sync
   bridge after attach; no automatic pull from active-body stream.
 - `body::BodyType::kKinematic`: scene owns motion. Deferred transform mutations
   are pushed to physics in `kFixedSimulation`, right before a step. When its
   node was teleported, the body is put there at rest, and pushes nothing.
 - `body::BodyType::kDynamic`: physics owns motion. Active body transforms are
   pulled from physics in `kSceneMutation`.
 - Characters move when `ScenePhysics::MoveCharacter` is called. The result is
   converted from world to local and applied to the scene node through this
   module. After character attachment, scene-authored transform writes on that
   node are contract violations (debug-asserted) and are never enqueued into the
   rigid-body push path.
 - A scene node can be managed by exactly one motion authority source: either
   rigid-body mapping or character mapping, never both.
 - Aggregate authority baseline:
   - articulations and soft-bodies default to simulation authority,
   - vehicles default to command authority (control intent in gameplay, solver
     ownership in fixed simulation),
   - aggregate-to-scene mapping stays handle-based and domain-specific.

 Same-frame precedence:
 - If a dynamic body also receives scene-authored transform writes in the same
   frame, physics remains authoritative and the pulled dynamic pose wins.
*/
class PhysicsModule final : public engine::EngineModule,
                            public scene::ISceneObserver {
  OXYGEN_TYPED(PhysicsModule)

public:
  struct SyncDiagnostics final {
    uint64_t kinematic_push_attempts { 0 };
    uint64_t kinematic_push_success { 0 };
    uint64_t kinematic_push_skipped_untracked { 0 };
    uint64_t kinematic_push_skipped_non_kinematic { 0 };
    uint64_t kinematic_push_skipped_missing_node { 0 };
    uint64_t scene_pull_attempts { 0 };
    uint64_t scene_pull_success { 0 };
    uint64_t scene_pull_skipped_non_dynamic { 0 };
    uint64_t scene_pull_skipped_unmapped { 0 };
    uint64_t scene_pull_skipped_missing_node { 0 };
    uint64_t event_drain_calls { 0 };
    uint64_t event_drain_count { 0 };
  };

  struct ScenePhysicsEvent final {
    events::PhysicsEventType type { events::PhysicsEventType::kContactBegin };
    std::optional<scene::NodeHandle> node_a;
    std::optional<scene::NodeHandle> node_b;
    events::PhysicsEvent raw_event {};
  };

  //! Priority contract: must run after gameplay mutators (including
  //! ScriptingModule) and before RendererModule.
  OXGN_PHSYNC_API explicit PhysicsModule(engine::ModulePriority priority);
  /*! Testing/integration constructor that injects a prebuilt physics system.

   * Creates and owns one simulation world immediately. */
  OXGN_PHSYNC_API PhysicsModule(engine::ModulePriority priority,
    std::unique_ptr<system::IPhysicsSystem> physics_system);
  OXGN_PHSYNC_API ~PhysicsModule() override = default;

  OXYGEN_MAKE_NON_COPYABLE(PhysicsModule)
  OXYGEN_MAKE_NON_MOVABLE(PhysicsModule)

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override;

  [[nodiscard]] auto GetPriority() const noexcept
    -> engine::ModulePriority override;

  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> engine::ModulePhaseMask override;

  OXGN_PHSYNC_API auto OnAttached(observer_ptr<IAsyncEngine> engine) noexcept
    -> bool override;
  OXGN_PHSYNC_API auto OnShutdown() noexcept -> void override;
  OXGN_PHSYNC_API auto RegisterConsoleBindings(
    observer_ptr<console::Console> console) noexcept -> void override;
  OXGN_PHSYNC_API auto RegisterCommands(
    observer_ptr<commands::CommandRegistry> registry) noexcept -> void override;
  OXGN_PHSYNC_API auto ApplyConsoleCVars(
    observer_ptr<const console::Console> console) noexcept -> void override;

  /*! Beginning of a frame:
      - When the frame has another scene, destroy what belongs to the previous
        one, and observe the new one. */
  OXGN_PHSYNC_API auto OnFrameStart(observer_ptr<engine::FrameContext> context)
    -> void override;

  /*! Fixed simulation authority:
      - Right before a step, make the structural changes that wait, put
        kinematic bodies that were teleported at their nodes, and push the
        places of the others that the scene has reported since the last step.
      - Step the physics world once per fixed-simulation substep.
      - No scene graph transform writes in this phase. */
  OXGN_PHSYNC_API auto OnFixedSimulation(
    observer_ptr<engine::FrameContext> context) -> co::Co<> override;

  /*! Scene mutation reconciliation:
      - Pull active body transforms from physics and write back scene local
        transforms for physics-authored bodies (dynamic authority path).
      - Apply lifecycle reconciliation through deferred observer events. */
  OXGN_PHSYNC_API auto OnSceneMutation(
    observer_ptr<engine::FrameContext> context) -> co::Co<> override;

  //! Starts the physics of a cooked scene, before the scene is shown.
  /*!
   The module leaves the scene that it observed, with everything that was
   simulated for it, and observes `scene`. Each body starts where its node is.
   When one part cannot be created, nothing stays, and the module observes no
   scene until it sees the one of the frame.

   Call it at `kFrameStart`, in the frame that will have `scene`, before the
   module takes part in that phase.

   @param scene The scene that was built from the cooked one.
   @param nodes The nodes of the scene, by their index in its file.
   @param physics What `LoadScenePhysics` gave for the cooked scene.
  */
  OXGN_PHSYNC_NDAPI auto StartScenePhysics(scene::Scene& scene,
    std::span<const scene::SceneNode> nodes, const CookedScenePhysics& physics)
    -> Result<void, ScenePhysicsFailure>;

  //! Destroys a vehicle, whether a node has it or not. Its bodies stay.
  OXGN_PHSYNC_API auto DestroyVehicle(WorldId world_id, AggregateId vehicle_id)
    -> PhysicsResult<void>;
  //! Destroys a soft body, whether a node has it or not. The node stays.
  OXGN_PHSYNC_API auto DestroySoftBody(
    WorldId world_id, AggregateId soft_body_id) -> PhysicsResult<void>;

  // ISceneObserver implementation
  auto OnTransformChanged(const scene::NodeHandle& node_handle) noexcept
    -> void override;
  auto OnTeleported(const scene::NodeHandle& node_handle) noexcept
    -> void override;
  auto OnParentChanged(const scene::NodeHandle& node_handle) noexcept
    -> void override;
  auto OnNodeDestroyed(const scene::NodeHandle& node_handle) noexcept
    -> void override;

  OXGN_PHSYNC_API auto Bodies() noexcept -> system::IBodyApi&;
  OXGN_PHSYNC_API auto Shapes() noexcept -> system::IShapeApi&;
  OXGN_PHSYNC_API auto Characters() noexcept -> system::ICharacterApi&;
  OXGN_PHSYNC_API auto Joints() noexcept -> system::IJointApi&;
  OXGN_PHSYNC_API auto Queries() noexcept -> system::IQueryApi&;
  OXGN_PHSYNC_API auto Events() noexcept -> system::IEventApi&;
  OXGN_PHSYNC_API auto Aggregates() noexcept -> system::IAggregateApi&;
  OXGN_PHSYNC_API auto Articulations() noexcept -> system::IArticulationApi&;
  OXGN_PHSYNC_API auto Vehicles() noexcept -> system::IVehicleApi&;
  OXGN_PHSYNC_API auto SoftBodies() noexcept -> system::ISoftBodyApi&;

  // ScenePhysics integration surface (tag-gated).
  [[nodiscard]] auto IsNodeInObservedScene(ScenePhysicsTag /*tag*/,
    const scene::NodeHandle& node_handle) const noexcept -> bool
  {
    return IsNodeInObservedScene(node_handle);
  }
  OXGN_PHSYNC_API auto RegisterNodeBodyMapping(ScenePhysicsTag /*tag*/,
    const scene::NodeHandle& node_handle, BodyId body_id,
    body::BodyType body_type) -> void
  {
    RegisterNodeBodyMapping(node_handle, body_id, body_type);
  }
  OXGN_PHSYNC_NDAPI auto GetBodyIdForNode(ScenePhysicsTag /*tag*/,
    const scene::NodeHandle& node_handle) const -> BodyId
  {
    return GetBodyIdForNode(node_handle);
  }
  OXGN_PHSYNC_NDAPI auto GetNodeForBodyId(ScenePhysicsTag /*tag*/,
    BodyId body_id) const -> std::optional<scene::NodeHandle>
  {
    return GetNodeForBodyId(body_id);
  }
  OXGN_PHSYNC_API auto RegisterNodeCharacterMapping(ScenePhysicsTag /*tag*/,
    const scene::NodeHandle& node_handle, CharacterId character_id) -> void
  {
    RegisterNodeCharacterMapping(node_handle, character_id);
  }
  OXGN_PHSYNC_NDAPI auto GetCharacterIdForNode(ScenePhysicsTag /*tag*/,
    const scene::NodeHandle& node_handle) const -> CharacterId
  {
    return GetCharacterIdForNode(node_handle);
  }
  OXGN_PHSYNC_NDAPI auto GetAggregateIdForNode(ScenePhysicsTag /*tag*/,
    const scene::NodeHandle& node_handle) const -> AggregateId
  {
    return GetAggregateIdForNode(node_handle);
  }
  OXGN_PHSYNC_API auto ApplyWorldPoseToNode(ScenePhysicsTag /*tag*/,
    const scene::NodeHandle& node_handle, const Vec3& world_position,
    const Quat& world_rotation) -> bool
  {
    return ApplyWorldPoseToNode(node_handle, world_position, world_rotation);
  }

  // Testing surface (prefer facade APIs for runtime/public clients).
  OXGN_PHSYNC_NDAPI auto GetWorldId() const noexcept -> WorldId;
  OXGN_PHSYNC_NDAPI auto GetSyncDiagnostics() const noexcept -> SyncDiagnostics;
  OXGN_PHSYNC_NDAPI auto GetBodyTypeForBodyId(BodyId body_id) const
    -> std::optional<body::BodyType>;
  OXGN_PHSYNC_NDAPI auto GetNodeForBodyId(BodyId body_id) const
    -> std::optional<scene::NodeHandle>;
  OXGN_PHSYNC_NDAPI auto GetNodeForCharacterId(CharacterId character_id) const
    -> std::optional<scene::NodeHandle>;
  OXGN_PHSYNC_API auto RegisterNodeAggregateMapping(
    const scene::NodeHandle& node_handle, AggregateId aggregate_id,
    aggregate::AggregateAuthority authority) -> void;
  OXGN_PHSYNC_NDAPI auto GetAggregateIdForNode(
    const scene::NodeHandle& node_handle) const -> AggregateId;
  OXGN_PHSYNC_NDAPI auto HasAggregateForNode(
    const scene::NodeHandle& node_handle) const -> bool;
  OXGN_PHSYNC_NDAPI auto GetNodeForAggregateId(AggregateId aggregate_id) const
    -> std::optional<scene::NodeHandle>;
  OXGN_PHSYNC_NDAPI auto GetAggregateAuthorityForAggregateId(
    AggregateId aggregate_id) const
    -> std::optional<aggregate::AggregateAuthority>;
  OXGN_PHSYNC_NDAPI auto ConsumeSceneEvents() -> std::vector<ScenePhysicsEvent>;

private:
  struct PhysicsBinding final {
    WorldId world_id { kInvalidWorldId };
    BodyId body_id { kInvalidBodyId };
    body::BodyType body_type { body::BodyType::kStatic };
    scene::NodeHandle node_handle;
  };
  using PhysicsBindingTable = ResourceTable<PhysicsBinding>;
  struct CharacterBinding final {
    WorldId world_id { kInvalidWorldId };
    CharacterId character_id { kInvalidCharacterId };
    scene::NodeHandle node_handle;
  };
  using CharacterBindingTable = ResourceTable<CharacterBinding>;
  struct AggregateBinding final {
    WorldId world_id { kInvalidWorldId };
    AggregateId aggregate_id { kInvalidAggregateId };
    aggregate::AggregateAuthority authority {
      aggregate::AggregateAuthority::kSimulation,
    };
    scene::NodeHandle node_handle;
  };
  using AggregateBindingTable = ResourceTable<AggregateBinding>;
  static constexpr ResourceHandle::ResourceTypeT kBindingResourceType { 0xB1 };
  static constexpr ResourceHandle::ResourceTypeT kCharacterBindingResourceType {
    0xB2,
  };
  static constexpr ResourceHandle::ResourceTypeT kAggregateBindingResourceType {
    0xB3,
  };

  struct KinematicTarget final {
    BodyId body_id { kInvalidBodyId };
    Vec3 position { 0.0F, 0.0F, 0.0F };
    Quat rotation { 1.0F, 0.0F, 0.0F, 0.0F };
  };

  auto ObserveScene(scene::Scene& scene) -> void;
  //! Leaves the observed scene, and removes all that was simulated for it.
  auto ReleaseScene() -> void;
  auto FlushStructuralChanges() -> void;
  //! Where the node of a kinematic body is now, or nothing when `node_handle`
  //! has no such body.
  [[nodiscard]] auto ResolveKinematicTarget(scene::Scene& scene,
    const scene::NodeHandle& node_handle) -> std::optional<KinematicTarget>;
  //! Puts the kinematic bodies whose nodes were teleported at their nodes.
  auto PlaceTeleportedBodies(scene::Scene& scene) -> void;
  //! Whether somebody else than this module has written the node of a
  //! character, which nobody may do.
  [[nodiscard]] auto IsWriteToCharacter(
    const scene::NodeHandle& node_handle) const noexcept -> bool;
  //! Sends kinematic bodies on the way to their nodes, and stops those that
  //! have arrived.
  /*!
   A body gets one speed for all steps that the frame still has, so it moves
   evenly and arrives with the last one. It would keep that speed afterwards, so
   it is told to stay as soon as it is not written any more.
  */
  auto PushKinematicPoses(scene::Scene& scene, float fixed_delta_seconds,
    std::uint32_t steps_left) -> void;
  auto UnregisterObservedSceneObserver() -> void;
  [[nodiscard]] auto IsNodeInObservedScene(
    const scene::NodeHandle& node_handle) const noexcept -> bool;
  auto RegisterNodeBodyMapping(const scene::NodeHandle& node_handle,
    BodyId body_id, body::BodyType body_type) -> void;
  auto RegisterNodeCharacterMapping(
    const scene::NodeHandle& node_handle, CharacterId character_id) -> void;
  [[nodiscard]] auto GetBodyIdForNode(
    const scene::NodeHandle& node_handle) const -> BodyId;
  [[nodiscard]] auto HasBodyForNode(const scene::NodeHandle& node_handle) const
    -> bool;
  [[nodiscard]] auto GetCharacterIdForNode(
    const scene::NodeHandle& node_handle) const -> CharacterId;
  [[nodiscard]] auto HasCharacterForNode(
    const scene::NodeHandle& node_handle) const -> bool;
  auto ApplyWorldPoseToNode(const scene::NodeHandle& node_handle,
    const Vec3& world_position, const Quat& world_rotation) -> bool;
  auto RemoveBinding(ResourceHandle binding_handle) -> bool;
  auto RemoveCharacterBinding(ResourceHandle binding_handle) -> bool;
  auto RemoveAggregateBinding(ResourceHandle binding_handle) -> bool;
  auto DestroyAllTrackedBodies() -> void;
  auto DestroyAllTrackedCharacters() -> void;
  auto DestroyAggregateByDomain(AggregateId aggregate_id,
    aggregate::AggregateAuthority authority) -> PhysicsResult<void>;
  auto DestroyAllTrackedAggregates() -> void;
  //! Puts the nodes of the rigid bodies that are awake where these are.
  auto PullRigidBodies(scene::Scene& scene) -> void;
  //! Puts the node of each soft body at the centre of its mass.
  auto PullSoftBodies(scene::Scene& scene) -> void;
  auto ForgetAggregate(AggregateId aggregate_id) -> void;
  auto TakePendingEvents() -> std::vector<events::PhysicsEvent>;
  auto DrainPhysicsEvents() -> void;
  auto CountStatistics() -> nlohmann::json;

  engine::ModulePriority priority_;
  observer_ptr<IAsyncEngine> engine_;
  observer_ptr<scene::Scene> observed_scene_;
  std::weak_ptr<scene::Scene> observed_scene_owner_;
  std::unique_ptr<system::IPhysicsSystem> physics_system_;
  WorldId world_id_ { kInvalidWorldId };
  //! The value of `phys.gravity` that the world has.
  double gravity_ { GravityMagnitude };
  // Only this module looks at the bindings, on one thread. So all of them have
  // the same readers, and their number is always the same.
  static constexpr ResourceHandle::CustomT kTableNumber { 0 };
  ReadingDomain binding_readers_;
  PhysicsBindingTable bindings_ {
    kBindingResourceType,
    kTableNumber,
    binding_readers_,
  };
  CharacterBindingTable character_bindings_ {
    kCharacterBindingResourceType,
    kTableNumber,
    binding_readers_,
  };
  AggregateBindingTable aggregate_bindings_ {
    kAggregateBindingResourceType,
    kTableNumber,
    binding_readers_,
  };
  std::unordered_map<scene::NodeHandle, ResourceHandle> node_to_binding_;
  std::unordered_map<BodyId, ResourceHandle> body_to_binding_;
  std::unordered_map<scene::NodeHandle, ResourceHandle>
    node_to_character_binding_;
  std::unordered_map<CharacterId, ResourceHandle> character_to_binding_;
  std::unordered_map<scene::NodeHandle, ResourceHandle>
    node_to_aggregate_binding_;
  std::unordered_map<AggregateId, ResourceHandle> aggregate_to_binding_;
  std::unordered_set<scene::NodeHandle> expected_character_transform_updates_;
  std::unordered_set<scene::NodeHandle> pending_transform_updates_;
  std::unordered_set<scene::NodeHandle> teleported_nodes_;
  //! Nodes whose kinematic bodies have a speed.
  std::unordered_set<scene::NodeHandle> moving_kinematic_nodes_;
  //! Steps until the bodies of `moving_kinematic_nodes_` are at their nodes.
  std::uint32_t steps_until_arrival_ { 0U };
  std::uint32_t steps_taken_this_frame_ { 0U };
  std::unordered_set<AggregateId> soft_body_sync_logged_;
  std::unordered_map<AggregateId, Vec3> soft_body_initial_center_of_mass_;
  std::unordered_set<AggregateId> soft_body_motion_confirmed_logged_;
  std::vector<ScenePhysicsEvent> scene_events_;
  SyncDiagnostics diagnostics_ {};
};

} // namespace oxygen::physics
