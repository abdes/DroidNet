//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <vector>

#include <Oxygen/Cooker/Import/Internal/TexturePayloadEncoder.h>
#include <Oxygen/Cooker/Import/TexturePackingPolicy.h>
#include <Oxygen/Data/PakFormat_render.h>

namespace oxygen::content::import {

namespace {

  namespace render = data::pak::render;

  //! `value` as the 32-bit field a payload records it in.
  auto ToField32(const uint64_t value) -> uint32_t
  {
    if (value > std::numeric_limits<uint32_t>::max()) {
      throw std::length_error(
        "a texture payload exceeds the format's 32-bit limit");
    }
    return static_cast<uint32_t>(value);
  }

} // namespace

auto EncodeTexturePayload(const ITexturePackingPolicy& policy,
  const std::span<const SubresourceLayout> layouts,
  const std::span<const std::byte> data) -> EncodedTexturePayload
{
  if (layouts.size() > std::numeric_limits<uint16_t>::max()) {
    throw std::length_error(
      "a texture has more subresources than its payload counts");
  }
  if (data.size() != ComputeTotalPayloadSize(layouts)) {
    throw std::invalid_argument(
      "a texture's data is not as long as its layouts cover");
  }

  auto encoded = EncodedTexturePayload {};
  encoded.layouts.reserve(layouts.size());
  for (const auto& layout : layouts) {
    encoded.layouts.push_back({
      .offset_bytes = ToField32(layout.offset),
      .row_pitch_bytes = ToField32(layout.row_pitch),
      .size_bytes = ToField32(layout.size_bytes),
    });
  }

  const auto layout_bytes = std::as_bytes(std::span { encoded.layouts });
  const auto data_offset = policy.AlignSubresourceOffset(
    sizeof(render::TexturePayloadHeader) + layout_bytes.size());
  const auto header = render::TexturePayloadHeader {
    .packing_policy = static_cast<uint8_t>(policy.PakId()),
    .flags = static_cast<uint8_t>(render::TexturePayloadFlags::kNone),
    .subresource_count = static_cast<uint16_t>(layouts.size()),
    .total_payload_size = ToField32(data_offset + data.size()),
    .layouts_offset_bytes = sizeof(render::TexturePayloadHeader),
    .data_offset_bytes = ToField32(data_offset),
  };

  // What the layouts leave free before the data stays zero.
  encoded.bytes.resize(header.total_payload_size);
  const auto payload = std::span { encoded.bytes };
  std::ranges::copy(std::as_bytes(std::span { &header, 1U }), payload.begin());
  std::ranges::copy(
    layout_bytes, payload.subspan(header.layouts_offset_bytes).begin());
  std::ranges::copy(data, payload.subspan(header.data_offset_bytes).begin());
  return encoded;
}

} // namespace oxygen::content::import
