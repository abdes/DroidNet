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

//! What a collision shape descriptor holds.
struct CollisionShapeContent final {
  //! The shape's record, with its name. The encoder sets the rest of the
  //! header, and the parameters of a compound, which locate its children.
  pak::physics::CollisionShapeAssetDesc record {};
  //! The strings the record names by offset.
  DescriptorStringsBuilder strings;
  //! The children of a compound; no other shape has any.
  std::vector<pak::physics::CompoundShapeChildDesc> children;
};

//! Encodes `content` as the collision shape descriptor
//! `LoadCollisionShapeDescriptor` reads.
/*!
 The one place that lays out a collision shape: its record, then the children
 of a compound and the strings. Equal content encodes to equal bytes. The
 header records no content hash; whoever stores the descriptor stamps it
 (`StampDescriptorHash`).

 The values of the records are the producer's; the reader refuses a shape that
 breaks a rule of its format, such as a compound without children.

 @throw std::invalid_argument When a shape that is not a compound has
   children, which its record cannot locate.
 @throw std::length_error When a part exceeds the 32 bits the format records
   it in.
*/
OXGN_DATA_NDAPI auto EncodeCollisionShape(const CollisionShapeContent& content)
  -> std::vector<std::byte>;

} // namespace oxygen::data
