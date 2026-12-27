//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/Internal/DescriptorBytes.h>
#include <Oxygen/Data/MaterialEncoder.h>
#include <Oxygen/Data/PakFormat_render.h>

namespace oxygen::data {

namespace {

  namespace render = pak::render;

  //! The stage bits of `shaders`.
  auto StagesOf(const std::span<const render::ShaderReferenceDesc> shaders)
    -> uint32_t
  {
    auto stages = uint32_t { 0U };
    for (const auto& shader : shaders) {
      const auto stage = uint32_t { shader.shader_type };
      if (stage >= std::numeric_limits<uint32_t>::digits) {
        throw std::invalid_argument(
          "a material's shader has a stage its record has no bit for");
      }
      const auto follows_the_others
        = std::cmp_greater_equal(stage, std::bit_width(stages));
      if (!follows_the_others) {
        throw std::invalid_argument(
          "a material's shaders are not one per stage in ascending order");
      }
      stages |= uint32_t { 1U } << stage;
    }
    return stages;
  }

} // namespace

auto EncodeMaterial(const MaterialContent& content) -> std::vector<std::byte>
{
  auto desc = content.record;
  desc.header.asset_type = static_cast<uint8_t>(AssetType::kMaterial);
  desc.header.version = render::kMaterialAssetVersion;
  desc.shader_stages = StagesOf(content.shaders);

  auto bytes = std::vector<std::byte> {};
  internal::AppendRecord(bytes, desc);
  internal::AppendRecords(bytes, std::span { content.shaders });
  AppendDescriptorStrings(bytes, content.strings);
  return bytes;
}

} // namespace oxygen::data
