//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/CollisionShapeEncoder.h>
#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/Internal/DescriptorBytes.h>
#include <Oxygen/Data/PakFormat_physics.h>

namespace oxygen::data {

auto EncodeCollisionShape(const CollisionShapeContent& content)
  -> std::vector<std::byte>
{
  namespace physics = pak::physics;

  auto desc = content.record;
  desc.header.asset_type = static_cast<uint8_t>(AssetType::kCollisionShape);
  desc.header.version = physics::kCollisionShapeAssetVersion;
  const auto is_compound = desc.shape_type == physics::ShapeType::kCompound;
  if (is_compound) {
    const auto child_count
      = internal::ToField32(content.children.size(), "a compound's children");
    // A compound without children locates none.
    desc.shape_params.compound = {
      .child_count = child_count,
      .child_byte_offset = child_count == 0U
        ? 0U
        : uint32_t { sizeof(physics::CollisionShapeAssetDesc) },
    };
  } else if (!content.children.empty()) {
    throw std::invalid_argument(
      "a collision shape that is not a compound has children");
  }

  auto bytes = std::vector<std::byte> {};
  internal::AppendRecord(bytes, desc);
  internal::AppendRecords(bytes, std::span { content.children });
  AppendDescriptorStrings(bytes, content.strings);
  return bytes;
}

} // namespace oxygen::data
