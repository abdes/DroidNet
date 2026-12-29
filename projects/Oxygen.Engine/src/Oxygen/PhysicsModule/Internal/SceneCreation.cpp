//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <glm/geometric.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PhysicsSceneAsset.h>
#include <Oxygen/Physics/Aggregate/AggregateAuthority.h>
#include <Oxygen/Physics/Body/BodyDesc.h>
#include <Oxygen/Physics/Character/CharacterController.h>
#include <Oxygen/Physics/CollisionLayers.h>
#include <Oxygen/Physics/Handles.h>
#include <Oxygen/Physics/InvalidSetting.h>
#include <Oxygen/Physics/Joint/JointDesc.h>
#include <Oxygen/Physics/PhysicsError.h>
#include <Oxygen/Physics/Shape.h>
#include <Oxygen/Physics/Shape/PlacedShape.h>
#include <Oxygen/Physics/SoftBody/SoftBodyDesc.h>
#include <Oxygen/Physics/System/IAggregateApi.h>
#include <Oxygen/Physics/System/IJointApi.h>
#include <Oxygen/Physics/System/ISoftBodyApi.h>
#include <Oxygen/Physics/System/IVehicleApi.h>
#include <Oxygen/Physics/Vehicle/VehicleDesc.h>
#include <Oxygen/PhysicsModule/CookedScenePhysics.h>
#include <Oxygen/PhysicsModule/Internal/SceneCreation.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/PhysicsModule/ScenePhysics.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/WorldPlace.h>

namespace oxygen::physics::internal {

namespace {

  namespace pak = data::pak::physics;
  using Backend = pak::PhysicsBackend;
  using Outcome = Result<void, ScenePhysicsFailure>;
  using NodeIndex = std::uint32_t;

  //! The mass in kg of a dynamic body whose author and material state none.
  constexpr float kDefaultMassKg = 1.0F;
  constexpr float kSmallestMassKg = 0.001F;
  //! Wheels that are nearer to each other, or to their chassis, are at the same
  //! place, in meters.
  constexpr float kSamePlace = 0.001F;

  //! A binding, as a message names it.
  struct Binding final {
    std::string_view kind;
    NodeIndex node { 0U };
  };

  auto Refused(const Binding& binding, const std::string_view reason)
    -> ErrValue<ScenePhysicsFailure>
  {
    return Err(ScenePhysicsFailure {
      .error = ScenePhysicsError::kRefused,
      .message
      = fmt::format("the {} of node {} {}", binding.kind, binding.node, reason),
    });
  }

  auto Refused(const Binding& binding, const PhysicsError error)
    -> ErrValue<ScenePhysicsFailure>
  {
    return Refused(binding,
      fmt::format("is refused by the simulation: {}", to_string(error)));
  }

  //! Where a node is, with all that was written since the last update.
  auto WorldPlaceOf(const scene::SceneNode& node) -> scene::WorldPlace
  {
    return node.GetTransform().ComputeWorldPlace().value_or(
      scene::WorldPlace {});
  }

  //! Refuses `settings` when the simulation would, and names the reason.
  template <typename Settings>
  auto CheckSettings(const Binding& binding, const Settings& settings)
    -> Outcome
  {
    if (const auto name = FindInvalidSetting(settings); name.has_value()) {
      return Refused(binding,
        fmt::format(
          "has a value for {} that the simulation cannot take", *name));
    }
    return {};
  }

  auto JointFormatOf(const Backend backend) -> pak::PhysicsResourceFormat
  {
    return backend == Backend::kPhysX
      ? pak::PhysicsResourceFormat::kPhysXConstraintBinary
      : pak::PhysicsResourceFormat::kJoltConstraintBinary;
  }

  auto VehicleFormatOf(const Backend backend) -> pak::PhysicsResourceFormat
  {
    return backend == Backend::kPhysX
      ? pak::PhysicsResourceFormat::kPhysXVehicleSettingsBinary
      : pak::PhysicsResourceFormat::kJoltVehicleConstraintBinary;
  }

  auto SoftBodyFormatOf(const Backend backend) -> pak::PhysicsResourceFormat
  {
    return backend == Backend::kPhysX
      ? pak::PhysicsResourceFormat::kPhysXSoftBodySettingsBinary
      : pak::PhysicsResourceFormat::kJoltSoftBodySharedSettingsBinary;
  }

  auto ToBodyType(const pak::PhysicsBodyType type)
    -> std::optional<body::BodyType>
  {
    switch (type) {
    case pak::PhysicsBodyType::kStatic:
      return body::BodyType::kStatic;
    case pak::PhysicsBodyType::kDynamic:
      return body::BodyType::kDynamic;
    case pak::PhysicsBodyType::kKinematic:
      return body::BodyType::kKinematic;
    default:
      return std::nullopt;
    }
  }

  auto ToTetherMode(const pak::SoftBodyTetherMode mode)
    -> std::optional<softbody::SoftBodyTetherMode>
  {
    switch (mode) {
    case pak::SoftBodyTetherMode::kNone:
      return softbody::SoftBodyTetherMode::kNone;
    case pak::SoftBodyTetherMode::kEuclidean:
      return softbody::SoftBodyTetherMode::kEuclidean;
    case pak::SoftBodyTetherMode::kGeodesic:
      return softbody::SoftBodyTetherMode::kGeodesic;
    default:
      return std::nullopt;
    }
  }

  auto ToControllerType(const pak::VehicleControllerType type)
    -> std::optional<vehicle::VehicleControllerType>
  {
    switch (type) {
    case pak::VehicleControllerType::kWheeled:
      return vehicle::VehicleControllerType::kWheeled;
    case pak::VehicleControllerType::kTracked:
      return vehicle::VehicleControllerType::kTracked;
    default:
      return std::nullopt;
    }
  }

  auto ToWheelSide(const pak::VehicleWheelSide side)
    -> std::optional<vehicle::VehicleWheelSide>
  {
    switch (side) {
    case pak::VehicleWheelSide::kLeft:
      return vehicle::VehicleWheelSide::kLeft;
    case pak::VehicleWheelSide::kRight:
      return vehicle::VehicleWheelSide::kRight;
    default:
      return std::nullopt;
    }
  }

  auto ToAuthority(const pak::AggregateAuthority authority)
    -> std::optional<aggregate::AggregateAuthority>
  {
    switch (authority) {
    case pak::AggregateAuthority::kSimulation:
      return aggregate::AggregateAuthority::kSimulation;
    case pak::AggregateAuthority::kCommand:
      return aggregate::AggregateAuthority::kCommand;
    default:
      return std::nullopt;
    }
  }

  //! Gives a body the form of a cooked shape, and its surface.
  auto UseShape(
    body::BodySettings& body, const CookedScenePhysics::Shape& shape) -> void
  {
    body.shape = shape.desc.geometry;
    body.shape_local_position = shape.desc.local_position;
    body.shape_local_rotation = shape.desc.local_rotation;
    body.shape_local_scale = shape.desc.local_scale;
    if (shape.material.has_value()) {
      body.friction = std::max({
        0.0F,
        shape.material->static_friction,
        shape.material->dynamic_friction,
      });
      body.restitution = std::max(0.0F, shape.material->restitution);
    }
  }

  auto MassOf(const pak::RigidBodyBindingRecord& body,
    const CookedScenePhysics::Shape& shape) -> float
  {
    if (body.mass > 0.0F) {
      return body.mass;
    }
    return shape.material.has_value()
      ? std::max(kSmallestMassKg, shape.material->density)
      : kDefaultMassKg;
  }

  auto Place(const CookedScenePhysics::Shape& shape) -> PlacedShape
  {
    return {
      .geometry = shape.desc.geometry,
      .position = shape.desc.local_position,
      .rotation = shape.desc.local_rotation,
      .scale = shape.desc.local_scale,
    };
  }

  auto IsBelow(scene::SceneNode node, const scene::NodeHandle& root) -> bool
  {
    for (auto parent = node.GetParent(); parent.has_value();
      parent = parent->GetParent()) {
      if (parent->GetHandle() == root) {
        return true;
      }
    }
    return false;
  }

  //! Creates the physics of one scene, one kind of binding after the other.
  class SceneCreator final {
  public:
    SceneCreator(const observer_ptr<PhysicsModule> module,
      const std::span<const scene::SceneNode> nodes,
      const CookedScenePhysics& physics)
      : module_(module)
      , nodes_(nodes)
      , physics_(&physics)
    {
    }

    //! A later kind refers to an earlier one, so the order is fixed.
    auto Run() -> Outcome
    {
      if (nodes_.size() != Asset().GetTargetNodeCount()) {
        return Err(ScenePhysicsFailure {
          .error = ScenePhysicsError::kOtherScene,
          .message = fmt::format("the physics is for {} nodes, and the scene "
                                 "has {}",
            Asset().GetTargetNodeCount(), nodes_.size()),
        });
      }
      CHECK_RESULT(CreateEach(&SceneCreator::CreateRigidBody));
      CHECK_RESULT(CreateEach(&SceneCreator::CreateCollider));
      CHECK_RESULT(CreateEach(&SceneCreator::CreateCharacter));
      CHECK_RESULT(CreateEach(&SceneCreator::CreateSoftBody));
      CHECK_RESULT(CreateEach(&SceneCreator::CreateJoint));
      CHECK_RESULT(CreateEach(&SceneCreator::CreateVehicle));
      CHECK_RESULT(CreateEach(&SceneCreator::CreateAggregate));
      return {};
    }

  private:
    template <typename Record>
    auto CreateEach(auto (SceneCreator::*create)(const Record&)->Outcome)
      -> Outcome
    {
      for (const auto& record : Asset().GetBindings<Record>()) {
        CHECK_RESULT((this->*create)(record));
      }
      return {};
    }

    auto CreateRigidBody(const pak::RigidBodyBindingRecord& record) -> Outcome
    {
      const auto binding
        = Binding { .kind = "rigid body", .node = record.node_index };
      CHECK_RESULT(RequireNoBody(binding));
      const auto type = ToBodyType(record.body_type);
      if (!type.has_value()) {
        return Refused(binding, "has an unknown type");
      }
      const auto shape = physics_->FindShape(record.shape_asset_key);
      if (shape == nullptr) {
        return Refused(binding, "has no shape");
      }
      if (*type == body::BodyType::kDynamic
        && MustBeStatic(shape->desc.geometry)) {
        return Refused(
          binding, "has a surface as its shape, and so it cannot be dynamic");
      }

      auto desc = body::BodySettings {};
      desc.type = *type;
      desc.flags = body::BodyFlags::kNone;
      desc.gravity_factor = std::max(0.0F, record.gravity_factor);
      if (desc.gravity_factor > 0.0F) {
        desc.flags |= body::BodyFlags::kEnableGravity;
      }
      if (record.motion_quality == pak::PhysicsMotionQuality::kLinearCast) {
        // The parts of a vehicle never use it:
        // design/physics/physics-authoring.
        if (IsPartOfVehicle(record.node_index)) {
          LOG_F(WARNING,
            "The path of the body of node {} is not tested, because it belongs "
            "to a vehicle",
            record.node_index);
        } else {
          desc.flags |= body::BodyFlags::kEnableContinuousCollisionDetection;
        }
      }
      if (record.is_sensor != 0U || shape->desc.is_sensor) {
        desc.flags |= body::BodyFlags::kIsTrigger;
      }
      desc.mass_kg = MassOf(record, *shape);
      desc.linear_damping = std::max(0.0F, record.linear_damping);
      desc.angular_damping = std::max(0.0F, record.angular_damping);
      desc.collision_layer = CollisionLayer { record.collision_layer };
      desc.collision_mask = CollisionMask { record.collision_mask };
      UseShape(desc, *shape);
      return AttachBody(binding, desc);
    }

    //! A collider notices what enters it, and stops nothing.
    auto CreateCollider(const pak::ColliderBindingRecord& record) -> Outcome
    {
      const auto binding
        = Binding { .kind = "collider", .node = record.node_index };
      CHECK_RESULT(RequireNoBody(binding));
      const auto shape = physics_->FindShape(record.shape_asset_key);
      if (shape == nullptr) {
        return Refused(binding, "has no shape");
      }
      auto desc = body::BodySettings {};
      desc.type = body::BodyType::kStatic;
      desc.flags = body::BodyFlags::kIsTrigger;
      desc.gravity_factor = 0.0F;
      desc.linear_damping = 0.0F;
      desc.angular_damping = 0.0F;
      desc.collision_layer = CollisionLayer { record.collision_layer };
      desc.collision_mask = CollisionMask { record.collision_mask };
      UseShape(desc, *shape);
      return AttachBody(binding, desc);
    }

    auto CreateCharacter(const pak::CharacterBindingRecord& record) -> Outcome
    {
      const auto binding
        = Binding { .kind = "character", .node = record.node_index };
      CHECK_RESULT(RequireNoBody(binding));
      const auto shape = physics_->FindShape(record.shape_asset_key);
      if (shape == nullptr) {
        return Refused(binding, "has no shape");
      }

      auto desc = character::CharacterSettings {};
      desc.shape = Place(*shape);
      if (!record.inner_shape_asset_key.IsNil()) {
        const auto inner = physics_->FindShape(record.inner_shape_asset_key);
        if (inner == nullptr) {
          return Refused(binding, "has no inner shape");
        }
        desc.inner_shape = Place(*inner);
      }
      desc.mass_kg = record.mass;
      desc.max_slope_angle_radians = record.max_slope_angle;
      desc.step_height = record.step_height;
      desc.step_down_distance = record.step_down_distance;
      desc.max_strength = record.max_strength;
      desc.collision_layer = CollisionLayer { record.collision_layer };
      desc.collision_mask = CollisionMask { record.collision_mask };
      // Zero leaves the value to the simulation.
      if (record.skin_width != 0.0F) {
        desc.character_padding = record.skin_width;
      }
      if (record.predictive_contact_distance != 0.0F) {
        desc.predictive_contact_distance = record.predictive_contact_distance;
      }
      if (Asset().GetBackend() == Backend::kJolt) {
        const auto& jolt = record.backend_scalars.jolt;
        if (jolt.penetration_recovery_speed != 0.0F) {
          desc.penetration_recovery_speed = jolt.penetration_recovery_speed;
        }
        desc.jolt.max_num_hits = jolt.max_num_hits;
        desc.jolt.hit_reduction_cos_max_angle
          = jolt.hit_reduction_cos_max_angle;
      }

      CHECK_RESULT(CheckSettings(binding, desc));

      auto node = NodeAt(record.node_index);
      const auto character
        = ScenePhysics::AttachCharacterDetailed(module_, node, desc);
      if (character.has_error()) {
        return Refused(binding, character.error());
      }
      return {};
    }

    auto CreateSoftBody(const pak::SoftBodyBindingRecord& record) -> Outcome
    {
      const auto binding
        = Binding { .kind = "soft body", .node = record.node_index };
      CHECK_RESULT(RequireNoBody(binding));
      const auto backend = Asset().GetBackend();
      const auto settings = PreparedDataOf(
        binding, record.topology_asset_key, SoftBodyFormatOf(backend));
      if (settings.has_error()) {
        return Err(settings.error());
      }
      const auto tether_mode = ToTetherMode(record.tether_mode);
      if (!tether_mode.has_value()) {
        return Refused(binding, "has an unknown tether mode");
      }

      auto node = NodeAt(record.node_index);
      const auto place = WorldPlaceOf(node);
      auto desc = softbody::SoftBodyDesc {
        .material_params = {
          .damping = record.global_damping,
          .edge_compliance = record.edge_compliance,
          .shear_compliance = record.shear_compliance,
          .bend_compliance = record.bend_compliance,
          .volume_compliance = record.volume_compliance,
          .pressure_coefficient = record.pressure_coefficient,
          .tether_mode = *tether_mode,
          .tether_max_distance_multiplier
          = record.tether_max_distance_multiplier,
        },
        .initial_position = place.Position(),
        .initial_rotation = place.rotation,
        .settings_blob = *settings,
        .collision_layer = CollisionLayer { record.collision_layer },
        .collision_mask = CollisionMask { record.collision_mask },
        .restitution = record.restitution,
        .friction = record.friction,
        .vertex_radius = record.vertex_radius,
        .solver_iteration_count = record.solver_iteration_count,
      };
      if (backend == Backend::kJolt) {
        const auto& jolt = record.backend_scalars.jolt;
        desc.solver_iteration_count = std::max({
          record.solver_iteration_count,
          jolt.num_position_steps,
          jolt.num_velocity_steps,
        });
        desc.gravity_factor = jolt.gravity_factor;
      }

      CHECK_RESULT(CheckSettings(binding, desc));
      const auto soft_body
        = module_->SoftBodies().CreateSoftBody(module_->GetWorldId(), desc);
      if (soft_body.has_error()) {
        return Refused(binding, soft_body.error());
      }
      module_->RegisterNodeAggregateMapping(node.GetHandle(), *soft_body,
        aggregate::AggregateAuthority::kSimulation);
      return {};
    }

    auto CreateJoint(const pak::JointBindingRecord& record) -> Outcome
    {
      const auto binding
        = Binding { .kind = "joint", .node = record.node_index_a };
      if (record.node_index_b == pak::kWorldAttachmentNodeIndex) {
        return Refused(binding, "holds it in the world, which is not built");
      }
      const auto settings = PreparedDataOf(binding, record.constraint_asset_key,
        JointFormatOf(Asset().GetBackend()));
      if (settings.has_error()) {
        return Err(settings.error());
      }
      const auto body_a = BodyOf(record.node_index_a);
      const auto body_b = BodyOf(record.node_index_b);
      if (!body_a.has_value() || !body_b.has_value()) {
        return Refused(binding,
          fmt::format("needs a rigid body on nodes {} and {}",
            record.node_index_a, record.node_index_b));
      }
      const auto joint = module_->Joints().CreateJoint(module_->GetWorldId(),
        joint::JointDesc {
          .body_a = *body_a,
          .body_b = *body_b,
          .constraint_settings_blob = *settings,
        });
      if (joint.has_error()) {
        return Refused(binding, joint.error());
      }
      return {};
    }

    auto CreateVehicle(const pak::VehicleBindingRecord& record) -> Outcome
    {
      const auto binding
        = Binding { .kind = "vehicle", .node = record.node_index };
      const auto type = ToControllerType(record.controller_type);
      if (!type.has_value()) {
        return Refused(binding, "has an unknown controller");
      }
      const auto settings = PreparedDataOf(binding, record.constraint_asset_key,
        VehicleFormatOf(Asset().GetBackend()));
      if (settings.has_error()) {
        return Err(settings.error());
      }
      const auto chassis = BodyOf(record.node_index);
      if (!chassis.has_value()) {
        return Refused(binding, "needs a rigid body, its chassis");
      }
      const auto wheels = WheelsOf(binding, record);
      if (wheels.has_error()) {
        return Err(wheels.error());
      }
      const auto vehicle
        = module_->Vehicles().CreateVehicle(module_->GetWorldId(),
          vehicle::VehicleDesc {
            .chassis_body_id = *chassis,
            .wheels = *wheels,
            .constraint_settings_blob = *settings,
            .controller_type = *type,
          });
      if (vehicle.has_error()) {
        return Refused(binding, vehicle.error());
      }
      module_->RegisterNodeAggregateMapping(
        NodeAt(record.node_index).GetHandle(), *vehicle,
        aggregate::AggregateAuthority::kCommand);
      return {};
    }

    //! The bodies at and below a node, as one group.
    auto CreateAggregate(const pak::AggregateBindingRecord& record) -> Outcome
    {
      const auto binding
        = Binding { .kind = "group", .node = record.node_index };
      CHECK_RESULT(RequireNoBody(binding));
      const auto authority = ToAuthority(record.authority);
      if (!authority.has_value()) {
        return Refused(binding, "has an unknown authority");
      }
      const auto members = BodiesBelow(record.node_index);
      if (members.empty()) {
        return Refused(binding, "has no rigid body below it");
      }
      if (record.max_bodies > 0U && members.size() > record.max_bodies) {
        return Refused(binding,
          fmt::format("has {} bodies, and may have {}", members.size(),
            record.max_bodies));
      }

      auto& aggregates = module_->Aggregates();
      const auto world = module_->GetWorldId();
      const auto aggregate = aggregates.CreateAggregate(world);
      if (aggregate.has_error()) {
        return Refused(binding, aggregate.error());
      }
      module_->RegisterNodeAggregateMapping(
        NodeAt(record.node_index).GetHandle(), *aggregate, *authority);
      for (const auto body : members) {
        const auto added = aggregates.AddMemberBody(world, *aggregate, body);
        if (added.has_error()) {
          return Refused(binding, added.error());
        }
      }
      return {};
    }

    [[nodiscard]] auto Asset() const -> const data::PhysicsSceneAsset&
    {
      return physics_->Asset();
    }

    //! The reader has checked that each binding names a node of the scene.
    [[nodiscard]] auto NodeAt(const NodeIndex index) const -> scene::SceneNode
    {
      return nodes_[index];
    }

    [[nodiscard]] auto BodyOf(const NodeIndex index) const
      -> std::optional<BodyId>
    {
      return ScenePhysics::GetRigidBody(module_, NodeAt(index).GetHandle());
    }

    //! A node has one body, whatever its kind.
    [[nodiscard]] auto RequireNoBody(const Binding& binding) const -> Outcome
    {
      const auto node = NodeAt(binding.node).GetHandle();
      if (ScenePhysics::GetRigidBody(module_, node).has_value()
        || ScenePhysics::GetCharacter(module_, node).has_value()
        || module_->HasAggregateForNode(node)) {
        return Refused(binding, "is the second body of its node");
      }
      return {};
    }

    [[nodiscard]] auto AttachBody(
      const Binding& binding, const body::BodySettings& desc) const -> Outcome
    {
      CHECK_RESULT(CheckSettings(binding, desc));
      auto node = NodeAt(binding.node);
      const auto body
        = ScenePhysics::AttachRigidBodyDetailed(module_, node, desc);
      if (body.has_error()) {
        return Refused(binding, body.error());
      }
      return {};
    }

    [[nodiscard]] auto PreparedDataOf(const Binding& binding,
      const data::AssetKey& key, const pak::PhysicsResourceFormat format) const
      -> Result<std::span<const std::uint8_t>, ScenePhysicsFailure>
    {
      const auto prepared = physics_->FindPreparedData(key);
      if (prepared == nullptr) {
        return Refused(binding, "has no prepared data");
      }
      if (prepared->GetFormat() != format) {
        return Refused(binding, "has the prepared data of something else");
      }
      return Ok(prepared->GetData());
    }

    [[nodiscard]] auto IsPartOfVehicle(const NodeIndex node) const -> bool
    {
      return Asset().FindBinding<pak::VehicleBindingRecord>(node) != nullptr
        || std::ranges::contains(
          Asset().GetBindings<pak::VehicleWheelBindingRecord>(), node,
          &pak::VehicleWheelBindingRecord::wheel_node_index);
    }

    [[nodiscard]] auto WheelsOf(
      const Binding& binding, const pak::VehicleBindingRecord& vehicle) const
      -> Result<std::vector<vehicle::VehicleWheelDesc>, ScenePhysicsFailure>
    {
      auto wheels = std::vector<vehicle::VehicleWheelDesc> {};
      auto places = std::vector {
        WorldPlaceOf(NodeAt(vehicle.node_index)).Position(),
      };
      // The reader has checked that the slice lies in the table.
      for (const auto& record :
        Asset().GetBindings<pak::VehicleWheelBindingRecord>().subspan(
          vehicle.wheel_slice_offset, vehicle.wheel_slice_count)) {
        const auto index = NodeIndex { record.wheel_node_index };
        const auto body = BodyOf(index);
        if (!body.has_value()) {
          return Refused(
            binding, fmt::format("needs a rigid body on wheel node {}", index));
        }
        if (module_->GetBodyTypeForBodyId(*body) == body::BodyType::kStatic) {
          return Refused(binding,
            fmt::format(
              "has a static body on wheel node {}, which stays behind "
              "when it drives",
              index));
        }
        const auto side = ToWheelSide(record.side);
        if (!side.has_value()) {
          return Refused(binding,
            fmt::format("has the wheel node {} on an unknown side", index));
        }
        const auto place = WorldPlaceOf(NodeAt(index)).Position();
        if (std::ranges::any_of(places, [&place](const Vec3& other) -> bool {
              return glm::distance(place, other) <= kSamePlace;
            })) {
          return Refused(binding,
            fmt::format("has the wheel node {} where its chassis or another "
                        "wheel is",
              index));
        }
        places.push_back(place);
        wheels.push_back({
          .body_id = *body,
          .axle_index = record.axle_index,
          .side = *side,
        });
      }
      return Ok(std::move(wheels));
    }

    [[nodiscard]] auto BodiesBelow(const NodeIndex index) const
      -> std::vector<BodyId>
    {
      auto bodies = std::vector<BodyId> {};
      const auto root = NodeAt(index).GetHandle();
      for (const auto& record :
        Asset().GetBindings<pak::RigidBodyBindingRecord>()) {
        const auto body = BodyOf(record.node_index);
        if (body.has_value() && IsBelow(NodeAt(record.node_index), root)) {
          bodies.push_back(*body);
        }
      }
      return bodies;
    }

    observer_ptr<PhysicsModule> module_;
    std::span<const scene::SceneNode> nodes_;
    observer_ptr<const CookedScenePhysics> physics_;
  };

} // namespace

auto CreateScenePhysics(const observer_ptr<PhysicsModule> module,
  const std::span<const scene::SceneNode> nodes,
  const CookedScenePhysics& physics) -> Result<void, ScenePhysicsFailure>
{
  return SceneCreator { module, nodes, physics }.Run();
}

} // namespace oxygen::physics::internal
