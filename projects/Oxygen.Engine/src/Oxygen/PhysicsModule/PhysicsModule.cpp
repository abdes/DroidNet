//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <glm/ext/quaternion_common.hpp>
#include <glm/ext/quaternion_geometric.hpp>
#include <glm/geometric.hpp>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/ResourceHandle.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Console/CVar.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Phase.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/Schema/Generated.Units.h>
#include <Oxygen/Engine/IAsyncEngine.h> // IWYU pragma: keep
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Physics/Aggregate/AggregateAuthority.h>
#include <Oxygen/Physics/Body/BodyDesc.h>
#include <Oxygen/Physics/Events/PhysicsEvents.h>
#include <Oxygen/Physics/Handles.h>
#include <Oxygen/Physics/Physics.h>
#include <Oxygen/Physics/PhysicsError.h>
#include <Oxygen/Physics/System/IAggregateApi.h>
#include <Oxygen/Physics/System/IArticulationApi.h>
#include <Oxygen/Physics/System/IBodyApi.h>
#include <Oxygen/Physics/System/ICharacterApi.h>
#include <Oxygen/Physics/System/IEventApi.h>
#include <Oxygen/Physics/System/IJointApi.h>
#include <Oxygen/Physics/System/IPhysicsSystem.h>
#include <Oxygen/Physics/System/IQueryApi.h>
#include <Oxygen/Physics/System/IShapeApi.h>
#include <Oxygen/Physics/System/ISoftBodyApi.h>
#include <Oxygen/Physics/System/IVehicleApi.h>
#include <Oxygen/Physics/System/IWorldApi.h>
#include <Oxygen/Physics/World/WorldDesc.h>
#include <Oxygen/PhysicsModule/CookedScenePhysics.h>
#include <Oxygen/PhysicsModule/Internal/SceneCreation.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scene/Types/NodeHandle.h>

namespace oxygen::physics {
namespace {

  constexpr auto kCVarGravity = std::string_view { "phys.gravity" };
  constexpr auto kCommandStats = std::string_view { "phys.stats" };
  //! In m/s^2. The Sun has 274.
  constexpr auto kStrongestGravity = 1000.0;

  auto FixedDeltaSeconds(observer_ptr<engine::FrameContext> context) -> float
  {
    using Seconds = std::chrono::duration<float>;
    const auto timing = context->GetModuleTimingData();
    return std::chrono::duration_cast<Seconds>(timing.fixed_delta_time.get())
      .count();
  }

  //! Whether a body is where its node is, as exactly as a place can be computed
  //! from several others.
  auto IsSamePlace(const Vec3& position, const Quat& rotation,
    const Vec3& other_position, const Quat& other_rotation) -> bool
  {
    constexpr auto kDistance = 1.0e-4F;
    constexpr auto kTurn = 1.0e-6F;
    // Two opposite quaternions are the same rotation.
    const auto turn = 1.0F - std::abs(glm::dot(rotation, other_rotation));
    return glm::distance(position, other_position) < kDistance && turn < kTurn;
  }

} // namespace

PhysicsModule::PhysicsModule(engine::ModulePriority priority)
  : priority_(priority)
{
}

auto PhysicsModule::GetName() const noexcept -> std::string_view
{
  return "PhysicsModule";
}

auto PhysicsModule::GetPriority() const noexcept -> engine::ModulePriority
{
  return priority_;
}

auto PhysicsModule::GetSupportedPhases() const noexcept
  -> engine::ModulePhaseMask
{
  return engine::MakeModuleMask<core::PhaseId::kFrameStart,
    core::PhaseId::kFixedSimulation, core::PhaseId::kPhysicsStep>();
}

auto PhysicsModule::GetSyncDiagnostics() const noexcept -> SyncDiagnostics
{
  return diagnostics_;
}

PhysicsModule::PhysicsModule(engine::ModulePriority priority,
  std::unique_ptr<system::IPhysicsSystem> physics_system)
  : priority_(priority)
  , physics_system_(std::move(physics_system))
{
  CHECK_NOTNULL_F(physics_system_.get());
  const auto world_result
    = physics_system_->Worlds().CreateWorld(world::WorldDesc {});
  CHECK_F(world_result.has_value(),
    "PhysicsModule failed to create simulation world.");
  world_id_ = world_result.value();
  CHECK_F(world_id_ != kInvalidWorldId,
    "PhysicsModule created an invalid world handle.");
}

auto PhysicsModule::Bodies() noexcept -> system::IBodyApi&
{
  CHECK_NOTNULL_F(physics_system_.get());
  return physics_system_->Bodies();
}

auto PhysicsModule::Shapes() noexcept -> system::IShapeApi&
{
  CHECK_NOTNULL_F(physics_system_.get());
  return physics_system_->Shapes();
}

auto PhysicsModule::Characters() noexcept -> system::ICharacterApi&
{
  CHECK_NOTNULL_F(physics_system_.get());
  return physics_system_->Characters();
}

auto PhysicsModule::Joints() noexcept -> system::IJointApi&
{
  CHECK_NOTNULL_F(physics_system_.get());
  return physics_system_->Joints();
}

auto PhysicsModule::Aggregates() noexcept -> system::IAggregateApi&
{
  CHECK_NOTNULL_F(physics_system_.get());
  return physics_system_->Aggregates();
}

auto PhysicsModule::Events() noexcept -> system::IEventApi&
{
  CHECK_NOTNULL_F(physics_system_.get());
  return physics_system_->Events();
}

auto PhysicsModule::Queries() noexcept -> system::IQueryApi&
{
  CHECK_NOTNULL_F(physics_system_.get());
  return physics_system_->Queries();
}

auto PhysicsModule::Articulations() noexcept -> system::IArticulationApi&
{
  CHECK_NOTNULL_F(physics_system_.get());
  return physics_system_->Articulations();
}

auto PhysicsModule::Vehicles() noexcept -> system::IVehicleApi&
{
  CHECK_NOTNULL_F(physics_system_.get());
  return physics_system_->Vehicles();
}

auto PhysicsModule::SoftBodies() noexcept -> system::ISoftBodyApi&
{
  CHECK_NOTNULL_F(physics_system_.get());
  return physics_system_->SoftBodies();
}

auto PhysicsModule::GetWorldId() const noexcept -> WorldId { return world_id_; }

auto PhysicsModule::IsNodeInObservedScene(
  const scene::NodeHandle& node_handle) const noexcept -> bool
{
  if (observed_scene_ == nullptr || !node_handle.IsValid()) {
    return false;
  }
  const auto observed_owner = observed_scene_owner_.lock();
  if (!observed_owner || observed_owner.get() != observed_scene_.get()) {
    return false;
  }
  return node_handle.GetSceneId() == observed_owner->GetId();
}

auto PhysicsModule::GetBodyTypeForBodyId(BodyId body_id) const
  -> std::optional<body::BodyType>
{
  const auto it = body_to_binding_.find(body_id);
  if (it == body_to_binding_.end()) {
    return std::nullopt;
  }
  const auto* binding = bindings_.FindExclusive(it->second);
  if (binding == nullptr) {
    return std::nullopt;
  }
  return binding->body_type;
}

auto PhysicsModule::RegisterNodeBodyMapping(
  const scene::NodeHandle& node_handle, const BodyId body_id,
  const body::BodyType body_type) -> void
{
  if (!node_handle.IsValid() || body_id == kInvalidBodyId) {
    return;
  }

  if (const auto existing_node_it = node_to_binding_.find(node_handle);
    existing_node_it != node_to_binding_.end()) {
    (void)RemoveBinding(existing_node_it->second);
  }
  if (const auto existing_body_it = body_to_binding_.find(body_id);
    existing_body_it != body_to_binding_.end()) {
    (void)RemoveBinding(existing_body_it->second);
  }
  DCHECK_F(!node_to_character_binding_.contains(node_handle),
    "Physics authority conflict: node already has a character mapping.");
  if (node_to_character_binding_.contains(node_handle)) {
    return;
  }

  const auto binding_handle = bindings_.Emplace(PhysicsBinding {
    .world_id = world_id_,
    .body_id = body_id,
    .body_type = body_type,
    .node_handle = node_handle,
  });
  node_to_binding_.insert_or_assign(node_handle, binding_handle);
  body_to_binding_.insert_or_assign(body_id, binding_handle);
}

auto PhysicsModule::GetBodyIdForNode(const scene::NodeHandle& node_handle) const
  -> BodyId
{
  const auto it = node_to_binding_.find(node_handle);
  if (it == node_to_binding_.end()) {
    return kInvalidBodyId;
  }
  const auto* binding = bindings_.FindExclusive(it->second);
  if (binding == nullptr) {
    return kInvalidBodyId;
  }
  return binding->body_id;
}

auto PhysicsModule::HasBodyForNode(const scene::NodeHandle& node_handle) const
  -> bool
{
  return GetBodyIdForNode(node_handle) != kInvalidBodyId;
}

auto PhysicsModule::GetNodeForBodyId(const BodyId body_id) const
  -> std::optional<scene::NodeHandle>
{
  const auto it = body_to_binding_.find(body_id);
  if (it == body_to_binding_.end()) {
    return std::nullopt;
  }
  const auto* binding = bindings_.FindExclusive(it->second);
  if (binding == nullptr || !binding->node_handle.IsValid()) {
    return std::nullopt;
  }
  return binding->node_handle;
}

auto PhysicsModule::RegisterNodeCharacterMapping(
  const scene::NodeHandle& node_handle, const CharacterId character_id) -> void
{
  if (!node_handle.IsValid() || character_id == kInvalidCharacterId) {
    return;
  }

  if (const auto existing_node_it
    = node_to_character_binding_.find(node_handle);
    existing_node_it != node_to_character_binding_.end()) {
    (void)RemoveCharacterBinding(existing_node_it->second);
  }
  if (const auto existing_character_it
    = character_to_binding_.find(character_id);
    existing_character_it != character_to_binding_.end()) {
    (void)RemoveCharacterBinding(existing_character_it->second);
  }
  DCHECK_F(!node_to_binding_.contains(node_handle),
    "Physics authority conflict: node already has a rigid body mapping.");
  if (node_to_binding_.contains(node_handle)) {
    return;
  }
  DCHECK_F(!node_to_aggregate_binding_.contains(node_handle),
    "Physics authority conflict: node already has an aggregate mapping.");
  if (node_to_aggregate_binding_.contains(node_handle)) {
    return;
  }

  const auto binding_handle = character_bindings_.Emplace(CharacterBinding {
    .world_id = world_id_,
    .character_id = character_id,
    .node_handle = node_handle,
  });
  node_to_character_binding_.insert_or_assign(node_handle, binding_handle);
  character_to_binding_.insert_or_assign(character_id, binding_handle);
}

auto PhysicsModule::GetCharacterIdForNode(
  const scene::NodeHandle& node_handle) const -> CharacterId
{
  const auto it = node_to_character_binding_.find(node_handle);
  if (it == node_to_character_binding_.end()) {
    return kInvalidCharacterId;
  }
  const auto* binding = character_bindings_.FindExclusive(it->second);
  if (binding == nullptr) {
    return kInvalidCharacterId;
  }
  return binding->character_id;
}

auto PhysicsModule::HasCharacterForNode(
  const scene::NodeHandle& node_handle) const -> bool
{
  return GetCharacterIdForNode(node_handle) != kInvalidCharacterId;
}

auto PhysicsModule::GetNodeForCharacterId(const CharacterId character_id) const
  -> std::optional<scene::NodeHandle>
{
  const auto it = character_to_binding_.find(character_id);
  if (it == character_to_binding_.end()) {
    return std::nullopt;
  }
  const auto* binding = character_bindings_.FindExclusive(it->second);
  if (binding == nullptr || !binding->node_handle.IsValid()) {
    return std::nullopt;
  }
  return binding->node_handle;
}

auto PhysicsModule::RegisterNodeAggregateMapping(
  const scene::NodeHandle& node_handle, const AggregateId aggregate_id,
  const aggregate::AggregateAuthority authority) -> void
{
  if (!node_handle.IsValid() || aggregate_id == kInvalidAggregateId) {
    return;
  }
  DCHECK_F(IsNodeInObservedScene(node_handle),
    "Aggregate mapping contract violated: node must belong to currently "
    "observed scene.");
  if (!IsNodeInObservedScene(node_handle)) {
    return;
  }

  if (const auto existing_node_it
    = node_to_aggregate_binding_.find(node_handle);
    existing_node_it != node_to_aggregate_binding_.end()) {
    (void)RemoveAggregateBinding(existing_node_it->second);
  }
  if (const auto existing_aggregate_it
    = aggregate_to_binding_.find(aggregate_id);
    existing_aggregate_it != aggregate_to_binding_.end()) {
    (void)RemoveAggregateBinding(existing_aggregate_it->second);
  }
  DCHECK_F(!node_to_character_binding_.contains(node_handle),
    "Physics authority conflict: node already has a character mapping.");
  if (node_to_character_binding_.contains(node_handle)) {
    return;
  }

  const auto binding_handle = aggregate_bindings_.Emplace(AggregateBinding {
    .world_id = world_id_,
    .aggregate_id = aggregate_id,
    .authority = authority,
    .node_handle = node_handle,
  });
  node_to_aggregate_binding_.insert_or_assign(node_handle, binding_handle);
  aggregate_to_binding_.insert_or_assign(aggregate_id, binding_handle);
}

auto PhysicsModule::GetAggregateIdForNode(
  const scene::NodeHandle& node_handle) const -> AggregateId
{
  const auto it = node_to_aggregate_binding_.find(node_handle);
  if (it == node_to_aggregate_binding_.end()) {
    return kInvalidAggregateId;
  }
  const auto* binding = aggregate_bindings_.FindExclusive(it->second);
  if (binding == nullptr) {
    return kInvalidAggregateId;
  }
  return binding->aggregate_id;
}

auto PhysicsModule::HasAggregateForNode(
  const scene::NodeHandle& node_handle) const -> bool
{
  return GetAggregateIdForNode(node_handle) != kInvalidAggregateId;
}

auto PhysicsModule::GetNodeForAggregateId(const AggregateId aggregate_id) const
  -> std::optional<scene::NodeHandle>
{
  const auto it = aggregate_to_binding_.find(aggregate_id);
  if (it == aggregate_to_binding_.end()) {
    return std::nullopt;
  }
  const auto* binding = aggregate_bindings_.FindExclusive(it->second);
  if (binding == nullptr || !binding->node_handle.IsValid()) {
    return std::nullopt;
  }
  return binding->node_handle;
}

auto PhysicsModule::GetAggregateAuthorityForAggregateId(
  const AggregateId aggregate_id) const
  -> std::optional<aggregate::AggregateAuthority>
{
  const auto it = aggregate_to_binding_.find(aggregate_id);
  if (it == aggregate_to_binding_.end()) {
    return std::nullopt;
  }
  const auto* binding = aggregate_bindings_.FindExclusive(it->second);
  if (binding == nullptr) {
    return std::nullopt;
  }
  return binding->authority;
}

auto PhysicsModule::ApplyWorldPoseToNode(const scene::NodeHandle& node_handle,
  const Vec3& world_position, const Quat& world_rotation) -> bool
{
  if (observed_scene_ == nullptr || !node_handle.IsValid()) {
    return false;
  }
  const auto observed_owner = observed_scene_owner_.lock();
  if (!observed_owner || observed_owner.get() != observed_scene_.get()) {
    return false;
  }
  return observed_owner->PutInWorld(
    node_handle, world_position, world_rotation, observer_ptr { this });
}

auto PhysicsModule::ConsumeSceneEvents() -> std::vector<ScenePhysicsEvent>
{
  std::vector<ScenePhysicsEvent> drained {};
  drained.swap(scene_events_);
  return drained;
}

auto PhysicsModule::OnAttached(observer_ptr<IAsyncEngine> engine) noexcept
  -> bool
{
  engine_ = engine;
  CHECK_NOTNULL_F(engine_.get());

  if (physics_system_ != nullptr) {
    CHECK_F(world_id_ != kInvalidWorldId,
      "Injected PhysicsModule must have a valid world id.");
    return true;
  }

  const auto requested_backend = engine_->GetEngineConfig().physics.backend;
  auto physics_system_result = CreatePhysicsSystem(requested_backend);
  CHECK_F(physics_system_result.has_value(),
    "PhysicsModule requires available backend '{}'.", requested_backend);
  physics_system_ = *std::move(physics_system_result);
  CHECK_NOTNULL_F(physics_system_.get());

  const auto world_result = physics_system_->Worlds().CreateWorld(
    world::WorldDesc { .limits = engine_->GetEngineConfig().physics.limits });
  CHECK_F(world_result.has_value(),
    "PhysicsModule failed to create simulation world.");
  world_id_ = *world_result;
  CHECK_F(world_id_ != kInvalidWorldId,
    "PhysicsModule created an invalid world handle.");

  return true;
}

auto PhysicsModule::RegisterConsoleBindings(
  const observer_ptr<console::Console> console) noexcept -> void
{
  if (console == nullptr) {
    return;
  }
  static_cast<void>(console->RegisterCVar(console::CVarDefinition {
    .name = std::string { kCVarGravity },
    .help = "How strongly bodies are pulled down, in m/s^2. What is at rest "
            "notices a change when something touches it",
    .unit = std::string(data::units::kMetrePerSecondSquared),
    .default_value = gravity_,
    .flags = console::CVarFlags::kNone,
    .min_value = -kStrongestGravity,
    .max_value = kStrongestGravity,
  }));
}

auto PhysicsModule::ApplyConsoleCVars(
  const observer_ptr<const console::Console> console) noexcept -> void
{
  auto gravity = gravity_;
  if (console == nullptr || physics_system_ == nullptr
    || !console->TryGetCVarValue<double>(kCVarGravity, gravity)
    || gravity == gravity_) {
    return;
  }
  const auto changed = physics_system_->Worlds().SetGravity(
    world_id_, space::move::Down * static_cast<float>(gravity));
  if (changed.has_error()) {
    LOG_F(ERROR, "The gravity stays as it is: {}", to_string(changed.error()));
    return;
  }
  gravity_ = gravity;
}

auto PhysicsModule::RegisterCommands(
  const observer_ptr<commands::CommandRegistry> registry) noexcept -> void
{
  if (registry == nullptr) {
    return;
  }
  static_cast<void>(registry->Register(commands::CommandDefinition {
    .name = std::string { kCommandStats },
    .label = "Physics Statistics",
    .help = "Count what is simulated for the scene, and what passed between "
            "the scene and the simulation",
    .handler = [this](const commands::CommandArgs&,
                 const commands::CommandContext&) -> commands::CommandResult {
      auto counts = CountStatistics();
      auto text = fmt::format("bodies: {}, awake with the characters: {}\n"
                              "characters: {}\n"
                              "vehicles: {}\n"
                              "soft bodies: {}\n"
                              "groups: {}\n"
                              "places given to the simulation: {}\n"
                              "places taken from it: {}\n"
                              "contact events: {}\n",
        counts.at("bodies").dump(), counts.at("awake").dump(),
        counts.at("characters").dump(), counts.at("vehicles").dump(),
        counts.at("soft_bodies").dump(), counts.at("groups").dump(),
        counts.at("places_given").dump(), counts.at("places_taken").dump(),
        counts.at("contact_events").dump());
      return commands::CommandResult::Success(
        std::move(text), std::move(counts));
    },
  }));
}

auto PhysicsModule::CountStatistics() -> nlohmann::json
{
  auto awake = std::vector<system::ActiveBodyTransform>(
    body_to_binding_.size() + character_to_binding_.size());
  const auto awake_count = physics_system_->Worlds()
                             .GetActiveBodyTransforms(world_id_, awake)
                             .value_or(std::size_t { 0U });
  auto vehicles = std::size_t { 0U };
  auto soft_bodies = std::size_t { 0U };
  for (const auto& id : aggregate_to_binding_ | std::views::keys) {
    if (Vehicles().GetState(world_id_, id).has_value()) {
      ++vehicles;
    } else if (SoftBodies().GetState(world_id_, id).has_value()) {
      ++soft_bodies;
    }
  }
  return {
    { "bodies", body_to_binding_.size() },
    // With the characters.
    { "awake", awake_count },
    { "characters", character_to_binding_.size() },
    { "vehicles", vehicles },
    { "soft_bodies", soft_bodies },
    { "groups", aggregate_to_binding_.size() - vehicles - soft_bodies },
    { "places_given", diagnostics_.kinematic_push_success },
    { "places_taken", diagnostics_.scene_pull_success },
    { "contact_events", diagnostics_.event_drain_count },
  };
}

auto PhysicsModule::OnShutdown() noexcept -> void
{
  CHECK_NOTNULL_F(physics_system_.get());
  CHECK_F(
    world_id_ != kInvalidWorldId, "PhysicsModule world id must be valid.");

  ReleaseScene();
  [[maybe_unused]] const auto result
    = physics_system_->Worlds().DestroyWorld(world_id_);

  world_id_ = kInvalidWorldId;
  physics_system_.reset();
  engine_ = nullptr;
}

auto PhysicsModule::OnFrameStart(
  const observer_ptr<engine::FrameContext> context) -> void
{
  DCHECK_NOTNULL_F(context.get());
  DCHECK_EQ_F(context->GetCurrentPhase(), core::PhaseId::kFrameStart,
    "PhysicsModule::OnFrameStart must run only during kFrameStart.");
  steps_taken_this_frame_ = 0U;
  const auto scene = context->GetScene();
  // A new scene can have the address of one that is gone.
  const auto is_observed = scene == observed_scene_
    && (scene == nullptr || !observed_scene_owner_.expired());
  if (is_observed) {
    return;
  }
  ReleaseScene();
  if (scene != nullptr) {
    ObserveScene(*scene);
  }
}

auto PhysicsModule::FlushStructuralChanges() -> void
{
  const auto flush_result
    = physics_system_->Bodies().FlushStructuralChanges(world_id_);
  CHECK_F(flush_result.has_value(),
    "PhysicsModule failed to flush deferred body structural changes.");
  const auto aggregate_flush_result
    = physics_system_->Aggregates().FlushStructuralChanges(world_id_);
  CHECK_F(aggregate_flush_result.has_value(),
    "PhysicsModule failed to flush deferred aggregate structural changes.");
  const auto vehicle_flush_result
    = physics_system_->Vehicles().FlushStructuralChanges(world_id_);
  CHECK_F(vehicle_flush_result.has_value(),
    "PhysicsModule failed to flush deferred vehicle structural changes.");
  const auto articulation_flush_result
    = physics_system_->Articulations().FlushStructuralChanges(world_id_);
  CHECK_F(articulation_flush_result.has_value(),
    "PhysicsModule failed to flush deferred articulation structural "
    "changes.");
  const auto soft_body_flush_result
    = physics_system_->SoftBodies().FlushStructuralChanges(world_id_);
  CHECK_F(soft_body_flush_result.has_value(),
    "PhysicsModule failed to flush deferred soft-body structural changes.");
}

auto PhysicsModule::FindBinding(const scene::NodeHandle& node_handle)
  -> observer_ptr<const PhysicsBinding>
{
  const auto it = node_to_binding_.find(node_handle);
  return observer_ptr<const PhysicsBinding> {
    it != node_to_binding_.end() ? bindings_.FindExclusive(it->second)
                                 : nullptr,
  };
}

auto PhysicsModule::NoteMove(
  const scene::NodeHandle& node_handle, const NodeMove move) -> void
{
  if (const auto binding = FindBinding(node_handle); binding != nullptr) {
    switch (binding->body_type) {
    case body::BodyType::kDynamic:
      // It stays where it is, and so does all that hangs below it.
      nodes_to_put_back_.insert(node_handle);
      return;
    case body::BodyType::kStatic:
      teleported_nodes_.insert(node_handle);
      break;
    case body::BodyType::kKinematic:
      if (move == NodeMove::kTeleported) {
        teleported_nodes_.insert(node_handle);
      } else {
        (is_in_tick_ ? moved_in_tick_ : moved_in_frame_).insert(node_handle);
      }
      break;
    }
  }
  NoteMoveOfChildren(node_handle, move);
}

auto PhysicsModule::NoteMoveOfChildren(
  const scene::NodeHandle& node_handle, const NodeMove move) -> void
{
  const auto node = observed_scene_->TryGetNodeImpl(node_handle);
  if (node == nullptr) {
    return;
  }
  auto child_handle = node->AsGraphNode().GetFirstChild();
  while (child_handle.IsValid()) {
    const auto child = observed_scene_->TryGetNodeImpl(child_handle);
    const auto follows = !child->GetFlags().GetEffectiveValue(
      scene::SceneNodeFlags::kIgnoreParentTransform);
    if (follows) {
      NoteMove(child_handle, move);
    }
    child_handle = child->AsGraphNode().GetNextSibling();
  }
}

auto PhysicsModule::ResolvePlaceOfNode(scene::Scene& scene,
  const scene::NodeHandle& node_handle) -> std::optional<PlaceOfNode>
{
  const auto binding = FindBinding(node_handle);
  if (binding == nullptr) {
    diagnostics_.kinematic_push_skipped_untracked += 1;
    return std::nullopt;
  }

  const auto node = scene.GetNode(node_handle);
  if (!node.has_value() || !node->IsValid()) {
    diagnostics_.kinematic_push_skipped_missing_node += 1;
    return std::nullopt;
  }

  // The world transforms are those of the last update, and the node may have
  // been written since. The local transforms are always up to date, which is
  // also what the pull of dynamic bodies works with.
  const auto place = node->GetTransform().ComputeWorldPlace();
  if (!place) {
    diagnostics_.kinematic_push_skipped_missing_node += 1;
    return std::nullopt;
  }
  return PlaceOfNode {
    .body_id = binding->body_id,
    .position = place->Position(),
    .rotation = place->rotation,
  };
}

/*!
 The body gets the place that its node has now. So what was written before the
 teleport does not count any more, and what was written after it takes no way.

 A body that is there already is left alone. While a scene is built, all its
 nodes are reported, and nobody shall wake up because of it.
*/
auto PhysicsModule::PlaceTeleportedBodies(scene::Scene& scene) -> void
{
  auto& bodies = physics_system_->Bodies();
  for (const auto& node_handle : std::exchange(teleported_nodes_, {})) {
    moved_in_tick_.erase(node_handle);
    moved_in_frame_.erase(node_handle);
    const auto target = ResolvePlaceOfNode(scene, node_handle);
    if (!target.has_value()) {
      continue;
    }
    const auto is_moving = on_the_way_.erase(node_handle) != 0U;
    const auto position = bodies.GetBodyPosition(world_id_, target->body_id);
    const auto rotation = bodies.GetBodyRotation(world_id_, target->body_id);
    const auto is_there = !is_moving && position.has_value()
      && rotation.has_value()
      && IsSamePlace(*position, *rotation, target->position, target->rotation);
    if (is_there) {
      continue;
    }
    const auto result = bodies.TeleportBody(
      world_id_, target->body_id, target->position, target->rotation);
    CHECK_F(result.has_value(),
      "PhysicsModule failed to put a body at its node: {}.",
      to_string(result.error()));
  }
}

auto PhysicsModule::KeepPlacesOfDynamicBodies(scene::Scene& scene) -> void
{
  const auto& bodies = physics_system_->Bodies();
  for (const auto& node_handle : std::exchange(nodes_to_put_back_, {})) {
    const auto binding = FindBinding(node_handle);
    if (binding == nullptr) {
      continue;
    }
    const auto position = bodies.GetBodyPosition(world_id_, binding->body_id);
    const auto rotation = bodies.GetBodyRotation(world_id_, binding->body_id);
    if (position.has_value() && rotation.has_value()) {
      static_cast<void>(scene.PutInWorld(
        node_handle, *position, *rotation, observer_ptr { this }));
    }
  }
}

auto PhysicsModule::SendToNodes(scene::Scene& scene, const NodeSet& nodes,
  const float fixed_delta_seconds, const std::uint32_t steps) -> void
{
  std::vector<BodyId> body_ids {};
  std::vector<Vec3> positions {};
  std::vector<Quat> rotations {};
  for (const auto& node_handle : nodes) {
    diagnostics_.kinematic_push_attempts += 1;
    const auto target = ResolvePlaceOfNode(scene, node_handle);
    if (!target.has_value()) {
      continue;
    }
    body_ids.push_back(target->body_id);
    positions.push_back(target->position);
    rotations.push_back(target->rotation);
  }
  if (body_ids.empty()) {
    return;
  }

  const auto result
    = physics_system_->Bodies().MoveKinematicBatch(world_id_, body_ids,
      positions, rotations, fixed_delta_seconds * static_cast<float>(steps));
  CHECK_F(result.has_value(),
    "PhysicsModule failed to batch-push kinematic body poses to physics.");
  CHECK_EQ_F(result.value(), body_ids.size(),
    "PhysicsModule batch kinematic push count mismatch.");
  diagnostics_.kinematic_push_success += result.value();
}

auto PhysicsModule::PushKinematicPoses(scene::Scene& scene,
  const float fixed_delta_seconds, const std::uint32_t steps_left) -> void
{
  const auto in_tick = std::exchange(moved_in_tick_, {});
  auto in_frame = std::exchange(moved_in_frame_, {});
  std::erase_if(in_frame, [&](const scene::NodeHandle& node) -> bool {
    return in_tick.contains(node);
  });

  // A body that is at its node already gets no speed from this, and stops.
  auto arrived = NodeSet {};
  std::erase_if(on_the_way_, [&](auto& way) -> bool {
    auto& [node, steps] = way;
    if (in_tick.contains(node) || in_frame.contains(node)) {
      return true;
    }
    steps -= 1U;
    if (steps == 0U) {
      arrived.insert(node);
    }
    return steps == 0U;
  });

  SendToNodes(scene, arrived, fixed_delta_seconds, 1U);
  SendToNodes(scene, in_tick, fixed_delta_seconds, 1U);
  SendToNodes(scene, in_frame, fixed_delta_seconds, steps_left);
  for (const auto& node : in_tick) {
    on_the_way_.insert_or_assign(node, 1U);
  }
  for (const auto& node : in_frame) {
    on_the_way_.insert_or_assign(node, steps_left);
  }
}

auto PhysicsModule::OnFixedSimulation(
  observer_ptr<engine::FrameContext> /*context*/) -> co::Co<>
{
  is_in_tick_ = true;
  co_return;
}

auto PhysicsModule::OnPhysicsStep(
  const observer_ptr<engine::FrameContext> context) -> co::Co<>
{
  DCHECK_NOTNULL_F(context.get());
  DCHECK_EQ_F(context->GetCurrentPhase(), core::PhaseId::kPhysicsStep,
    "PhysicsModule::OnPhysicsStep must run only during kPhysicsStep.");
  CHECK_NOTNULL_F(physics_system_.get());
  CHECK_F(
    world_id_ != kInvalidWorldId, "PhysicsModule world id must be valid.");

  const auto fixed_delta_seconds = FixedDeltaSeconds(context);
  if (fixed_delta_seconds <= 0.0F) {
    co_return;
  }

  const auto steps = context->GetModuleTimingData().fixed_steps_this_frame;
  const auto steps_left
    = steps > steps_taken_this_frame_ ? steps - steps_taken_this_frame_ : 1U;
  steps_taken_this_frame_ += 1U;

  FlushStructuralChanges();
  const auto scene = context->GetScene();
  if (scene != nullptr) {
    PlaceTeleportedBodies(*scene);
    PushKinematicPoses(*scene, fixed_delta_seconds, steps_left);
  }

  const auto step_result = physics_system_->Worlds().Step(
    world_id_, fixed_delta_seconds, 1, fixed_delta_seconds);
  CHECK_F(
    step_result.has_value(), "PhysicsModule failed to step the physics world.");

  if (scene != nullptr) {
    KeepPlacesOfDynamicBodies(*scene);
    PullRigidBodies(*scene);
    PullSoftBodies(*scene);
  }
  is_in_tick_ = false;
  DrainPhysicsEvents();
  characters_at_their_start_.clear();

  co_return;
}

auto PhysicsModule::PullRigidBodies(scene::Scene& scene) -> void
{
  if (body_to_binding_.empty()) {
    return;
  }

  auto& world_api = physics_system_->Worlds();
  // A character has a body too, which is always awake.
  std::vector<system::ActiveBodyTransform> active_transforms(
    body_to_binding_.size() + character_to_binding_.size());

  const auto result
    = world_api.GetActiveBodyTransforms(world_id_, active_transforms);
  if (!result.has_value()) {
    return;
  }

  const auto count = std::min(result.value(), active_transforms.size());
  for (size_t index = 0; index < count; ++index) {
    diagnostics_.scene_pull_attempts += 1;

    const auto& transform = active_transforms[index];
    const auto it = body_to_binding_.find(transform.body_id);
    const auto* const binding = it != body_to_binding_.end()
      ? bindings_.FindExclusive(it->second)
      : nullptr;
    if (binding == nullptr) {
      diagnostics_.scene_pull_skipped_unmapped += 1;
      continue;
    }
    if (binding->body_type != body::BodyType::kDynamic) {
      diagnostics_.scene_pull_skipped_non_dynamic += 1;
      continue;
    }
    if (!scene.PutInWorld(binding->node_handle, transform.position,
          transform.rotation, observer_ptr { this })) {
      diagnostics_.scene_pull_skipped_missing_node += 1;
      continue;
    }
    diagnostics_.scene_pull_success += 1;
    // What hangs below it goes along, and arrives with the next step.
    NoteMoveOfChildren(binding->node_handle, NodeMove::kMoved);
  }
}

auto PhysicsModule::PullSoftBodies(scene::Scene& scene) -> void
{
  const auto is_unknown_aggregate = [](const PhysicsError error) -> bool {
    return error == PhysicsError::kInvalidArgument;
  };
  for (const auto& [aggregate_id, binding_handle] : aggregate_to_binding_) {
    const auto* binding = aggregate_bindings_.FindExclusive(binding_handle);
    if (binding == nullptr) {
      continue;
    }
    if (binding->authority != aggregate::AggregateAuthority::kSimulation) {
      continue;
    }

    const auto soft_state_result
      = physics_system_->SoftBodies().GetState(world_id_, aggregate_id);
    if (!soft_state_result.has_value()) {
      if (!is_unknown_aggregate(soft_state_result.error())) {
        LOG_F(ERROR,
          "PhysicsModule: soft-body state pull failed "
          "(aggregate_id={} error={}).",
          aggregate_id.get(), to_string(soft_state_result.error()));
      }
      continue;
    }

    auto node = scene.GetNode(binding->node_handle);
    if (!node.has_value() || !node->IsValid()) {
      diagnostics_.scene_pull_skipped_missing_node += 1;
      continue;
    }

    // It gives no rotation, so the node keeps the one that it has.
    auto node_transform = node->GetTransform();
    const auto place = node_transform.ComputeLocalPlace(
      soft_state_result.value().center_of_mass,
      Quat { 1.0F, 0.0F, 0.0F, 0.0F });
    if (!place || !node_transform.SetLocalPosition(place->position)) {
      diagnostics_.scene_pull_skipped_missing_node += 1;
      continue;
    }

    if (soft_body_sync_logged_.insert(aggregate_id).second) {
      LOG_F(INFO,
        "PhysicsModule: synchronized soft-body aggregate to scene node "
        "(aggregate_id={} center=[{:.3f}, {:.3f}, {:.3f}] sleeping={}).",
        aggregate_id.get(), soft_state_result.value().center_of_mass.x,
        soft_state_result.value().center_of_mass.y,
        soft_state_result.value().center_of_mass.z,
        soft_state_result.value().sleeping);
    }

    const auto [initial_it, inserted]
      = soft_body_initial_center_of_mass_.try_emplace(
        aggregate_id, soft_state_result.value().center_of_mass);
    if (!inserted
      && !soft_body_motion_confirmed_logged_.contains(aggregate_id)) {
      const auto displacement = glm::length(
        soft_state_result.value().center_of_mass - initial_it->second);
      if (displacement > 0.05F) {
        soft_body_motion_confirmed_logged_.insert(aggregate_id);
        LOG_F(INFO,
          "PhysicsModule: soft-body motion confirmed "
          "(aggregate_id={} displacement={:.4f} center=[{:.3f}, {:.3f}, "
          "{:.3f}] "
          "sleeping={}).",
          aggregate_id.get(), displacement,
          soft_state_result.value().center_of_mass.x,
          soft_state_result.value().center_of_mass.y,
          soft_state_result.value().center_of_mass.z,
          soft_state_result.value().sleeping);
      }
    }
  }
}

auto PhysicsModule::IsWriteToCharacter(
  const scene::NodeHandle& node_handle) const noexcept -> bool
{
  const auto is_write = node_to_character_binding_.contains(node_handle)
    && !characters_at_their_start_.contains(node_handle);
  DCHECK_F(!is_write,
    "Character authority contract violated: scene transform writes on "
    "character-managed nodes are not allowed. Use "
    "ScenePhysics::MoveCharacter.");
  return is_write;
}

auto PhysicsModule::OnTransformChanged(
  const scene::NodeHandle& node_handle) noexcept -> void
{
  if (!IsWriteToCharacter(node_handle)) {
    NoteMove(node_handle, NodeMove::kMoved);
  }
}

auto PhysicsModule::OnTeleported(const scene::NodeHandle& node_handle) noexcept
  -> void
{
  if (!IsWriteToCharacter(node_handle)) {
    NoteMove(node_handle, NodeMove::kTeleported);
  }
}

auto PhysicsModule::OnParentChanged(
  const scene::NodeHandle& node_handle) noexcept -> void
{
  // A character keeps its place in the simulation: nobody has written its node.
  NoteMove(node_handle, NodeMove::kMoved);
}

auto PhysicsModule::OnNodeDestroyed(
  const scene::NodeHandle& node_handle) noexcept -> void
{
  DCHECK_NOTNULL_F(physics_system_.get());
  DCHECK_F(
    world_id_ != kInvalidWorldId, "PhysicsModule world id must be valid.");

  moved_in_tick_.erase(node_handle);
  moved_in_frame_.erase(node_handle);
  teleported_nodes_.erase(node_handle);
  on_the_way_.erase(node_handle);
  nodes_to_put_back_.erase(node_handle);
  characters_at_their_start_.erase(node_handle);

  const auto aggregate_it = node_to_aggregate_binding_.find(node_handle);
  if (aggregate_it != node_to_aggregate_binding_.end()) {
    const auto* aggregate_binding
      = aggregate_bindings_.FindExclusive(aggregate_it->second);
    if (aggregate_binding != nullptr) {
      const auto aggregate_result = DestroyAggregateByDomain(
        aggregate_binding->aggregate_id, aggregate_binding->authority);
      CHECK_F(aggregate_result.has_value(),
        "PhysicsModule failed to destroy tracked aggregate on node "
        "destruction.");
      (void)RemoveAggregateBinding(aggregate_it->second);
    }
  }

  const auto character_it = node_to_character_binding_.find(node_handle);
  if (character_it != node_to_character_binding_.end()) {
    const auto* character_binding
      = character_bindings_.FindExclusive(character_it->second);
    if (character_binding != nullptr) {
      const auto character_id = character_binding->character_id;
      const auto character_result
        = physics_system_->Characters().DestroyCharacter(
          world_id_, character_id);
      CHECK_F(character_result.has_value(),
        "PhysicsModule failed to destroy tracked character on node "
        "destruction.");
      (void)RemoveCharacterBinding(character_it->second);
    }
  }

  const auto it = node_to_binding_.find(node_handle);
  if (it != node_to_binding_.end()) {
    const auto* binding = bindings_.FindExclusive(it->second);
    if (binding != nullptr) {
      const auto body_id = binding->body_id;
      const auto result
        = physics_system_->Bodies().DestroyBody(world_id_, body_id);
      CHECK_F(result.has_value(),
        "PhysicsModule failed to destroy tracked body on node destruction.");
      (void)RemoveBinding(it->second);
    }
  }
}

auto PhysicsModule::StartScenePhysics(scene::Scene& scene,
  const std::span<const scene::SceneNode> nodes,
  const CookedScenePhysics& physics) -> Result<void, ScenePhysicsFailure>
{
  ReleaseScene();
  ObserveScene(scene);
  auto created
    = internal::CreateScenePhysics(observer_ptr { this }, nodes, physics);
  if (created.has_error()) {
    ReleaseScene();
    return created;
  }
  // The scene still has to report the places that its nodes got while it was
  // built. The characters started there, so nobody has moved them since.
  characters_at_their_start_.insert_range(
    node_to_character_binding_ | std::views::keys);
  const auto& asset = physics.Asset();
  LOG_F(INFO,
    "Physics of scene '{}' started: {} bodies, {} characters, {} soft bodies, "
    "{} joints, {} vehicles, {} groups",
    scene.GetName(), body_to_binding_.size(), character_to_binding_.size(),
    asset.GetBindings<data::pak::physics::SoftBodyBindingRecord>().size(),
    asset.GetBindings<data::pak::physics::JointBindingRecord>().size(),
    asset.GetBindings<data::pak::physics::VehicleBindingRecord>().size(),
    asset.GetBindings<data::pak::physics::AggregateBindingRecord>().size());
  return created;
}

auto PhysicsModule::ObserveScene(scene::Scene& scene) -> void
{
  observed_scene_ = observer_ptr { &scene };
  observed_scene_owner_ = scene.weak_from_this();
  [[maybe_unused]] const auto registered
    = scene.RegisterObserver(observer_ptr<scene::ISceneObserver> { this },
      scene::SceneMutationMask::kTransformChanged
        | scene::SceneMutationMask::kTeleported
        | scene::SceneMutationMask::kParentChanged
        | scene::SceneMutationMask::kNodeDestroyed);
  DCHECK_F(registered,
    "PhysicsModule failed to register scene observer for mutations.");
}

auto PhysicsModule::ReleaseScene() -> void
{
  UnregisterObservedSceneObserver();

  // Vehicles, soft bodies and groups refer to bodies, so they go first. A joint
  // goes with its bodies.
  DestroyAllTrackedAggregates();
  DestroyAllTrackedCharacters();
  DestroyAllTrackedBodies();

  moved_in_tick_.clear();
  moved_in_frame_.clear();
  teleported_nodes_.clear();
  on_the_way_.clear();
  nodes_to_put_back_.clear();
  characters_at_their_start_.clear();
  soft_body_sync_logged_.clear();
  soft_body_initial_center_of_mass_.clear();
  soft_body_motion_confirmed_logged_.clear();

  // Nobody asks for the contacts of a scene that is gone.
  static_cast<void>(TakePendingEvents());
  scene_events_.clear();
}

auto PhysicsModule::UnregisterObservedSceneObserver() -> void
{
  if (const auto observed_owner = observed_scene_owner_.lock();
    observed_owner) {
    observed_owner->UnregisterObserver(
      observer_ptr<scene::ISceneObserver> { this });
  }
  observed_scene_ = nullptr;
  observed_scene_owner_.reset();
}

auto PhysicsModule::RemoveBinding(const ResourceHandle binding_handle) -> bool
{
  const auto* binding = bindings_.FindExclusive(binding_handle);
  if (binding == nullptr) {
    return false;
  }

  body_to_binding_.erase(binding->body_id);
  node_to_binding_.erase(binding->node_handle);
  return bindings_.Erase(binding_handle);
}

auto PhysicsModule::RemoveCharacterBinding(const ResourceHandle binding_handle)
  -> bool
{
  const auto* binding = character_bindings_.FindExclusive(binding_handle);
  if (binding == nullptr) {
    return false;
  }

  character_to_binding_.erase(binding->character_id);
  node_to_character_binding_.erase(binding->node_handle);
  return character_bindings_.Erase(binding_handle);
}

auto PhysicsModule::RemoveAggregateBinding(const ResourceHandle binding_handle)
  -> bool
{
  const auto* binding = aggregate_bindings_.FindExclusive(binding_handle);
  if (binding == nullptr) {
    return false;
  }

  aggregate_to_binding_.erase(binding->aggregate_id);
  soft_body_sync_logged_.erase(binding->aggregate_id);
  soft_body_initial_center_of_mass_.erase(binding->aggregate_id);
  soft_body_motion_confirmed_logged_.erase(binding->aggregate_id);
  node_to_aggregate_binding_.erase(binding->node_handle);
  return aggregate_bindings_.Erase(binding_handle);
}

auto PhysicsModule::DestroyAllTrackedBodies() -> void
{
  CHECK_NOTNULL_F(physics_system_.get());
  CHECK_F(world_id_ != kInvalidWorldId,
    "PhysicsModule world id must be valid while destroying tracked bodies.");

  auto& body_api = physics_system_->Bodies();
  for (const auto& [body_id, binding_handle] : body_to_binding_) {
    (void)binding_handle;
    const auto result = body_api.DestroyBody(world_id_, body_id);
    CHECK_F(result.has_value(),
      "PhysicsModule failed to destroy tracked body during shutdown.");
  }

  body_to_binding_.clear();
  node_to_binding_.clear();
  bindings_.Clear();
}

auto PhysicsModule::DestroyAllTrackedCharacters() -> void
{
  CHECK_NOTNULL_F(physics_system_.get());
  CHECK_F(world_id_ != kInvalidWorldId,
    "PhysicsModule world id must be valid while destroying tracked "
    "characters.");

  auto& character_api = physics_system_->Characters();
  for (const auto& [character_id, binding_handle] : character_to_binding_) {
    (void)binding_handle;
    const auto result = character_api.DestroyCharacter(world_id_, character_id);
    CHECK_F(result.has_value(),
      "PhysicsModule failed to destroy tracked character during shutdown.");
  }

  character_to_binding_.clear();
  node_to_character_binding_.clear();
  character_bindings_.Clear();
}

auto PhysicsModule::DestroyAggregateByDomain(const AggregateId aggregate_id,
  const aggregate::AggregateAuthority authority) -> PhysicsResult<void>
{
  CHECK_NOTNULL_F(physics_system_.get());
  CHECK_F(world_id_ != kInvalidWorldId,
    "PhysicsModule world id must be valid while destroying tracked "
    "aggregates.");

  const auto is_unknown = [](const PhysicsError error) -> bool {
    return error == PhysicsError::kInvalidArgument;
  };

  if (authority == aggregate::AggregateAuthority::kCommand) {
    const auto vehicle_result
      = physics_system_->Vehicles().DestroyVehicle(world_id_, aggregate_id);
    if (vehicle_result.has_value()) {
      return PhysicsResult<void>::Ok();
    }
    if (!is_unknown(vehicle_result.error())) {
      return Err(vehicle_result.error());
    }
  }

  const auto articulation_result
    = physics_system_->Articulations().DestroyArticulation(
      world_id_, aggregate_id);
  if (articulation_result.has_value()) {
    return PhysicsResult<void>::Ok();
  }
  if (!is_unknown(articulation_result.error())) {
    return Err(articulation_result.error());
  }

  const auto soft_body_result
    = physics_system_->SoftBodies().DestroySoftBody(world_id_, aggregate_id);
  if (soft_body_result.has_value()) {
    return PhysicsResult<void>::Ok();
  }
  if (!is_unknown(soft_body_result.error())) {
    return Err(soft_body_result.error());
  }

  return physics_system_->Aggregates().DestroyAggregate(
    world_id_, aggregate_id);
}

auto PhysicsModule::DestroyAllTrackedAggregates() -> void
{
  for (const auto& [aggregate_id, binding_handle] : aggregate_to_binding_) {
    (void)aggregate_id;
    const auto* binding = aggregate_bindings_.FindExclusive(binding_handle);
    if (binding == nullptr) {
      continue;
    }
    const auto result
      = DestroyAggregateByDomain(binding->aggregate_id, binding->authority);
    CHECK_F(result.has_value(),
      "PhysicsModule failed to destroy tracked aggregate during shutdown.");
  }

  aggregate_to_binding_.clear();
  node_to_aggregate_binding_.clear();
  aggregate_bindings_.Clear();
}

auto PhysicsModule::DestroyVehicle(
  const WorldId world_id, const AggregateId vehicle_id) -> PhysicsResult<void>
{
  auto destroyed = Vehicles().DestroyVehicle(world_id, vehicle_id);
  if (destroyed.has_value()) {
    ForgetAggregate(vehicle_id);
  }
  return destroyed;
}

auto PhysicsModule::DestroySoftBody(
  const WorldId world_id, const AggregateId soft_body_id) -> PhysicsResult<void>
{
  auto destroyed = SoftBodies().DestroySoftBody(world_id, soft_body_id);
  if (destroyed.has_value()) {
    ForgetAggregate(soft_body_id);
  }
  return destroyed;
}

auto PhysicsModule::ForgetAggregate(const AggregateId aggregate_id) -> void
{
  if (const auto found = aggregate_to_binding_.find(aggregate_id);
    found != aggregate_to_binding_.end()) {
    static_cast<void>(RemoveAggregateBinding(found->second));
  }
}

auto PhysicsModule::TakePendingEvents() -> std::vector<events::PhysicsEvent>
{
  CHECK_NOTNULL_F(physics_system_.get());
  CHECK_F(
    world_id_ != kInvalidWorldId, "PhysicsModule world id must be valid.");

  auto& event_api = physics_system_->Events();
  auto taken = std::vector<events::PhysicsEvent>(
    event_api.GetPendingEventCount(world_id_).value_or(std::size_t { 0U }));
  if (!taken.empty()) {
    taken.resize(
      event_api.DrainEvents(world_id_, taken).value_or(std::size_t { 0U }));
  }
  return taken;
}

auto PhysicsModule::DrainPhysicsEvents() -> void
{
  const auto raw_events = TakePendingEvents();
  if (raw_events.empty()) {
    return;
  }
  diagnostics_.event_drain_calls += 1;
  diagnostics_.event_drain_count += raw_events.size();
  scene_events_.reserve(scene_events_.size() + raw_events.size());
  const auto resolve_scene_node_for_event
    = [this](const BodyId body_id,
        const uint64_t user_data) -> std::optional<scene::NodeHandle> {
    if (const auto body_node = GetNodeForBodyId(body_id);
      body_node.has_value()) {
      return body_node;
    }
    if (user_data == 0U
      || user_data
        > static_cast<uint64_t>(std::numeric_limits<uint32_t>::max())) {
      return std::nullopt;
    }
    return GetNodeForAggregateId(
      AggregateId { static_cast<uint32_t>(user_data) });
  };
  for (const auto& raw_event : raw_events) {
    if (raw_event.type == events::PhysicsEventType::kTriggerBegin) {
      LOG_F(INFO,
        "PhysicsModule: trigger activated (body_a={} body_b={} user_data_a={} "
        "user_data_b={}).",
        raw_event.body_a.get(), raw_event.body_b.get(), raw_event.user_data_a,
        raw_event.user_data_b);
    } else if (raw_event.type == events::PhysicsEventType::kTriggerEnd) {
      LOG_F(INFO,
        "PhysicsModule: trigger deactivated (body_a={} body_b={} "
        "user_data_a={} user_data_b={}).",
        raw_event.body_a.get(), raw_event.body_b.get(), raw_event.user_data_a,
        raw_event.user_data_b);
    }
    scene_events_.push_back(ScenePhysicsEvent {
      .type = raw_event.type,
      .node_a
      = resolve_scene_node_for_event(raw_event.body_a, raw_event.user_data_a),
      .node_b
      = resolve_scene_node_for_event(raw_event.body_b, raw_event.user_data_b),
      .raw_event = raw_event,
    });
  }
}

} // namespace oxygen::physics
