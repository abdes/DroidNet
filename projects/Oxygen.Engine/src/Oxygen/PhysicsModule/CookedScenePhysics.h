//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Content/ResidencyPolicy.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PhysicsResource.h>
#include <Oxygen/Data/PhysicsSceneAsset.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Physics/Shape/ShapeDesc.h>
#include <Oxygen/PhysicsModule/api_export.h>

namespace oxygen::content {
class IAssetLoader;
} // namespace oxygen::content

namespace oxygen::data {
class SceneAsset;
} // namespace oxygen::data

namespace oxygen::physics {

//! Why the physics of a scene does not start.
enum class ScenePhysicsError : uint8_t {
  //! The physics, or something that it names, is not there.
  kNotLoaded,
  //! It was cooked for another scene, or for other nodes of this one.
  kOtherScene,
  //! It was cooked for another physics engine.
  kOtherBackend,
  //! It says something that the simulation cannot do.
  kRefused,
};

//! What is wrong, for a program and for a person.
struct ScenePhysicsFailure final {
  ScenePhysicsError error { ScenePhysicsError::kRefused };
  std::string message;
};

//! The physics of a cooked scene, with everything that its bodies need already
//! in memory.
class CookedScenePhysics final {
public:
  //! A cooked shape as the simulation takes it, and what it is made of.
  struct Shape final {
    shape::ShapeDesc desc;
    std::optional<data::pak::physics::PhysicsMaterialAssetDesc> material;
  };
  using Shapes = std::unordered_map<data::AssetKey, Shape>;
  //! The data that the physics engine has prepared in the cook.
  using PreparedData = std::unordered_map<data::AssetKey,
    std::shared_ptr<const data::PhysicsResource>>;

  OXGN_PHSYNC_API CookedScenePhysics(
    std::shared_ptr<const data::PhysicsSceneAsset> asset, Shapes shapes,
    PreparedData prepared_data);

  [[nodiscard]] auto Asset() const noexcept -> const data::PhysicsSceneAsset&
  {
    return *asset_;
  }
  //! The shape that has this key, or null.
  OXGN_PHSYNC_NDAPI auto FindShape(const data::AssetKey& key) const noexcept
    -> observer_ptr<const Shape>;
  //! The prepared data that has this key, or null.
  OXGN_PHSYNC_NDAPI auto FindPreparedData(
    const data::AssetKey& key) const noexcept
    -> observer_ptr<const data::PhysicsResource>;

private:
  std::shared_ptr<const data::PhysicsSceneAsset> asset_;
  Shapes shapes_;
  PreparedData prepared_data_;
};

using ScenePhysicsLoad
  = Result<std::shared_ptr<const CookedScenePhysics>, ScenePhysicsFailure>;

//! Loads the physics that belongs to `scene`, and all that it names.
/*!
 No body is created. `PhysicsModule::StartScenePhysics` does it.

 @param request States the load scope in which `scene` was loaded, so that both
 come from the same mounts.
 @return Null when the scene has no physics, which is no failure.
*/
OXGN_PHSYNC_NDAPI auto LoadScenePhysics(
  observer_ptr<content::IAssetLoader> loader,
  std::shared_ptr<const data::SceneAsset> scene, content::LoadRequest request)
  -> co::Co<ScenePhysicsLoad>;

} // namespace oxygen::physics
