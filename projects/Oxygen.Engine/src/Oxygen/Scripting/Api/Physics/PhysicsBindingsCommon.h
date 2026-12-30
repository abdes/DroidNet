//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Physics/Body/BodyDesc.h>
#include <Oxygen/Physics/Handles.h>
#include <Oxygen/Physics/Shape.h>
#include <Oxygen/Physics/Shape/ShapeDesc.h>
#include <Oxygen/Physics/SimulationRange.h>
#include <Oxygen/Scripting/api_export.h>

struct lua_State;

namespace oxygen::physics {
class PhysicsModule;
}

namespace oxygen::scripting::bindings {

constexpr const char* kPhysicsBodyHandleMetatable
  = "oxygen.physics.body_handle";
constexpr const char* kPhysicsCharacterHandleMetatable
  = "oxygen.physics.character_handle";
constexpr const char* kPhysicsBodyIdMetatable = "oxygen.physics.body_id";
constexpr const char* kPhysicsCharacterIdMetatable
  = "oxygen.physics.character_id";
constexpr const char* kPhysicsAggregateHandleMetatable
  = "oxygen.physics.aggregate_handle";
constexpr const char* kPhysicsAggregateIdMetatable
  = "oxygen.physics.aggregate_id";
constexpr const char* kPhysicsJointHandleMetatable
  = "oxygen.physics.joint_handle";
constexpr const char* kPhysicsJointIdMetatable = "oxygen.physics.joint_id";
constexpr const char* kPhysicsShapeIdMetatable = "oxygen.physics.shape_id";
constexpr const char* kPhysicsShapeInstanceIdMetatable
  = "oxygen.physics.shape_instance_id";

struct PhysicsBodyHandleUserdata final {
  physics::WorldId world_id { physics::kInvalidWorldId };
  physics::BodyId body_id { physics::kInvalidBodyId };
  physics::body::BodyType body_type { physics::body::BodyType::kStatic };
};

struct PhysicsCharacterHandleUserdata final {
  physics::WorldId world_id { physics::kInvalidWorldId };
  physics::CharacterId character_id { physics::kInvalidCharacterId };
};

struct PhysicsBodyIdUserdata final {
  physics::BodyId body_id { physics::kInvalidBodyId };
};

struct PhysicsCharacterIdUserdata final {
  physics::CharacterId character_id { physics::kInvalidCharacterId };
};

struct PhysicsAggregateHandleUserdata final {
  physics::WorldId world_id { physics::kInvalidWorldId };
  physics::AggregateId aggregate_id { physics::kInvalidAggregateId };
};

struct PhysicsAggregateIdUserdata final {
  physics::AggregateId aggregate_id { physics::kInvalidAggregateId };
};

struct PhysicsJointIdUserdata final {
  physics::JointId joint_id { physics::kInvalidJointId };
};

struct PhysicsJointHandleUserdata final {
  physics::WorldId world_id { physics::kInvalidWorldId };
  physics::JointId joint_id { physics::kInvalidJointId };
};

struct PhysicsShapeIdUserdata final {
  physics::ShapeId shape_id { physics::kInvalidShapeId };
};

struct PhysicsShapeInstanceIdUserdata final {
  physics::ShapeInstanceId shape_instance_id {
    physics::kInvalidShapeInstanceId
  };
};

auto RegisterPhysicsBodyHandleMetatable(lua_State* state) -> void;
auto RegisterPhysicsCharacterHandleMetatable(lua_State* state) -> void;
auto RegisterPhysicsBodyIdMetatable(lua_State* state) -> void;
auto RegisterPhysicsCharacterIdMetatable(lua_State* state) -> void;
auto RegisterPhysicsAggregateHandleMetatable(lua_State* state) -> void;
auto RegisterPhysicsAggregateIdMetatable(lua_State* state) -> void;
auto RegisterPhysicsJointHandleMetatable(lua_State* state) -> void;
auto RegisterPhysicsJointIdMetatable(lua_State* state) -> void;
auto RegisterPhysicsShapeIdMetatable(lua_State* state) -> void;
auto RegisterPhysicsShapeInstanceIdMetatable(lua_State* state) -> void;

auto PushBodyHandle(lua_State* state, physics::WorldId world_id,
  physics::BodyId body_id, physics::body::BodyType body_type) -> int;
auto CheckBodyHandle(lua_State* state, int index) -> PhysicsBodyHandleUserdata&;

auto PushCharacterHandle(lua_State* state, physics::WorldId world_id,
  physics::CharacterId character_id) -> int;
auto CheckCharacterHandle(lua_State* state, int index)
  -> PhysicsCharacterHandleUserdata&;

auto PushBodyId(lua_State* state, physics::BodyId body_id) -> int;
auto CheckBodyId(lua_State* state, int index) -> PhysicsBodyIdUserdata&;

auto PushCharacterId(lua_State* state, physics::CharacterId character_id)
  -> int;
auto CheckCharacterId(lua_State* state, int index)
  -> PhysicsCharacterIdUserdata&;

auto PushAggregateHandle(lua_State* state, physics::WorldId world_id,
  physics::AggregateId aggregate_id) -> int;
auto CheckAggregateHandle(lua_State* state, int index)
  -> PhysicsAggregateHandleUserdata&;

auto PushAggregateId(lua_State* state, physics::AggregateId aggregate_id)
  -> int;
auto CheckAggregateId(lua_State* state, int index)
  -> PhysicsAggregateIdUserdata&;

auto PushJointHandle(lua_State* state, physics::WorldId world_id,
  physics::JointId joint_id) -> int;
auto CheckJointHandle(lua_State* state, int index)
  -> PhysicsJointHandleUserdata&;

auto PushJointId(lua_State* state, physics::JointId joint_id) -> int;
auto CheckJointId(lua_State* state, int index) -> PhysicsJointIdUserdata&;

auto PushShapeId(lua_State* state, physics::ShapeId shape_id) -> int;
auto CheckShapeId(lua_State* state, int index) -> PhysicsShapeIdUserdata&;

auto PushShapeInstanceId(
  lua_State* state, physics::ShapeInstanceId shape_instance_id) -> int;
auto CheckShapeInstanceId(lua_State* state, int index)
  -> PhysicsShapeInstanceIdUserdata&;

auto GetPhysicsModule(lua_State* state) -> observer_ptr<physics::PhysicsModule>;
auto GetPhysicsWorldId(lua_State* state) -> std::optional<physics::WorldId>;

//! Whether a script may order something from the simulation: a body, a push, a
//! joint. It may in all phases in which it can move a node. The next step takes
//! it.
auto IsOrderAllowed(lua_State* state) -> bool;
//! Whether a script is told contacts now. Only the rules of a tick are.
auto IsEventDrainAllowed(lua_State* state) -> bool;

//! The numbers that a setting may have.
struct NumberRange final {
  float least { -physics::kLargestAxisValue };
  float largest { physics::kLargestAxisValue };
};

inline constexpr auto kPositiveOrZero = NumberRange { .least = 0.0F };

// These read what a script gives. A value of the wrong kind, one that is not
// finite and one out of its range end the call with an error, which names the
// function that the script has called.

//! A number in the table at `table_index`, or `fallback` when it has none.
auto CheckNumberField(lua_State* state, int table_index, const char* field,
  float fallback, NumberRange range = {}) -> float;
//! A vector in the table at `table_index`, or `fallback` when it has none.
auto CheckVec3Field(lua_State* state, int table_index, const char* field,
  const Vec3& fallback, NumberRange range = {}) -> Vec3;
//! A rotation in the table at `table_index`, or `fallback` when it has none.
auto CheckRotationField(lua_State* state, int table_index, const char* field,
  const Quat& fallback) -> Quat;
//! The vector at `index`, which the script knows as `name`.
auto CheckVec3(lua_State* state, int index, const char* name,
  NumberRange range = {}) -> Vec3;
//! The rotation at `index`, which the script knows as `name`.
auto CheckRotation(lua_State* state, int index, const char* name) -> Quat;

OXGN_SCRP_API auto ParseCollisionShape(lua_State* state, int table_index)
  -> physics::CollisionShape;
//! The cooked shape whose reference is the string at `index`. Nothing when it
//! is not loaded, or was not made for this physics engine; the log says which.
auto FindCookedShape(lua_State* state, int index)
  -> std::optional<physics::shape::ShapeDesc>;
//! The shape that the settings at `table_index` name, in its place: `shape` as
//! a table or as the reference of a cooked one, or `shape_id`. `fallback` when
//! they name none, and nothing when it is a cooked one that cannot be had.
auto FindShape(lua_State* state, int table_index,
  physics::PhysicsModule& physics_module, physics::shape::ShapeDesc fallback)
  -> std::optional<physics::shape::ShapeDesc>;
auto ParseBodyIdArray(lua_State* state, int table_index)
  -> std::vector<physics::BodyId>;
auto ParseBodyIdOrHandle(lua_State* state, int index) -> physics::BodyId;
auto ParseBodyIdOrHandleArray(lua_State* state, int table_index)
  -> std::vector<physics::BodyId>;

} // namespace oxygen::scripting::bindings
