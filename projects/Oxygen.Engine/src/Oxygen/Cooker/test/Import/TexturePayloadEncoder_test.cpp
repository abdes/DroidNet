//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/TexturePayloadEncoder.cpp

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <limits>
#include <span>
#include <stdexcept>
#include <utility>
#include <vector>

#include <Oxygen/Cooker/Import/Internal/TexturePayloadEncoder.h>
#include <Oxygen/Cooker/Import/TexturePackingPolicy.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Serio/ByteReader.h>
#include <Oxygen/Testing/GTest.h>

namespace {

namespace render = oxygen::data::pak::render;
using oxygen::content::import::D3D12PackingPolicy;
using oxygen::content::import::EncodeTexturePayload;
using oxygen::content::import::ITexturePackingPolicy;
using oxygen::content::import::SubresourceLayout;
using oxygen::content::import::TightPackedPolicy;

constexpr auto kTexel = std::byte { 0x7FU };

//! Two subresources of eight and four bytes, one after the other.
constexpr auto kLayouts = std::array {
  SubresourceLayout { .offset = 0U, .row_pitch = 4U, .size_bytes = 8U },
  SubresourceLayout { .offset = 8U, .row_pitch = 4U, .size_bytes = 4U },
};

//! The policies place the data after the layouts at their own alignment;
//! the header says where, and the bytes between are zero.
NOLINT_TEST(TexturePayloadEncoderTest, DataFollowsTheLayoutsAtThePolicysOffset)
{
  const auto data = std::vector(12U, kTexel);
  constexpr auto kLayoutsAt = sizeof(render::TexturePayloadHeader);
  constexpr auto kLayoutsEnd
    = kLayoutsAt + (kLayouts.size() * sizeof(render::SubresourceLayout));

  for (const ITexturePackingPolicy& policy :
    std::initializer_list<std::reference_wrapper<const ITexturePackingPolicy>> {
      D3D12PackingPolicy::Instance(),
      TightPackedPolicy::Instance(),
    }) {
    SCOPED_TRACE(policy.Id());

    const auto encoded = EncodeTexturePayload(policy, kLayouts, data);

    const auto payload = std::span { encoded.bytes };
    const auto header
      = oxygen::serio::CopyAt<render::TexturePayloadHeader>(payload);
    ASSERT_HAS_VALUE(header);
    EXPECT_EQ(header->magic, render::kTexturePayloadMagic);
    EXPECT_EQ(header->packing_policy, std::to_underlying(policy.PakId()));
    EXPECT_EQ(header->subresource_count, kLayouts.size());
    EXPECT_EQ(header->total_payload_size, payload.size());
    EXPECT_EQ(header->layouts_offset_bytes, kLayoutsAt);
    EXPECT_EQ(
      header->data_offset_bytes, policy.AlignSubresourceOffset(kLayoutsEnd));
    ASSERT_EQ(payload.size(), header->data_offset_bytes + data.size());

    const auto second
      = oxygen::serio::CopyAt<render::SubresourceLayout>(payload,
        oxygen::serio::ByteOffset {
          kLayoutsAt + sizeof(render::SubresourceLayout) });
    ASSERT_HAS_VALUE(second);
    EXPECT_EQ(second->offset_bytes, 8U);
    EXPECT_EQ(second->row_pitch_bytes, 4U);
    EXPECT_EQ(second->size_bytes, 4U);
    EXPECT_EQ(encoded.layouts.size(), kLayouts.size());

    const auto gap
      = payload.subspan(kLayoutsEnd, header->data_offset_bytes - kLayoutsEnd);
    EXPECT_TRUE(std::ranges::all_of(gap,
      [](const std::byte value) -> bool { return value == std::byte {}; }));
    EXPECT_TRUE(
      std::ranges::equal(payload.subspan(header->data_offset_bytes), data));
  }
}

//! Data that is not what the layouts cover is a producer's mistake.
NOLINT_TEST(TexturePayloadEncoderTest, RefusesDataItsLayoutsDoNotCover)
{
  const auto& policy = TightPackedPolicy::Instance();

  EXPECT_THROW(static_cast<void>(EncodeTexturePayload(
                 policy, kLayouts, std::vector(11U, kTexel))),
    std::invalid_argument);
  EXPECT_THROW(static_cast<void>(EncodeTexturePayload(
                 policy, kLayouts, std::vector(13U, kTexel))),
    std::invalid_argument);
}

//! The format records a pitch in 32 bits and counts subresources in 16.
NOLINT_TEST(TexturePayloadEncoderTest, RefusesWhatItsFieldsCannotRecord)
{
  const auto& policy = TightPackedPolicy::Instance();
  constexpr auto kWide = std::array {
    SubresourceLayout {
      .row_pitch = uint64_t { std::numeric_limits<uint32_t>::max() } + 1U,
      .size_bytes = 4U,
    },
  };
  const auto many = std::vector<SubresourceLayout>(
    size_t { std::numeric_limits<uint16_t>::max() } + 1U);

  EXPECT_THROW(static_cast<void>(
                 EncodeTexturePayload(policy, kWide, std::vector(4U, kTexel))),
    std::length_error);
  EXPECT_THROW(static_cast<void>(EncodeTexturePayload(policy, many, {})),
    std::length_error);
}

} // namespace
