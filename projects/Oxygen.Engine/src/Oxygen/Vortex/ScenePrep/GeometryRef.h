//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>

#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/GeometryIndices.h>

namespace oxygen::data {
class Mesh;
} // namespace oxygen::data

namespace oxygen::vortex::sceneprep {

//! Lightweight renderer-facing reference to an LOD mesh with stable identity.
/*!
 GeometryRef packages the stable identity `(AssetKey, lod_index)` together with
 the resolved LOD mesh pointer. This allows renderer subsystems (e.g.
 GeometryResidency) to intern and validate resources based on stable identity,
 while still accessing the mesh data for upload.

 Ownership:
 - The geometry asset/cache owns the mesh lifetime.
 - GeometryRef holds a shared_ptr to keep the mesh alive for the duration of
   the render item snapshot.
*/
struct GeometryRef {
  oxygen::data::AssetKey asset_key;
  data::LodIndex lod_index;
  std::shared_ptr<const oxygen::data::Mesh> mesh;

  [[nodiscard]] auto IsValid() const noexcept -> bool
  {
    return mesh != nullptr;
  }

  explicit operator bool() const noexcept { return IsValid(); }
};

} // namespace oxygen::vortex::sceneprep
