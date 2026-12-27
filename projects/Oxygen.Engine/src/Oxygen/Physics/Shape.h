//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <cstdint>
#include <variant>
#include <vector>

#include <Oxygen/Core/Constants.h>

namespace oxygen::physics {

// NOLINTBEGIN(*-macro-usage)
#define OXPHYS_SHAPE_TYPE(name, value) name = (value),
enum class ShapeType : uint8_t {
#include <Oxygen/Core/Meta/Physics/PakPhysicsShape.inc> // NOLINT
};
#undef OXPHYS_SHAPE_TYPE

#define OXPHYS_SHAPE_PAYLOAD_TYPE(name, value) name = (value),
enum class ShapePayloadType : uint8_t {
#include <Oxygen/Core/Meta/Physics/PakPhysicsShape.inc> // NOLINT
};
#undef OXPHYS_SHAPE_PAYLOAD_TYPE

#define OXPHYS_WORLD_BOUNDARY_MODE(name, value) name = (value),
enum class WorldBoundaryMode : uint32_t {
#include <Oxygen/Core/Meta/Physics/PakPhysicsShape.inc> // NOLINT
};
#undef OXPHYS_WORLD_BOUNDARY_MODE
// NOLINTEND(*-macro-usage)

struct SphereShape final {
  float radius { 0.5F };
};

struct BoxShape final {
  Vec3 extents { 0.5F, 0.5F, 0.5F };
};

//! Capsule centred at the origin with its longitudinal axis along Oxygen +Z.
//! The total tip-to-tip height is 2 * (half_height + radius).
struct CapsuleShape final {
  float radius { 0.5F };
  //! Half the straight cylinder length; zero produces the sphere limit.
  float half_height { 0.5F };
};

//! Cylinder centred at the origin with its longitudinal axis along Oxygen +Z.
struct CylinderShape final {
  float radius { 0.5F };
  //! Half the total height; end planes are at z = +/-half_height.
  float half_height { 0.5F };
};

struct CookedShapePayload final {
  ShapePayloadType payload_type { ShapePayloadType::kInvalid };
  std::vector<uint8_t> data;
};

//! Cone centred at the origin with its longitudinal axis along Oxygen +Z: the
//! base circle at z = -half_height, the apex at z = +half_height.
struct ConeShape final {
  float radius { 0.5F };
  //! Half the total height.
  float half_height { 0.5F };
};

struct ConvexHullShape final {
  CookedShapePayload cooked_payload {};
};

struct TriangleMeshShape final {
  CookedShapePayload cooked_payload {};
};

//! A height field whose heights run along Oxygen +Z; the cooked payload holds
//! the backend's grid.
struct HeightFieldShape final {
  CookedShapePayload cooked_payload {};
};

struct PlaneShape final {
  Vec3 normal { 0.0F, 0.0F, 1.0F };
  float distance { 0.0F };
};

struct WorldBoundaryShape final {
  WorldBoundaryMode mode { WorldBoundaryMode::kInvalid };
  Vec3 limits_min { 0.0F, 0.0F, 0.0F };
  Vec3 limits_max { 0.0F, 0.0F, 0.0F };
};

//! A shape a compound shape holds: any shape but a compound.
using CompoundChildShape = std::variant<SphereShape, BoxShape, CapsuleShape,
  CylinderShape, ConeShape, ConvexHullShape, TriangleMeshShape,
  HeightFieldShape, PlaneShape, WorldBoundaryShape>;

//! One part of a compound shape, placed in the compound's space.
struct CompoundShapeChild final {
  CompoundChildShape shape { SphereShape {} };
  Vec3 local_position { 0.0F, 0.0F, 0.0F };
  Quat local_rotation { 1.0F, 0.0F, 0.0F, 0.0F };
  Vec3 local_scale { 1.0F, 1.0F, 1.0F };
};

//! Shapes moving as one; each child has its own transform.
struct CompoundShape final {
  std::vector<CompoundShapeChild> children;
};

using CollisionShape = std::variant<SphereShape, BoxShape, CapsuleShape,
  CylinderShape, ConeShape, ConvexHullShape, TriangleMeshShape,
  HeightFieldShape, PlaneShape, WorldBoundaryShape, CompoundShape>;

//! Whether a body with this shape can never be moved by the simulation: the
//! surfaces have no inside, and so no mass. The same holds for a compound with
//! one of them.
[[nodiscard]] inline auto MustBeStatic(const CollisionShape& shape) noexcept
  -> bool
{
  const auto is_surface = [](const auto& value) -> bool {
    return std::holds_alternative<TriangleMeshShape>(value)
      || std::holds_alternative<HeightFieldShape>(value)
      || std::holds_alternative<PlaneShape>(value)
      || std::holds_alternative<WorldBoundaryShape>(value);
  };
  if (const auto* const compound = std::get_if<CompoundShape>(&shape)) {
    return std::ranges::any_of(compound->children,
      [&is_surface](const CompoundShapeChild& child) -> bool {
        return is_surface(child.shape);
      });
  }
  return is_surface(shape);
}

} // namespace oxygen::physics
