//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <vector>

#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/SceneInstantiation/api_export.h>

namespace oxygen::content {
class IAssetLoader;
} // namespace oxygen::content

namespace oxygen::data {
class SceneAsset;
} // namespace oxygen::data

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::instantiation {

//! Source texture keys resolved for a scene's environment records. A zero key
//! means the record binds no texture.
struct EnvironmentTextureKeys {
  content::ResourceKey metering_mask {};
  content::ResourceKey fog_cubemap {};
  content::ResourceKey sky_light_cubemap {};
  content::ResourceKey sky_sphere_cubemap {};
};

//! Gives a scene the environment that a scene asset has, and no other.
/*!
 The scene has one system for each enabled record afterwards. Of an atmosphere
 and a sky sphere that are both enabled, it gets the atmosphere.

 @param target Scene whose environment is set.
 @param source_asset Scene whose environment block is read.
 @param textures Resolved texture keys; each is zero exactly when its record
 binds no texture.
 @return Why the scene refused a system. It keeps the one that it had.
 @throw std::invalid_argument if a record binds a texture without its key, or
 a key is given for a record that binds none. Then nothing was changed.
*/
OXGN_SCNI_NDAPI auto HydrateEnvironment(scene::Scene& target,
  const data::SceneAsset& source_asset, const EnvironmentTextureKeys& textures)
  -> std::vector<scene::EditError>;

//! The same, and finds the textures in the source of the scene asset.
/*!
 @throw std::runtime_error if a bound texture cannot be resolved.
 @throw std::invalid_argument as the other HydrateEnvironment().
*/
OXGN_SCNI_NDAPI auto HydrateEnvironment(scene::Scene& target,
  const data::SceneAsset& asset, content::IAssetLoader& loader)
  -> std::vector<scene::EditError>;

} // namespace oxygen::instantiation
