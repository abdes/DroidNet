//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string_view>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Meta/Physics/Backend.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/CollisionShapeAsset.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PhysicsResource.h>
#include <Oxygen/Physics/Shape/ShapeDesc.h>
#include <Oxygen/PhysicsModule/api_export.h>

namespace oxygen::physics {

//! Why a cooked shape cannot become a shape of the simulation.
enum class CookedShapeError : uint8_t {
  //! A form that the simulation does not have, or not inside a compound.
  kUnknownForm,
  //! Its prepared data is not there.
  kMissingData,
  //! Its prepared data was made for another form or another physics engine.
  kWrongData,
};

OXGN_PHSYNC_NDAPI auto to_string(CookedShapeError error) noexcept
  -> std::string_view;

//! Gives the prepared data that has this key, or null.
using FindShapeData = std::function<observer_ptr<const data::PhysicsResource>(
  const data::AssetKey& key)>;

//! The shape of the simulation that a cooked descriptor describes, for the
//! physics engine `backend`. The simulation itself checks its numbers.
OXGN_PHSYNC_NDAPI auto MakeShapeDesc(
  const data::pak::physics::CollisionShapeAssetDesc& cooked,
  std::span<const data::pak::physics::CompoundShapeChildDesc> children,
  const FindShapeData& find_data, core::meta::physics::PhysicsBackend backend)
  -> Result<shape::ShapeDesc, CookedShapeError>;

//! The same for a shape that was loaded by itself.
OXGN_PHSYNC_NDAPI auto MakeShapeDesc(const data::CollisionShapeAsset& cooked,
  core::meta::physics::PhysicsBackend backend)
  -> Result<shape::ShapeDesc, CookedShapeError>;

} // namespace oxygen::physics
