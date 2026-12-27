//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Base/Sha256.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Cooker/testing/TextureBuilder.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Data/TextureResource.h>
#include <Oxygen/Serio/ByteBuffer.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::Format;
using oxygen::TextureType;
using oxygen::cooker::testing::BuildRefusal;
using oxygen::cooker::testing::DescriptorRefused;
using oxygen::cooker::testing::TextureBuilder;
using oxygen::data::CookedDefect;
using oxygen::data::TextureResource;
using oxygen::data::pak::render::TexturePackingPolicyId;

//! Where a subresource lies in the data region, and how its rows are laid
//! out.
struct Layout final {
  uint32_t offset = 0U;
  uint32_t row_pitch = 0U;
  uint32_t size = 0U;

  auto operator==(const Layout&) const -> bool = default;
};

struct TextureCase final {
  std::string name;
  TextureType type = TextureType::kTexture2D;
  Format format = Format::kRGBA8UNorm;
  TextureBuilder::Extent size {};
  uint16_t layers = 1U;
  uint16_t mips = 1U;
  TexturePackingPolicyId policy = TexturePackingPolicyId::kTightPacked;
  //! The layout of each subresource, every mip of a layer before the next
  //! layer.
  std::vector<Layout> layouts;
};

auto CaseName(const ::testing::TestParamInfo<TextureCase>& info) -> std::string
{
  return info.param.name;
}

class TextureBuilderRoundTripTest
  : public ::testing::TestWithParam<TextureCase> { };

//! The product reads back the texture a test describes, laid out by its
//! packing policy, each data byte holding its offset.
NOLINT_TEST_P(TextureBuilderRoundTripTest, ReadsBack)
{
  // Arrange
  const auto& test = GetParam();
  const auto texture = TextureBuilder {}
                         .Type(test.type)
                         .PixelFormat(test.format)
                         .Size(test.size)
                         .Layers(test.layers)
                         .Mips(test.mips)
                         .Policy(test.policy);

  // Act
  const auto payload = texture.Payload();
  auto buffer = oxygen::serio::ByteBuffer::CopyOf(payload);
  ASSERT_HAS_VALUE(buffer);
  const auto read
    = TextureResource(texture.Record(payload), std::move(*buffer));

  // Assert
  EXPECT_EQ(read.GetTextureType(), test.type);
  EXPECT_EQ(read.GetFormat(), test.format);
  EXPECT_EQ(read.GetWidth(), test.size.width);
  EXPECT_EQ(read.GetHeight(), test.size.height);
  EXPECT_EQ(read.GetDepth(), test.size.depth);
  EXPECT_EQ(read.GetArrayLayers(), test.layers);
  EXPECT_EQ(read.GetMipCount(), test.mips);
  EXPECT_EQ(read.GetContentHash(), oxygen::base::ComputeSha256(payload));
  EXPECT_EQ(
    read.GetPayloadHeader().packing_policy, std::to_underlying(test.policy));
  auto layouts = std::vector<Layout> {};
  std::ranges::transform(read.GetSubresourceLayouts(),
    std::back_inserter(layouts), [](const auto& layout) -> Layout {
      return {
        .offset = layout.offset_bytes,
        .row_pitch = layout.row_pitch_bytes,
        .size = layout.size_bytes,
      };
    });
  EXPECT_EQ(layouts, test.layouts);
  const auto& last = test.layouts.back();
  ASSERT_EQ(read.GetDataSize(), size_t { last.offset } + last.size);
  auto offset = uint8_t { 0U };
  EXPECT_TRUE(std::ranges::all_of(read.GetData(),
    [&offset](const uint8_t byte) -> bool { return byte == offset++; }));
}

// The expected layouts are worked out by hand: tight rows are as wide as
// their texels and start on 4 bytes; D3D12 rows are padded to 256 bytes and
// their subresources start on 512.
INSTANTIATE_TEST_SUITE_P(Textures, TextureBuilderRoundTripTest,
  ::testing::Values(
    TextureCase {
      .name = "Tight2D",
      .size = { .width = 4U, .height = 2U },
      .layouts = { { .offset = 0U, .row_pitch = 16U, .size = 32U }, },
    },
    TextureCase {
      .name = "D3D122D",
      .size = { .width = 4U, .height = 2U },
      .policy = TexturePackingPolicyId::kD3D12,
      .layouts = { { .offset = 0U, .row_pitch = 256U, .size = 512U }, },
    },
    TextureCase {
      .name = "TightMips",
      .size = { .width = 4U, .height = 4U },
      .mips = 3U,
      .layouts = {
        { .offset = 0U, .row_pitch = 16U, .size = 64U },
        { .offset = 64U, .row_pitch = 8U, .size = 16U },
        { .offset = 80U, .row_pitch = 4U, .size = 4U },
      },
    },
    TextureCase {
      .name = "D3D12Mips",
      .size = { .width = 4U, .height = 4U },
      .mips = 3U,
      .policy = TexturePackingPolicyId::kD3D12,
      .layouts = {
        { .offset = 0U, .row_pitch = 256U, .size = 1024U },
        { .offset = 1024U, .row_pitch = 256U, .size = 512U },
        { .offset = 1536U, .row_pitch = 256U, .size = 256U },
      },
    },
    TextureCase {
      .name = "TightCube",
      .type = TextureType::kTextureCube,
      .size = { .width = 2U, .height = 2U },
      .layers = 6U,
      .layouts = {
        { .offset = 0U, .row_pitch = 8U, .size = 16U },
        { .offset = 16U, .row_pitch = 8U, .size = 16U },
        { .offset = 32U, .row_pitch = 8U, .size = 16U },
        { .offset = 48U, .row_pitch = 8U, .size = 16U },
        { .offset = 64U, .row_pitch = 8U, .size = 16U },
        { .offset = 80U, .row_pitch = 8U, .size = 16U },
      },
    },
    TextureCase {
      .name = "D3D12Cube",
      .type = TextureType::kTextureCube,
      .size = { .width = 1U, .height = 1U },
      .layers = 6U,
      .policy = TexturePackingPolicyId::kD3D12,
      .layouts = {
        { .offset = 0U, .row_pitch = 256U, .size = 256U },
        { .offset = 512U, .row_pitch = 256U, .size = 256U },
        { .offset = 1024U, .row_pitch = 256U, .size = 256U },
        { .offset = 1536U, .row_pitch = 256U, .size = 256U },
        { .offset = 2048U, .row_pitch = 256U, .size = 256U },
        { .offset = 2560U, .row_pitch = 256U, .size = 256U },
      },
    },
    TextureCase {
      .name = "ArrayMipsAreLayerMajor",
      .type = TextureType::kTexture2DArray,
      .size = { .width = 2U, .height = 2U },
      .layers = 2U,
      .mips = 2U,
      .layouts = {
        { .offset = 0U, .row_pitch = 8U, .size = 16U },
        { .offset = 16U, .row_pitch = 4U, .size = 4U },
        { .offset = 20U, .row_pitch = 8U, .size = 16U },
        { .offset = 36U, .row_pitch = 4U, .size = 4U },
      },
    },
    TextureCase {
      .name = "VolumeHoldsItsSlices",
      .type = TextureType::kTexture3D,
      .size = { .width = 2U, .height = 2U, .depth = 2U },
      .layouts = { { .offset = 0U, .row_pitch = 8U, .size = 32U }, },
    },
    TextureCase {
      .name = "BlocksOfACompressedFormat",
      .format = Format::kBC1UNorm,
      .size = { .width = 8U, .height = 8U },
      .layouts = { { .offset = 0U, .row_pitch = 16U, .size = 32U }, },
    }),
  CaseName);

struct RefusedTexture final {
  std::string name;
  TextureBuilder texture;
  CookedDefect defect = CookedDefect::kInvalidValue;
};

auto RefusedName(const ::testing::TestParamInfo<RefusedTexture>& info)
  -> std::string
{
  return info.param.name;
}

class TextureBuilderRefusalTest
  : public ::testing::TestWithParam<RefusedTexture> { };

//! A texture the loader refuses is refused where its payload is built.
NOLINT_TEST_P(TextureBuilderRefusalTest, RefusesWhatTheLoaderRefuses)
{
  const auto& test = GetParam();

  EXPECT_EQ(BuildRefusal([&test] -> auto { return test.texture.Payload(); }),
    DescriptorRefused::Code(test.defect));
}

INSTANTIATE_TEST_SUITE_P(Textures, TextureBuilderRefusalTest,
  ::testing::Values(
    RefusedTexture {
      .name = "NoWidth",
      .texture = TextureBuilder {}.Size({ .width = 0U, .height = 4U }),
      .defect = CookedDefect::kInvalidValue,
    },
    RefusedTexture {
      .name = "NoLayers",
      .texture = TextureBuilder {}.Layers(0U),
      .defect = CookedDefect::kInvalidValue,
    },
    RefusedTexture {
      .name = "NoMips",
      .texture = TextureBuilder {}.Mips(0U),
      .defect = CookedDefect::kInvalidValue,
    },
    RefusedTexture {
      .name = "MipsPastTheChain",
      .texture = TextureBuilder {}.Size({ .width = 4U, .height = 4U }).Mips(4U),
      .defect = CookedDefect::kInvalidValue,
    },
    RefusedTexture {
      .name = "CubeOfOneLayer",
      .texture = TextureBuilder {}
        .Type(TextureType::kTextureCube)
        .Size({ .width = 4U, .height = 4U }),
      .defect = CookedDefect::kInconsistent,
    },
    RefusedTexture {
      .name = "CubeOfOblongFaces",
      .texture = TextureBuilder {}
        .Type(TextureType::kTextureCube)
        .Size({ .width = 4U, .height = 2U })
        .Layers(6U),
      .defect = CookedDefect::kInconsistent,
    },
    RefusedTexture {
      .name = "LayersOfAPlainTexture",
      .texture = TextureBuilder {}.Layers(2U),
      .defect = CookedDefect::kInconsistent,
    },
    RefusedTexture {
      .name = "DepthOfAFlatTexture",
      .texture = TextureBuilder {}.Size({ .depth = 2U }),
      .defect = CookedDefect::kInconsistent,
    }),
  RefusedName);

} // namespace
