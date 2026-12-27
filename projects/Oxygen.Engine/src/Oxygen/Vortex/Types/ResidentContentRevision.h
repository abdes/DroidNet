//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

#include <Oxygen/Vortex/Types/MeshRevision.h>
#include <Oxygen/Vortex/Types/TextureRevision.h>

namespace oxygen::vortex {

//! Revisions of renderer-resident content that can change what a view shows
//! without any scene edit: streamed textures, uploaded geometry and
//! refreshed environment probes.
/*!
 A host that renders views on demand compares successive values: any
 difference means a view rendered before may now be stale. Members are
 independent revisions, not counts, and are only compared for equality.
*/
struct ResidentContentRevision {
  //! Of all textures: those of materials, of the sky and of metering masks.
  TextureRevision textures;
  MeshRevision geometry;
  std::uint64_t environment_probes { 0U };

  auto operator==(const ResidentContentRevision&) const -> bool = default;
};

} // namespace oxygen::vortex
