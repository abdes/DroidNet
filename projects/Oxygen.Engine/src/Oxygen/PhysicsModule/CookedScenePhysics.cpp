//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include <fmt/format.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Content/CollisionShapeData.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/ResidencyPolicy.h>
#include <Oxygen/Core/Meta/Physics/Backend.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PhysicsResource.h>
#include <Oxygen/Data/PhysicsSceneAsset.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Physics/Physics.h>
#include <Oxygen/PhysicsModule/CookedScenePhysics.h>
#include <Oxygen/PhysicsModule/CookedShape.h>

namespace oxygen::physics {

namespace {

  namespace pak = data::pak::physics;
  using CookedShapes
    = std::unordered_map<data::AssetKey, content::CollisionShapeData>;
  using Keys = std::unordered_set<data::AssetKey>;

  //! The physics engine that `physics` was cooked for. A file states it with
  //! the same values as the engine does, which come from one catalog.
  auto BackendOf(const data::PhysicsSceneAsset& physics) -> PhysicsBackend
  {
    return static_cast<PhysicsBackend>(physics.GetBackend());
  }

  auto Failure(const ScenePhysicsError error, std::string message)
    -> ErrValue<ScenePhysicsFailure>
  {
    return Err(
      ScenePhysicsFailure { .error = error, .message = std::move(message) });
  }

  auto Missing(const std::string_view what, const data::AssetKey& key)
    -> ErrValue<ScenePhysicsFailure>
  {
    return Failure(ScenePhysicsError::kNotLoaded,
      fmt::format("the {} {} is not loaded", what, data::to_string(key)));
  }

  auto ShapeKeysOf(const data::PhysicsSceneAsset& physics) -> Keys
  {
    auto keys = Keys {};
    for (const auto& body :
      physics.GetBindings<pak::RigidBodyBindingRecord>()) {
      keys.insert(body.shape_asset_key);
    }
    for (const auto& collider :
      physics.GetBindings<pak::ColliderBindingRecord>()) {
      keys.insert(collider.shape_asset_key);
    }
    for (const auto& character :
      physics.GetBindings<pak::CharacterBindingRecord>()) {
      keys.insert(character.shape_asset_key);
      if (!character.inner_shape_asset_key.IsNil()) {
        keys.insert(character.inner_shape_asset_key);
      }
    }
    return keys;
  }

  //! The prepared data that the shapes and the bindings name.
  auto PreparedDataKeysOf(
    const data::PhysicsSceneAsset& physics, const CookedShapes& shapes) -> Keys
  {
    auto keys = Keys {};
    for (const auto& [key, shape] : shapes) {
      keys.insert(shape.descriptor.cooked_shape_ref.payload_asset_key);
      for (const auto& child : shape.children) {
        keys.insert(child.payload_asset_key);
      }
    }
    for (const auto& joint : physics.GetBindings<pak::JointBindingRecord>()) {
      keys.insert(joint.constraint_asset_key);
    }
    for (const auto& vehicle :
      physics.GetBindings<pak::VehicleBindingRecord>()) {
      keys.insert(vehicle.constraint_asset_key);
    }
    for (const auto& soft_body :
      physics.GetBindings<pak::SoftBodyBindingRecord>()) {
      keys.insert(soft_body.topology_asset_key);
    }
    // A form that is described by numbers names none.
    std::erase_if(
      keys, [](const data::AssetKey& key) -> bool { return key.IsNil(); });
    return keys;
  }

  auto ReadShapes(
    const content::IAssetLoader& loader, const data::PhysicsSceneAsset& physics)
    -> Result<CookedShapes, ScenePhysicsFailure>
  {
    auto shapes = CookedShapes {};
    for (const auto& key : ShapeKeysOf(physics)) {
      auto shape = loader.ReadCollisionShapeForAsset(physics, key);
      if (!shape.has_value()) {
        return Missing("collision shape", key);
      }
      shapes.emplace(key, *std::move(shape));
    }
    return Ok(std::move(shapes));
  }

  auto LoadPreparedData(const observer_ptr<content::IAssetLoader> loader,
    const std::shared_ptr<const data::PhysicsSceneAsset> physics,
    const Keys keys)
    -> co::Co<Result<CookedScenePhysics::PreparedData, ScenePhysicsFailure>>
  {
    auto prepared = CookedScenePhysics::PreparedData {};
    for (const auto& key : keys) {
      const auto resource
        = loader->MakePhysicsResourceKeyForAsset(*physics, key);
      if (!resource.has_value()) {
        co_return Missing("prepared data", key);
      }
      auto data = co_await loader->LoadPhysicsResourceAsync(*resource);
      if (data == nullptr) {
        co_return Missing("prepared data", key);
      }
      prepared.emplace(key, std::move(data));
    }
    co_return Ok(std::move(prepared));
  }

  auto MakeShapes(const content::IAssetLoader& loader,
    const data::PhysicsSceneAsset& physics, const CookedShapes& cooked,
    const CookedScenePhysics::PreparedData& prepared)
    -> Result<CookedScenePhysics::Shapes, ScenePhysicsFailure>
  {
    const auto find_data = [&prepared](const data::AssetKey& key)
      -> observer_ptr<const data::PhysicsResource> {
      const auto found = prepared.find(key);
      return observer_ptr {
        found != prepared.end() ? found->second.get() : nullptr,
      };
    };
    auto shapes = CookedScenePhysics::Shapes {};
    for (const auto& [key, shape] : cooked) {
      auto desc = MakeShapeDesc(
        shape.descriptor, shape.children, find_data, BackendOf(physics));
      if (desc.has_error()) {
        return Failure(ScenePhysicsError::kRefused,
          fmt::format("the collision shape {} cannot be used: {}",
            data::to_string(key), to_string(desc.error())));
      }
      auto made = CookedScenePhysics::Shape { .desc = desc.move_value() };
      if (const auto& material = shape.descriptor.material_asset_key;
        !material.IsNil()) {
        made.material
          = loader.ReadPhysicsMaterialAssetDescForAsset(physics, material);
        if (!made.material.has_value()) {
          return Missing("physics material", material);
        }
      }
      shapes.emplace(key, std::move(made));
    }
    return Ok(std::move(shapes));
  }

  //! Whether `physics` was cooked for `scene`, and for this physics engine.
  auto CheckFit(const data::PhysicsSceneAsset& physics,
    const data::SceneAsset& scene) -> Result<void, ScenePhysicsFailure>
  {
    try {
      physics.CheckTarget(scene);
    } catch (const data::CookedFormatError& other) {
      return Failure(ScenePhysicsError::kOtherScene, other.what());
    }
    if (BackendOf(physics) != GetSelectedBackend()) {
      return Failure(ScenePhysicsError::kOtherBackend,
        fmt::format("the physics was cooked for {}, and this program runs {}",
          core::meta::physics::to_string(BackendOf(physics)),
          core::meta::physics::to_string(GetSelectedBackend())));
    }
    return {};
  }

} // namespace

CookedScenePhysics::CookedScenePhysics(
  std::shared_ptr<const data::PhysicsSceneAsset> asset, Shapes shapes,
  PreparedData prepared_data)
  : asset_(std::move(asset))
  , shapes_(std::move(shapes))
  , prepared_data_(std::move(prepared_data))
{
}

auto CookedScenePhysics::FindShape(const data::AssetKey& key) const noexcept
  -> observer_ptr<const Shape>
{
  const auto found = shapes_.find(key);
  return observer_ptr { found != shapes_.end() ? &found->second : nullptr };
}

auto CookedScenePhysics::FindPreparedData(
  const data::AssetKey& key) const noexcept
  -> observer_ptr<const data::PhysicsResource>
{
  const auto found = prepared_data_.find(key);
  return observer_ptr {
    found != prepared_data_.end() ? found->second.get() : nullptr,
  };
}

auto LoadScenePhysics(const observer_ptr<content::IAssetLoader> loader,
  const std::shared_ptr<const data::SceneAsset> scene,
  content::LoadRequest request) -> co::Co<ScenePhysicsLoad>
{
  const auto key = loader->FindPhysicsSidecarAssetKeyForScene(*scene);
  if (!key.has_value()) {
    co_return Ok(std::shared_ptr<const CookedScenePhysics> {});
  }
  const std::shared_ptr<const data::PhysicsSceneAsset> physics
    = co_await loader->LoadPhysicsSceneAsync(*key, std::move(request));
  if (physics == nullptr) {
    co_return Missing("physics", *key);
  }
  if (auto fit = CheckFit(*physics, *scene); fit.has_error()) {
    co_return Err(std::move(fit).error());
  }
  auto cooked_shapes = ReadShapes(*loader, *physics);
  if (cooked_shapes.has_error()) {
    co_return Err(std::move(cooked_shapes).error());
  }
  auto prepared = co_await LoadPreparedData(
    loader, physics, PreparedDataKeysOf(*physics, *cooked_shapes));
  if (prepared.has_error()) {
    co_return Err(std::move(prepared).error());
  }
  auto shapes = MakeShapes(*loader, *physics, *cooked_shapes, *prepared);
  if (shapes.has_error()) {
    co_return Err(std::move(shapes).error());
  }
  co_return Ok(std::make_shared<const CookedScenePhysics>(
    physics, shapes.move_value(), prepared.move_value()));
}

} // namespace oxygen::physics
