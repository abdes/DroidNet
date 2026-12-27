//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/Asset.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PhysicsResource.h>
#include <Oxygen/Data/SourceOrigin.h>
#include <Oxygen/Data/api_export.h>

namespace oxygen::data {

//! A cooked collision shape, with the prepared data that it needs.
class CollisionShapeAsset final : public Asset {
  OXYGEN_TYPED(CollisionShapeAsset)

public:
  using Payloads
    = std::unordered_map<AssetKey, std::shared_ptr<const PhysicsResource>>;

  OXGN_DATA_API CollisionShapeAsset(AssetKey asset_key,
    pak::physics::CollisionShapeAssetDesc desc,
    std::vector<pak::physics::CompoundShapeChildDesc> children,
    SourceOrigin source_origin = {});

  ~CollisionShapeAsset() override = default;

  OXYGEN_MAKE_NON_COPYABLE(CollisionShapeAsset)
  OXYGEN_DEFAULT_MOVABLE(CollisionShapeAsset)

  [[nodiscard]] auto GetHeader() const noexcept
    -> const pak::core::AssetHeader& override
  {
    return desc_.header;
  }

  [[nodiscard]] auto GetDescriptor() const noexcept
    -> const pak::physics::CollisionShapeAssetDesc&
  {
    return desc_;
  }

  //! Empty for any shape but a compound.
  [[nodiscard]] auto GetChildren() const noexcept
    -> std::span<const pak::physics::CompoundShapeChildDesc>
  {
    return children_;
  }

  //! The prepared data with this key, or null when the shape needs none such.
  OXGN_DATA_NDAPI auto FindPayload(const AssetKey& key) const noexcept
    -> observer_ptr<const PhysicsResource>;

  //! Whoever loads the shape gives it all prepared data that it names.
  OXGN_DATA_API auto SetPayloads(Payloads payloads) noexcept -> void;

private:
  pak::physics::CollisionShapeAssetDesc desc_ {};
  std::vector<pak::physics::CompoundShapeChildDesc> children_;
  Payloads payloads_;
};

} // namespace oxygen::data
