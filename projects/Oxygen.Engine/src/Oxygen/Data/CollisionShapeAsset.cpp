//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/Asset.h>
#include <Oxygen/Data/CollisionShapeAsset.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/PhysicsResource.h>
#include <Oxygen/Data/SourceOrigin.h>

namespace oxygen::data {

CollisionShapeAsset::CollisionShapeAsset(AssetKey asset_key,
  pak::physics::CollisionShapeAssetDesc desc,
  std::vector<pak::physics::CompoundShapeChildDesc> children,
  SourceOrigin source_origin)
  : Asset(asset_key, source_origin)
  , desc_(desc)
  , children_(std::move(children))
{
}

auto CollisionShapeAsset::FindPayload(const AssetKey& key) const noexcept
  -> observer_ptr<const PhysicsResource>
{
  const auto found = payloads_.find(key);
  return observer_ptr { found != payloads_.end() ? found->second.get()
                                                 : nullptr };
}

auto CollisionShapeAsset::SetPayloads(Payloads payloads) noexcept -> void
{
  payloads_ = std::move(payloads);
}

} // namespace oxygen::data
