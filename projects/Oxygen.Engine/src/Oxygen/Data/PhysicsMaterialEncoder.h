//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <vector>

#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/PakFormat_physics.h>
#include <Oxygen/Data/api_export.h>

namespace oxygen::data {

//! What a physics material descriptor holds.
struct PhysicsMaterialContent final {
  //! The material's record, with its name. The encoder sets the rest of the
  //! header.
  pak::physics::PhysicsMaterialAssetDesc record {};
  //! The strings the record names by offset.
  DescriptorStringsBuilder strings;
};

//! Encodes `content` as the physics material descriptor
//! `LoadPhysicsMaterialDescriptor` reads.
/*!
 The one place that lays out a physics material: its record, then the strings.
 Equal content encodes to equal bytes. The header records no content hash;
 whoever stores the descriptor stamps it (`StampDescriptorHash`).
*/
OXGN_DATA_NDAPI auto EncodePhysicsMaterial(
  const PhysicsMaterialContent& content) -> std::vector<std::byte>;

} // namespace oxygen::data
