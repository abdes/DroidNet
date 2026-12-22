//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/PakFormat_core.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PhysicsSceneAsset.h>
#include <Oxygen/Data/api_export.h>

namespace oxygen::data {

//! A soft body of a sidecar to encode. The encoder records the counts and the
//! places of its vertex lists.
struct SoftBodyBinding final {
  pak::physics::SoftBodyBindingRecord record;
  SoftBodyVertexLists vertices;
};

//! A vehicle of a sidecar to encode. The encoder records its slice of the
//! wheel table, and the vehicle each wheel belongs to.
struct VehicleBinding final {
  pak::physics::VehicleBindingRecord record;
  std::vector<pak::physics::VehicleWheelBindingRecord> wheels;
};

//! What a physics sidecar descriptor holds, its bindings in any order.
struct PhysicsSceneContent final {
  std::string_view name;
  AssetKey target_scene_key;
  uint32_t target_node_count = 0U;
  //! The layout hash of the target scene's nodes (`ComputeNodeLayoutHash`).
  pak::core::ContentHashDigest target_node_layout_hash {};
  //! The backend whose arm of each backend-scalar union the records hold.
  pak::physics::PhysicsBackend backend = pak::physics::PhysicsBackend::kNone;
  std::vector<pak::physics::RigidBodyBindingRecord> rigid_bodies;
  std::vector<pak::physics::ColliderBindingRecord> colliders;
  std::vector<pak::physics::CharacterBindingRecord> characters;
  std::vector<SoftBodyBinding> soft_bodies;
  std::vector<pak::physics::JointBindingRecord> joints;
  std::vector<VehicleBinding> vehicles;
  std::vector<pak::physics::AggregateBindingRecord> aggregates;
};

//! Encodes `content` as the sidecar descriptor `PhysicsSceneAsset` reads.
/*!
 The one place that lays out a sidecar: its header, binding directory, tables
 in type order, and strings. It puts the bindings in the order the reader
 requires: by node, joints by both of theirs, and the wheels of each vehicle
 by axle, then side. The header records no content hash; whoever stores the
 descriptor stamps it (`StampDescriptorHash`).

 The values of the records are the producer's; the reader refuses a sidecar
 that breaks a rule of its format.

 @throw std::invalid_argument When the name is no descriptor string.
 @throw std::length_error When a count or an offset exceeds the 32 bits the
   format records it in.
*/
OXGN_DATA_NDAPI auto EncodePhysicsScene(PhysicsSceneContent content)
  -> std::vector<std::byte>;

} // namespace oxygen::data
