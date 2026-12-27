//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Meta/Physics/Backend.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/CollisionShapeAsset.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PhysicsResource.h>
#include <Oxygen/Physics/Shape.h>
#include <Oxygen/Physics/Shape/ShapeDesc.h>
#include <Oxygen/PhysicsModule/CookedShape.h>

namespace oxygen::physics {

namespace {

  namespace pak = data::pak::physics;
  using Backend = core::meta::physics::PhysicsBackend;
  template <typename T> using ShapeResult = Result<T, CookedShapeError>;

  auto ToVec3(const std::span<const float, 3U> values) -> Vec3
  {
    return { values[0], values[1], values[2] };
  }

  //! Cooked rotations have their real part last.
  auto ToQuat(const std::span<const float, 4U> values) -> Quat
  {
    return { values[3], values[0], values[1], values[2] };
  }

  //! How `backend` stores the prepared data of a form.
  auto FormatOf(const Backend backend, const pak::ShapePayloadType type)
    -> std::optional<pak::PhysicsResourceFormat>
  {
    if (backend == Backend::kJolt) {
      return pak::PhysicsResourceFormat::kJoltShapeBinary;
    }
    if (backend != Backend::kPhysX) {
      return std::nullopt;
    }
    switch (type) {
    case pak::ShapePayloadType::kConvex:
      return pak::PhysicsResourceFormat::kPhysXConvexMeshBinary;
    case pak::ShapePayloadType::kMesh:
      return pak::PhysicsResourceFormat::kPhysXTriangleMeshBinary;
    case pak::ShapePayloadType::kHeightField:
      return pak::PhysicsResourceFormat::kPhysXHeightFieldBinary;
    case pak::ShapePayloadType::kInvalid:
    default:
      return std::nullopt;
    }
  }

  //! Makes the forms of one cooked shape.
  class ShapeMaker final {
  public:
    ShapeMaker(const FindShapeData& find_data, const Backend backend)
      : find_data_(&find_data)
      , backend_(backend)
    {
    }

    //! Any form but a compound.
    [[nodiscard]] auto Make(const pak::ShapeType type,
      const pak::ShapeParams& params, const data::AssetKey& data_key) const
      -> ShapeResult<CompoundChildShape>
    {
      switch (type) {
      case pak::ShapeType::kSphere:
        return AsChild(SphereShape { .radius = params.sphere.radius });
      case pak::ShapeType::kCapsule:
        return AsChild(CapsuleShape {
          .radius = params.capsule.radius,
          .half_height = params.capsule.half_height,
        });
      case pak::ShapeType::kBox:
        return AsChild(BoxShape { .extents = ToVec3(params.box.half_extents) });
      case pak::ShapeType::kCylinder:
        return AsChild(CylinderShape {
          .radius = params.cylinder.radius,
          .half_height = params.cylinder.half_height,
        });
      case pak::ShapeType::kCone:
        return AsChild(ConeShape {
          .radius = params.cone.radius,
          .half_height = params.cone.half_height,
        });
      case pak::ShapeType::kPlane:
        return AsChild(PlaneShape {
          .normal = ToVec3(params.plane.normal),
          .distance = params.plane.distance,
        });
      case pak::ShapeType::kWorldBoundary:
        return AsChild(WorldBoundaryShape {
          .mode
          = static_cast<WorldBoundaryMode>(params.world_boundary.boundary_mode),
          .limits_min = ToVec3(params.world_boundary.limits_min),
          .limits_max = ToVec3(params.world_boundary.limits_max),
        });
      case pak::ShapeType::kConvexHull:
        return MakePrepared<ConvexHullShape>(
          pak::ShapePayloadType::kConvex, data_key);
      case pak::ShapeType::kTriangleMesh:
        return MakePrepared<TriangleMeshShape>(
          pak::ShapePayloadType::kMesh, data_key);
      case pak::ShapeType::kHeightField:
        return MakePrepared<HeightFieldShape>(
          pak::ShapePayloadType::kHeightField, data_key);
      case pak::ShapeType::kCompound:
      case pak::ShapeType::kInvalid:
      default:
        return Err(CookedShapeError::kUnknownForm);
      }
    }

    [[nodiscard]] auto MakeCompound(
      const std::span<const pak::CompoundShapeChildDesc> children) const
      -> ShapeResult<CompoundShape>
    {
      auto compound = CompoundShape {};
      compound.children.reserve(children.size());
      for (const auto& child : children) {
        auto form = Make(static_cast<pak::ShapeType>(child.shape_type),
          ParamsOf(child), child.payload_asset_key);
        if (form.has_error()) {
          return Err(form.error());
        }
        compound.children.push_back({
          .shape = std::move(form).value(),
          .local_position = ToVec3(child.local_position),
          .local_rotation = ToQuat(child.local_rotation),
          .local_scale = ToVec3(child.local_scale),
        });
      }
      return Ok(std::move(compound));
    }

  private:
    template <typename Shape>
    [[nodiscard]] static auto AsChild(Shape shape)
      -> ShapeResult<CompoundChildShape>
    {
      return Ok(CompoundChildShape { std::move(shape) });
    }

    template <typename Shape>
    [[nodiscard]] auto MakePrepared(const pak::ShapePayloadType type,
      const data::AssetKey& key) const -> ShapeResult<CompoundChildShape>
    {
      const auto prepared = (*find_data_)(key);
      if (prepared == nullptr) {
        return Err(CookedShapeError::kMissingData);
      }
      if (prepared->GetFormat() != FormatOf(backend_, type)) {
        return Err(CookedShapeError::kWrongData);
      }
      const auto bytes = prepared->GetData();
      return AsChild(Shape {
        .cooked_payload = {
          .payload_type = static_cast<ShapePayloadType>(type),
          .data = std::vector<std::uint8_t>(bytes.begin(), bytes.end()),
        },
      });
    }

    //! A child has the numbers of all forms side by side.
    [[nodiscard]] static auto ParamsOf(const pak::CompoundShapeChildDesc& child)
      -> pak::ShapeParams
    {
      auto params = pak::ShapeParams {};
      switch (static_cast<pak::ShapeType>(child.shape_type)) {
      case pak::ShapeType::kSphere:
        params.sphere.radius = child.radius;
        break;
      case pak::ShapeType::kCapsule:
        params.capsule.radius = child.radius;
        params.capsule.half_height = child.half_height;
        break;
      case pak::ShapeType::kCylinder:
        params.cylinder.radius = child.radius;
        params.cylinder.half_height = child.half_height;
        break;
      case pak::ShapeType::kCone:
        params.cone.radius = child.radius;
        params.cone.half_height = child.half_height;
        break;
      case pak::ShapeType::kBox:
        std::ranges::copy(
          child.half_extents, std::begin(params.box.half_extents));
        break;
      case pak::ShapeType::kPlane:
        std::ranges::copy(child.normal, std::begin(params.plane.normal));
        params.plane.distance = child.distance;
        break;
      case pak::ShapeType::kWorldBoundary:
        params.world_boundary.boundary_mode = child.boundary_mode;
        std::ranges::copy(
          child.limits_min, std::begin(params.world_boundary.limits_min));
        std::ranges::copy(
          child.limits_max, std::begin(params.world_boundary.limits_max));
        break;
      default:
        break;
      }
      return params;
    }

    observer_ptr<const FindShapeData> find_data_;
    Backend backend_;
  };

  auto MakeGeometry(const pak::CollisionShapeAssetDesc& cooked,
    const std::span<const pak::CompoundShapeChildDesc> children,
    const ShapeMaker& maker) -> ShapeResult<CollisionShape>
  {
    if (cooked.shape_type == pak::ShapeType::kCompound) {
      auto compound = maker.MakeCompound(children);
      if (compound.has_error()) {
        return Err(compound.error());
      }
      return Ok(CollisionShape { std::move(compound).value() });
    }
    auto form = maker.Make(cooked.shape_type, cooked.shape_params,
      cooked.cooked_shape_ref.payload_asset_key);
    if (form.has_error()) {
      return Err(form.error());
    }
    return Ok(std::visit(
      [](auto&& shape) -> CollisionShape {
        return CollisionShape { std::forward<decltype(shape)>(shape) };
      },
      std::move(form).value()));
  }

} // namespace

auto to_string(const CookedShapeError error) noexcept -> std::string_view
{
  switch (error) {
  case CookedShapeError::kUnknownForm:
    return "unknown form";
  case CookedShapeError::kMissingData:
    return "prepared data is missing";
  case CookedShapeError::kWrongData:
    return "prepared data is for another form or physics engine";
  }
  return "__Unknown__";
}

auto MakeShapeDesc(const pak::CollisionShapeAssetDesc& cooked,
  const std::span<const pak::CompoundShapeChildDesc> children,
  const FindShapeData& find_data, const Backend backend)
  -> Result<shape::ShapeDesc, CookedShapeError>
{
  auto geometry
    = MakeGeometry(cooked, children, ShapeMaker { find_data, backend });
  if (geometry.has_error()) {
    return Err(geometry.error());
  }
  return Ok(shape::ShapeDesc {
    .geometry = std::move(geometry).value(),
    .local_position = ToVec3(cooked.local_position),
    .local_rotation = ToQuat(cooked.local_rotation),
    .local_scale = ToVec3(cooked.local_scale),
    .is_sensor = cooked.is_sensor != pak::kShapeIsSensorFalse,
    .collision_own_layer = cooked.collision_own_layer,
    .collision_target_layers = cooked.collision_target_layers,
  });
}

auto MakeShapeDesc(const data::CollisionShapeAsset& cooked,
  const Backend backend) -> Result<shape::ShapeDesc, CookedShapeError>
{
  return MakeShapeDesc(
    cooked.GetDescriptor(), cooked.GetChildren(),
    [&](
      const data::AssetKey& key) -> observer_ptr<const data::PhysicsResource> {
      return cooked.FindPayload(key);
    },
    backend);
}

} // namespace oxygen::physics
