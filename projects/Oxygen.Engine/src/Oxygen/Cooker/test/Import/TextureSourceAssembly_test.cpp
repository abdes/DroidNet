//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/TextureSourceAssembly.cpp

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Cooker/Import/ScratchImage.h>
#include <Oxygen/Cooker/Import/TextureImportError.h>
#include <Oxygen/Cooker/Import/TextureImportTypes.h>
#include <Oxygen/Cooker/Import/TextureSourceAssembly.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Serio/ByteBuffer.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::Format;
using oxygen::kCubeFaceCount;
using oxygen::TextureType;
using oxygen::content::import::AssembleCubeFromFaces;
using oxygen::content::import::AssembleTexture;
using oxygen::content::import::ConvertEquirectangularToCube;
using oxygen::content::import::CubeFace;
using oxygen::content::import::CubeMapImageLayout;
using oxygen::content::import::EquirectToCubeOptions;
using oxygen::content::import::ExtractCubeFacesFromLayout;
using oxygen::content::import::MipFilter;
using oxygen::content::import::ScratchImage;
using oxygen::content::import::SubresourceId;
using oxygen::content::import::TextureImportError;
using oxygen::content::import::TextureSource;
using oxygen::content::import::TextureSourceSet;
using oxygen::content::import::to_string;

namespace {

//! A buffer holding `bytes`.
[[nodiscard]] auto MakeBuffer(const std::initializer_list<std::byte> bytes)
  -> oxygen::serio::ByteBuffer
{
  return oxygen::serio::ByteBuffer::CopyOf(
    std::span<const std::byte>(bytes.begin(), bytes.size()))
    .value();
}

//=== CubeFace Tests
//===----------------------------------------------------===//

//! to_string returns the expected string for all cube face values.
NOLINT_TEST(TextureSourceAssemblyTest, ToStringReturnsExpectedStrings)
{
  EXPECT_STREQ(to_string(CubeFace::kPositiveX), "PositiveX");
  EXPECT_STREQ(to_string(CubeFace::kNegativeX), "NegativeX");
  EXPECT_STREQ(to_string(CubeFace::kPositiveY), "PositiveY");
  EXPECT_STREQ(to_string(CubeFace::kNegativeY), "NegativeY");
  EXPECT_STREQ(to_string(CubeFace::kPositiveZ), "PositiveZ");
  EXPECT_STREQ(to_string(CubeFace::kNegativeZ), "NegativeZ");
}

//! CubeFace enum values match D3D12/Vulkan face ordering (0-5).
NOLINT_TEST(TextureSourceAssemblyTest, EnumValuesMatchExpectedOrdering)
{
  EXPECT_EQ(static_cast<uint8_t>(CubeFace::kPositiveX), 0);
  EXPECT_EQ(static_cast<uint8_t>(CubeFace::kNegativeX), 1);
  EXPECT_EQ(static_cast<uint8_t>(CubeFace::kPositiveY), 2);
  EXPECT_EQ(static_cast<uint8_t>(CubeFace::kNegativeY), 3);
  EXPECT_EQ(static_cast<uint8_t>(CubeFace::kPositiveZ), 4);
  EXPECT_EQ(static_cast<uint8_t>(CubeFace::kNegativeZ), 5);
}

//! kCubeFaceCount constant equals 6.
NOLINT_TEST(TextureSourceAssemblyTest, CubeFaceCountIsSix)
{
  EXPECT_EQ(kCubeFaceCount, 6U);
}

//=== SubresourceId Tests
//===-----------------------------------------------===//

//! Default-constructed SubresourceId has all fields zero.
NOLINT_TEST(TextureSourceAssemblyTest, DefaultConstructionAllFieldsZero)
{
  const SubresourceId id {};

  EXPECT_EQ(id.array_layer, 0);
  EXPECT_EQ(id.mip_level, 0);
  EXPECT_EQ(id.depth_slice, 0);
}

//! SubresourceId equality comparison works correctly.
NOLINT_TEST(TextureSourceAssemblyTest, EqualityComparesAllFields)
{
  const SubresourceId id1 {
    .array_layer = 1,
    .mip_level = 2,
    .depth_slice = 3,
  };
  const SubresourceId id2 {
    .array_layer = 1,
    .mip_level = 2,
    .depth_slice = 3,
  };
  const SubresourceId id3 {
    .array_layer = 0,
    .mip_level = 2,
    .depth_slice = 3,
  };

  EXPECT_EQ(id1, id2);
  EXPECT_NE(id1, id3);
}

//=== TextureSourceSet Basic Tests
//===--------------------------------------===//

//! Default-constructed TextureSourceSet is empty.
NOLINT_TEST(TextureSourceAssemblyTest, DefaultConstructionIsEmpty)
{
  const TextureSourceSet set;

  EXPECT_TRUE(set.IsEmpty());
  EXPECT_EQ(set.Count(), 0);
  EXPECT_TRUE(set.Sources().empty());
}

//! Add() adds a source to the set.
NOLINT_TEST(TextureSourceAssemblyTest, AddAddsSource)
{
  TextureSourceSet set;

  set.Add(TextureSource {
    .bytes = MakeBuffer({ std::byte { 0x01 }, std::byte { 0x02 } }),
    .subresource = SubresourceId { .array_layer = 1, .mip_level = 2 },
    .source_id = "test.png",
  });

  EXPECT_FALSE(set.IsEmpty());
  EXPECT_EQ(set.Count(), 1);
}

//! Clear() removes all sources.
NOLINT_TEST(TextureSourceAssemblyTest, ClearRemovesAllSources)
{
  TextureSourceSet set;
  set.Add(TextureSource {
    .bytes = MakeBuffer({ std::byte { 0x01 } }),
    .subresource = {},
    .source_id = "test.png",
  });
  ASSERT_FALSE(set.IsEmpty());

  set.Clear();

  EXPECT_TRUE(set.IsEmpty());
  EXPECT_EQ(set.Count(), 0);
}

//! GetSource() returns the source at the given index.
NOLINT_TEST(TextureSourceAssemblyTest, GetSourceReturnsCorrectSource)
{
  TextureSourceSet set;
  set.Add(TextureSource {
    .bytes = MakeBuffer({ std::byte { 0xAA } }),
    .subresource = SubresourceId { .array_layer = 5 },
    .source_id = "first.png",
  });
  set.Add(TextureSource {
    .bytes = MakeBuffer({ std::byte { 0xBB } }),
    .subresource = SubresourceId { .array_layer = 7 },
    .source_id = "second.png",
  });

  const auto& source0 = set.GetSource(0);
  const auto& source1 = set.GetSource(1);

  EXPECT_EQ(source0.source_id, "first.png");
  EXPECT_EQ(source0.subresource.array_layer, 5);
  EXPECT_EQ(source1.source_id, "second.png");
  EXPECT_EQ(source1.subresource.array_layer, 7);
}

//! GetSource() throws when index is out of range.
NOLINT_TEST(TextureSourceAssemblyTest, GetSourceThrowsOnOutOfRange)
{
  const TextureSourceSet set;

  EXPECT_THROW((void)set.GetSource(0), std::out_of_range);
}

//=== TextureSourceSet Array Layer Tests
//===---------------------------------===//

//! AddArrayLayer() sets correct subresource fields.
NOLINT_TEST(TextureSourceAssemblyTest, AddArrayLayerSetsCorrectFields)
{
  TextureSourceSet set;

  set.AddArrayLayer(3, MakeBuffer({ std::byte { 0x01 } }), "layer3.png");

  const auto& source = set.GetSource(0);
  EXPECT_EQ(source.subresource.array_layer, 3);
  EXPECT_EQ(source.subresource.mip_level, 0);
  EXPECT_EQ(source.subresource.depth_slice, 0);
  EXPECT_EQ(source.source_id, "layer3.png");
}

//! Multiple AddArrayLayer() calls create separate sources.
NOLINT_TEST(TextureSourceAssemblyTest, AddArrayLayerMultipleLayers)
{
  TextureSourceSet set;

  set.AddArrayLayer(0, MakeBuffer({ std::byte { 0x00 } }), "layer0.png");
  set.AddArrayLayer(1, MakeBuffer({ std::byte { 0x01 } }), "layer1.png");
  set.AddArrayLayer(2, MakeBuffer({ std::byte { 0x02 } }), "layer2.png");

  ASSERT_EQ(set.Count(), 3);
  EXPECT_EQ(set.GetSource(0).subresource.array_layer, 0);
  EXPECT_EQ(set.GetSource(1).subresource.array_layer, 1);
  EXPECT_EQ(set.GetSource(2).subresource.array_layer, 2);
}

//=== TextureSourceSet Cube Face Tests
//===----------------------------------===//

//! AddCubeFace() maps face to correct array layer index.
NOLINT_TEST(TextureSourceAssemblyTest, AddCubeFaceMapsToArrayLayer)
{
  TextureSourceSet set;

  set.AddCubeFace(
    CubeFace::kPositiveX, MakeBuffer({ std::byte { 0x00 } }), "px.hdr");
  set.AddCubeFace(
    CubeFace::kNegativeZ, MakeBuffer({ std::byte { 0x05 } }), "nz.hdr");

  EXPECT_EQ(set.GetSource(0).subresource.array_layer, 0); // kPositiveX = 0
  EXPECT_EQ(set.GetSource(1).subresource.array_layer, 5); // kNegativeZ = 5
}

//! AddCubeFace() for all 6 faces creates correct mapping.
NOLINT_TEST(TextureSourceAssemblyTest, AddAllFacesCreatesCompleteCube)
{
  TextureSourceSet set;

  set.AddCubeFace(
    CubeFace::kPositiveX, MakeBuffer({ std::byte { 0x00 } }), "px.hdr");
  set.AddCubeFace(
    CubeFace::kNegativeX, MakeBuffer({ std::byte { 0x01 } }), "nx.hdr");
  set.AddCubeFace(
    CubeFace::kPositiveY, MakeBuffer({ std::byte { 0x02 } }), "py.hdr");
  set.AddCubeFace(
    CubeFace::kNegativeY, MakeBuffer({ std::byte { 0x03 } }), "ny.hdr");
  set.AddCubeFace(
    CubeFace::kPositiveZ, MakeBuffer({ std::byte { 0x04 } }), "pz.hdr");
  set.AddCubeFace(
    CubeFace::kNegativeZ, MakeBuffer({ std::byte { 0x05 } }), "nz.hdr");

  ASSERT_EQ(set.Count(), 6);
  for (size_t i = 0; i < 6; ++i) {
    EXPECT_EQ(set.GetSource(i).subresource.array_layer, i);
  }
}

//=== TextureSourceSet Depth Slice Tests
//===---------------------------------===//

//! AddDepthSlice() sets correct subresource fields.
NOLINT_TEST(TextureSourceAssemblyTest, AddDepthSliceSetsCorrectFields)
{
  TextureSourceSet set;

  set.AddDepthSlice(7, MakeBuffer({ std::byte { 0x07 } }), "slice7.png");

  const auto& source = set.GetSource(0);
  EXPECT_EQ(source.subresource.array_layer, 0);
  EXPECT_EQ(source.subresource.mip_level, 0);
  EXPECT_EQ(source.subresource.depth_slice, 7);
  EXPECT_EQ(source.source_id, "slice7.png");
}

//! Multiple AddDepthSlice() calls create separate sources.
NOLINT_TEST(TextureSourceAssemblyTest, AddDepthSliceMultipleSlices)
{
  TextureSourceSet set;

  for (uint16_t i = 0; i < 16; ++i) {
    set.AddDepthSlice(i, MakeBuffer({ static_cast<std::byte>(i) }),
      "slice" + std::to_string(i) + ".png");
  }

  ASSERT_EQ(set.Count(), 16);
  for (size_t i = 0; i < 16; ++i) {
    EXPECT_EQ(set.GetSource(i).subresource.depth_slice, i);
  }
}

//=== TextureSourceSet Mip Level Tests
//===----------------------------------===//

//! AddMipLevel() sets correct subresource fields.
NOLINT_TEST(TextureSourceAssemblyTest, AddMipLevelSetsCorrectFields)
{
  TextureSourceSet set;

  set.AddMipLevel(2, 3, MakeBuffer({ std::byte { 0x23 } }), "layer2_mip3.png");

  const auto& source = set.GetSource(0);
  EXPECT_EQ(source.subresource.array_layer, 2);
  EXPECT_EQ(source.subresource.mip_level, 3);
  EXPECT_EQ(source.subresource.depth_slice, 0);
  EXPECT_EQ(source.source_id, "layer2_mip3.png");
}

//! AddMipLevel() supports pre-authored mip chains.
NOLINT_TEST(TextureSourceAssemblyTest, AddMipLevelFullMipChain)
{
  TextureSourceSet set;

  // Add mip chain for a single array layer
  set.AddMipLevel(0, 0, MakeBuffer({ std::byte { 0x00 } }), "mip0.png");
  set.AddMipLevel(0, 1, MakeBuffer({ std::byte { 0x01 } }), "mip1.png");
  set.AddMipLevel(0, 2, MakeBuffer({ std::byte { 0x02 } }), "mip2.png");
  set.AddMipLevel(0, 3, MakeBuffer({ std::byte { 0x03 } }), "mip3.png");

  ASSERT_EQ(set.Count(), 4);
  for (size_t i = 0; i < 4; ++i) {
    EXPECT_EQ(set.GetSource(i).subresource.array_layer, 0);
    EXPECT_EQ(set.GetSource(i).subresource.mip_level, i);
  }
}

//=== TextureSourceSet Sources() Tests
//===----------------------------------===//

//! Sources() returns a span over all added sources.
NOLINT_TEST(TextureSourceAssemblyTest, SourcesReturnsAllSources)
{
  TextureSourceSet set;
  set.AddArrayLayer(0, MakeBuffer({ std::byte { 0x00 } }), "a.png");
  set.AddArrayLayer(1, MakeBuffer({ std::byte { 0x01 } }), "b.png");
  set.AddArrayLayer(2, MakeBuffer({ std::byte { 0x02 } }), "c.png");

  const auto sources = set.Sources();

  ASSERT_EQ(sources.size(), 3U);
  EXPECT_EQ(sources[0].source_id, "a.png");
  EXPECT_EQ(sources[1].source_id, "b.png");
  EXPECT_EQ(sources[2].source_id, "c.png");
}

//=== EquirectToCubeOptions Tests
//===---------------------------------------===//

//! Default EquirectToCubeOptions has expected values.
NOLINT_TEST(TextureSourceAssemblyTest, DefaultsToFaceSize512AndKaiserFilter)
{
  const EquirectToCubeOptions options {};

  EXPECT_EQ(options.face_size, 512);
  EXPECT_EQ(options.sample_filter, MipFilter::kKaiser);
}

//=== AssembleCubeFromFaces Tests
//===-----------------------------------------===//

//! Create a simple 2x2 RGBA8 test face with a unique color.
auto MakeTestFace(uint8_t color_value) -> ScratchImage
{
  constexpr uint32_t kWidth = 2;
  constexpr uint32_t kHeight = 2;
  constexpr uint32_t kBytesPerPixel = 4;
  constexpr uint32_t kRowPitch = kWidth * kBytesPerPixel;
  std::vector<std::byte> data(
    static_cast<size_t>(kWidth) * kHeight * kBytesPerPixel,
    std::byte { color_value });
  return ScratchImage::CreateFromData(
    kWidth, kHeight, Format::kRGBA8UNorm, kRowPitch, std::move(data));
}

//! AssembleCubeFromFaces with valid faces creates a cube map.
NOLINT_TEST(TextureSourceAssemblyTest, ValidFacesCreatesCubeMap)
{
  std::array<ScratchImage, 6> faces = {
    MakeTestFace(0x00),
    MakeTestFace(0x11),
    MakeTestFace(0x22),
    MakeTestFace(0x33),
    MakeTestFace(0x44),
    MakeTestFace(0x55),
  };

  auto result = AssembleCubeFromFaces(faces);

  ASSERT_HAS_VALUE(result);
  EXPECT_TRUE(result->IsValid());
  const auto& meta = result->Meta();
  EXPECT_EQ(meta.width, 2);
  EXPECT_EQ(meta.height, 2);
  EXPECT_EQ(meta.array_layers, 6);
  EXPECT_EQ(meta.texture_type, TextureType::kTextureCube);
}

//! Stored +X takes authored -X and the reverse; the other faces keep their
//! layer (`space::environment`: authored faces are stored reflected across
//! cube-space x = 0).
NOLINT_TEST(TextureSourceAssemblyTest, StoresAuthoredXFacesSwapped)
{
  // Each face has unique pixel data
  std::array<ScratchImage, 6> faces = {
    MakeTestFace(0x10),
    MakeTestFace(0x20),
    MakeTestFace(0x30),
    MakeTestFace(0x40),
    MakeTestFace(0x50),
    MakeTestFace(0x60),
  };

  auto result = AssembleCubeFromFaces(faces);
  ASSERT_HAS_VALUE(result);

  constexpr std::array<uint8_t, kCubeFaceCount> kExpected {
    0x20,
    0x10,
    0x30,
    0x40,
    0x50,
    0x60,
  };
  for (uint16_t i = 0; i < kCubeFaceCount; ++i) {
    const auto image = result->GetImage(i, 0);
    EXPECT_EQ(static_cast<uint8_t>(image.pixels[0]), kExpected.at(i));
  }
}

//! The byte values of a test face's left and right columns.
struct TwoColumns final {
  uint8_t left { 0U };
  uint8_t right { 0U };
};

//! A 2x2 RGBA8 face whose columns hold `columns`.
auto MakeTwoColumnFace(const TwoColumns columns) -> ScratchImage
{
  constexpr uint32_t kSize = 2;
  constexpr uint32_t kBytesPerPixel = 4;
  std::vector<std::byte> data;
  for (uint32_t y = 0; y < kSize; ++y) {
    data.insert(data.end(), kBytesPerPixel, std::byte { columns.left });
    data.insert(data.end(), kBytesPerPixel, std::byte { columns.right });
  }
  return ScratchImage::CreateFromData(
    kSize, kSize, Format::kRGBA8UNorm, kSize * kBytesPerPixel, std::move(data));
}

//! A texel of a cube face, rows top first.
struct FaceTexel final {
  uint16_t face { 0U };
  uint32_t x { 0U };
  uint32_t y { 0U };
};

//! The first byte of an RGBA8 cube texel.
auto FaceByte(const ScratchImage& cube, const FaceTexel texel) -> uint8_t
{
  const auto view = cube.GetImage(texel.face, 0);
  return static_cast<uint8_t>(
    view.pixels[(static_cast<size_t>(texel.y) * view.row_pitch_bytes)
      + (static_cast<size_t>(texel.x) * 4U)]);
}

//! Every stored face is its authored face mirrored about the vertical axis:
//! the authored right column becomes the stored left column.
NOLINT_TEST(TextureSourceAssemblyTest, StoresAuthoredFacesMirrored)
{
  std::array<ScratchImage, 6> faces = {
    MakeTwoColumnFace({ .left = 0x10, .right = 0x11 }),
    MakeTwoColumnFace({ .left = 0x20, .right = 0x21 }),
    MakeTwoColumnFace({ .left = 0x30, .right = 0x31 }),
    MakeTwoColumnFace({ .left = 0x40, .right = 0x41 }),
    MakeTwoColumnFace({ .left = 0x50, .right = 0x51 }),
    MakeTwoColumnFace({ .left = 0x60, .right = 0x61 }),
  };

  auto result = AssembleCubeFromFaces(faces);

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(FaceByte(*result, { .face = 4, .x = 0, .y = 1 }), 0x51);
  EXPECT_EQ(FaceByte(*result, { .face = 4, .x = 1, .y = 1 }), 0x50);
  EXPECT_EQ(FaceByte(*result, { .face = 0, .x = 0, .y = 0 }), 0x21);
  EXPECT_EQ(FaceByte(*result, { .face = 1, .x = 1, .y = 0 }), 0x10);
}

//! A layout image stores its faces like `AssembleCubeFromFaces`: X faces
//! swapped, every face mirrored. The horizontal strip holds authored faces
//! +X, -X, +Y, -Y, +Z, -Z from left to right.
NOLINT_TEST(TextureSourceAssemblyTest, StoresLayoutFacesReflected)
{
  constexpr uint32_t kFace = 2;
  constexpr uint32_t kBytesPerPixel = 4;
  constexpr uint32_t kWidth = kFace * kCubeFaceCount;
  std::vector<std::byte> data;
  for (uint32_t y = 0; y < kFace; ++y) {
    for (uint32_t x = 0; x < kWidth; ++x) {
      const auto face = x / kFace;
      const auto value
        = static_cast<uint8_t>(((face + 1U) * 0x10U) + (x % kFace));
      data.insert(data.end(), kBytesPerPixel, std::byte { value });
    }
  }
  const auto strip = ScratchImage::CreateFromData(kWidth, kFace,
    Format::kRGBA8UNorm, kWidth * kBytesPerPixel, std::move(data));

  auto result
    = ExtractCubeFacesFromLayout(strip, CubeMapImageLayout::kHorizontalStrip);

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(FaceByte(*result, { .face = 0, .x = 0, .y = 0 }), 0x21);
  EXPECT_EQ(FaceByte(*result, { .face = 1, .x = 0, .y = 0 }), 0x11);
  EXPECT_EQ(FaceByte(*result, { .face = 4, .x = 0, .y = 1 }), 0x51);
  EXPECT_EQ(FaceByte(*result, { .face = 4, .x = 1, .y = 1 }), 0x50);
}

//! AssembleCubeFromFaces fails with invalid face.
NOLINT_TEST(TextureSourceAssemblyTest, InvalidFaceFails)
{
  // One invalid face
  std::array<ScratchImage, 6> faces = {
    MakeTestFace(0x00),
    MakeTestFace(0x11),
    MakeTestFace(0x22),
    ScratchImage {}, // Invalid face
    MakeTestFace(0x44),
    MakeTestFace(0x55),
  };

  auto result = AssembleCubeFromFaces(faces);

  EXPECT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kInvalidDimensions);
}

//! AssembleCubeFromFaces fails with non-square face.
NOLINT_TEST(TextureSourceAssemblyTest, NonSquareFaceFails)
{
  // Create a non-square face (4x2)
  constexpr uint32_t kWidth = 4;
  constexpr uint32_t kHeight = 2; // Non-square
  constexpr uint32_t kBytesPerPixel = 4;
  constexpr uint32_t kRowPitch = kWidth * kBytesPerPixel;
  std::vector<std::byte> data(
    static_cast<size_t>(kWidth) * kHeight * kBytesPerPixel);
  auto non_square = ScratchImage::CreateFromData(
    kWidth, kHeight, Format::kRGBA8UNorm, kRowPitch, std::move(data));

  std::array<ScratchImage, 6> faces = {
    std::move(non_square),
    MakeTestFace(0x11),
    MakeTestFace(0x22),
    MakeTestFace(0x33),
    MakeTestFace(0x44),
    MakeTestFace(0x55),
  };

  auto result = AssembleCubeFromFaces(faces);

  EXPECT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kInvalidDimensions);
}

//! AssembleCubeFromFaces fails with mismatched dimensions.
NOLINT_TEST(TextureSourceAssemblyTest, MismatchedDimensionsFails)
{
  // Create a larger face (4x4 vs 2x2)
  constexpr uint32_t kWidth = 4;
  constexpr uint32_t kHeight = 4;
  constexpr uint32_t kBytesPerPixel = 4;
  constexpr uint32_t kRowPitch = kWidth * kBytesPerPixel;
  std::vector<std::byte> large_data(
    static_cast<size_t>(kWidth) * kHeight * kBytesPerPixel);
  auto large_face = ScratchImage::CreateFromData(
    kWidth, kHeight, Format::kRGBA8UNorm, kRowPitch, std::move(large_data));

  std::array<ScratchImage, 6> faces = {
    MakeTestFace(0x00),
    std::move(large_face),
    MakeTestFace(0x22),
    MakeTestFace(0x33),
    MakeTestFace(0x44),
    MakeTestFace(0x55),
  };

  auto result = AssembleCubeFromFaces(faces);

  EXPECT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kDimensionMismatch);
}

//=== AssembleTexture Tests
//===-----------------------------------------------------------===//

//! A `width` x `height` image of `format` whose bytes are all `value`.
auto MakeSurface(const uint32_t width, const uint32_t height,
  const uint8_t value, const Format format = Format::kRGBA8UNorm)
  -> ScratchImage
{
  const auto texel_bytes = format == Format::kR8UNorm ? 1U : 4U;
  const auto row_pitch = width * texel_bytes;
  return ScratchImage::CreateFromData(width, height, format, row_pitch,
    std::vector<std::byte>(
      static_cast<size_t>(row_pitch) * height, std::byte { value }));
}

//! The subresource of layer `layer`, mip `mip` and slice `slice`.
constexpr auto At(const uint16_t layer, const uint16_t mip = 0,
  const uint16_t slice = 0) -> SubresourceId
{
  return SubresourceId {
    .array_layer = layer,
    .mip_level = mip,
    .depth_slice = slice,
  };
}

//! The first byte of `layer`'s `mip` in `image`.
auto FirstByteOf(const ScratchImage& image, const uint16_t layer,
  const uint16_t mip) -> std::byte
{
  return image.GetImage(layer, mip).pixels.front();
}

//! Two layers with an authored mip each assemble into one array, each image
//! in its subresource.
NOLINT_TEST(TextureSourceAssemblyTest, AssemblesArrayWithAuthoredMips)
{
  const auto images = std::array {
    MakeSurface(4, 4, 0x10),
    MakeSurface(2, 2, 0x11),
    MakeSurface(4, 4, 0x20),
    MakeSurface(2, 2, 0x21),
  };
  const auto at = std::array { At(0, 0), At(0, 1), At(1, 0), At(1, 1) };

  auto result = AssembleTexture(images, at, TextureType::kTexture2DArray);

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->Meta().texture_type, TextureType::kTexture2DArray);
  EXPECT_EQ(result->Meta().array_layers, 2U);
  EXPECT_EQ(result->Meta().mip_levels, 2U);
  EXPECT_EQ(FirstByteOf(*result, 0, 1), std::byte { 0x11 });
  EXPECT_EQ(FirstByteOf(*result, 1, 0), std::byte { 0x20 });
  EXPECT_EQ(FirstByteOf(*result, 1, 1), std::byte { 0x21 });
}

//! A 2D request given more than one layer is an array.
NOLINT_TEST(TextureSourceAssemblyTest, LayeredTexture2DBecomesArray)
{
  const auto images = std::array { MakeSurface(2, 2, 1), MakeSurface(2, 2, 2) };
  const auto at = std::array { At(0), At(1) };

  auto result = AssembleTexture(images, at, TextureType::kTexture2D);

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->Meta().texture_type, TextureType::kTexture2DArray);
}

//! Twelve faces make a cube array of two cubes.
NOLINT_TEST(TextureSourceAssemblyTest, AssemblesCubeArray)
{
  auto images = std::vector<ScratchImage> {};
  auto at = std::vector<SubresourceId> {};
  for (uint16_t layer = 0; layer < 2U * kCubeFaceCount; ++layer) {
    images.push_back(MakeSurface(2, 2, static_cast<uint8_t>(layer)));
    at.push_back(At(layer));
  }

  auto result = AssembleTexture(images, at, TextureType::kTextureCubeArray);

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->Meta().texture_type, TextureType::kTextureCubeArray);
  EXPECT_EQ(result->Meta().array_layers, 2U * kCubeFaceCount);
}

//! A cube array whose last cube lacks faces is refused.
NOLINT_TEST(TextureSourceAssemblyTest, PartialLastCubeIsRefused)
{
  auto images = std::vector<ScratchImage> {};
  auto at = std::vector<SubresourceId> {};
  for (uint16_t layer = 0; layer < kCubeFaceCount + 2U; ++layer) {
    images.push_back(MakeSurface(2, 2, 0));
    at.push_back(At(layer));
  }

  auto result = AssembleTexture(images, at, TextureType::kTextureCubeArray);

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kSubresourceMissing);
}

//! A volume's mip 1 holds half its slices: two 4x4 slices and one 2x2 mip.
NOLINT_TEST(TextureSourceAssemblyTest, AssemblesVolumeWithAuthoredMip)
{
  const auto images = std::array {
    MakeSurface(4, 4, 0x01),
    MakeSurface(4, 4, 0x02),
    MakeSurface(2, 2, 0x03),
  };
  const auto at = std::array { At(0, 0, 0), At(0, 0, 1), At(0, 1, 0) };

  auto result = AssembleTexture(images, at, TextureType::kTexture3D);

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->Meta().depth, 2U);
  EXPECT_EQ(result->Meta().mip_levels, 2U);
  const auto slice1
    = result->GetSlice({ .array_layer = 0, .mip_level = 0, .slice = 1 });
  EXPECT_EQ(slice1.pixels.front(), std::byte { 0x02 });
}

//! One-byte texels assemble like four-byte ones: a volume of R8 slices.
NOLINT_TEST(TextureSourceAssemblyTest, AssemblesSingleChannelVolume)
{
  const auto images = std::array {
    MakeSurface(3, 2, 0x07, Format::kR8UNorm),
    MakeSurface(3, 2, 0x08, Format::kR8UNorm),
  };
  const auto at = std::array { At(0, 0, 0), At(0, 0, 1) };

  auto result = AssembleTexture(images, at, TextureType::kTexture3D);

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->Meta().format, Format::kR8UNorm);
  const auto slice1
    = result->GetSlice({ .array_layer = 0, .mip_level = 0, .slice = 1 });
  EXPECT_EQ(slice1.pixels.back(), std::byte { 0x08 });
}

//! Each refusal of `AssembleTexture`, with the code it gives.
struct AssemblyRefusal final {
  const char* name;
  std::vector<ScratchImage> images;
  std::vector<SubresourceId> at;
  TextureType type;
  TextureImportError expected;
};

//! The assembly refusals, one per rule.
auto AssemblyRefusals() -> std::vector<AssemblyRefusal>
{
  auto refusals = std::vector<AssemblyRefusal> {};
  const auto add = [&](const char* name, std::vector<ScratchImage> images,
                     std::vector<SubresourceId> at, const TextureType type,
                     const TextureImportError expected) {
    refusals.push_back(AssemblyRefusal {
      .name = name,
      .images = std::move(images),
      .at = std::move(at),
      .type = type,
      .expected = expected,
    });
  };
  const auto two = [](ScratchImage a, ScratchImage b) {
    auto images = std::vector<ScratchImage> {};
    images.push_back(std::move(a));
    images.push_back(std::move(b));
    return images;
  };

  add("duplicate", two(MakeSurface(2, 2, 0), MakeSurface(2, 2, 0)),
    { At(0), At(0) }, TextureType::kTexture2DArray,
    TextureImportError::kSubresourceDuplicate);
  add("layer gap", two(MakeSurface(2, 2, 0), MakeSurface(2, 2, 0)),
    { At(0), At(2) }, TextureType::kTexture2DArray,
    TextureImportError::kSubresourceMissing);
  add("mip gap", two(MakeSurface(4, 4, 0), MakeSurface(1, 1, 0)),
    { At(0, 0), At(0, 2) }, TextureType::kTexture2D,
    TextureImportError::kSubresourceMissing);
  add("format",
    two(MakeSurface(2, 2, 0), MakeSurface(2, 2, 0, Format::kR8UNorm)),
    { At(0), At(1) }, TextureType::kTexture2DArray,
    TextureImportError::kSourceFormatMismatch);
  add("mip extent", two(MakeSurface(4, 4, 0), MakeSurface(4, 4, 0)),
    { At(0, 0), At(0, 1) }, TextureType::kTexture2D,
    TextureImportError::kDimensionMismatch);
  add("mips past the chain", two(MakeSurface(1, 1, 0), MakeSurface(1, 1, 0)),
    { At(0, 0), At(0, 1) }, TextureType::kTexture2D,
    TextureImportError::kInvalidMipPolicy);
  add("slice of a 2D", two(MakeSurface(2, 2, 0), MakeSurface(2, 2, 0)),
    { At(0, 0, 0), At(0, 0, 1) }, TextureType::kTexture2D,
    TextureImportError::kDepthInvalidFor2D);
  add("layer of a volume", two(MakeSurface(2, 2, 0), MakeSurface(2, 2, 0)),
    { At(0), At(1) }, TextureType::kTexture3D,
    TextureImportError::kArrayLayerCountInvalid);
  add("no mip 0", two(MakeSurface(2, 2, 0), MakeSurface(2, 2, 0)),
    { At(0, 1), At(1, 1) }, TextureType::kTexture2DArray,
    TextureImportError::kSubresourceMissing);

  auto two_cubes = std::vector<ScratchImage> {};
  auto twelve = std::vector<SubresourceId> {};
  for (uint16_t layer = 0; layer < 2U * kCubeFaceCount; ++layer) {
    two_cubes.push_back(MakeSurface(2, 2, 0));
    twelve.push_back(At(layer));
  }
  add("two cubes for one", std::move(two_cubes), std::move(twelve),
    TextureType::kTextureCube, TextureImportError::kArrayLayerCountInvalid);

  // An image of more than one surface is not a source subresource.
  auto mipped = ScratchImage::Create({
    .width = 2,
    .height = 2,
    .mip_levels = 2,
    .format = Format::kRGBA8UNorm,
  });
  auto mipped_face = std::vector<ScratchImage> {};
  mipped_face.push_back(std::move(mipped));
  add("mipped image", std::move(mipped_face), { At(0) },
    TextureType::kTexture2D, TextureImportError::kInvalidMipPolicy);
  return refusals;
}

//! Checks that `refusal` is refused with its code.
auto ExpectRefused(const AssemblyRefusal& refusal) -> void
{
  auto result = AssembleTexture(refusal.images, refusal.at, refusal.type);

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), refusal.expected);
}

//! Every assembly rule refuses with its own code.
NOLINT_TEST(TextureSourceAssemblyTest, RefusalsGiveTheirCodes)
{
  for (const auto& refusal : AssemblyRefusals()) {
    TRACE_GCHECK_F(ExpectRefused(refusal), refusal.name);
  }
}

//! A cube whose face 0 carries mips is refused like any other face.
NOLINT_TEST(TextureSourceAssemblyTest, MippedFirstFaceFails)
{
  std::array<ScratchImage, 6> faces = {
    ScratchImage::Create({
      .width = 2,
      .height = 2,
      .mip_levels = 2,
      .format = Format::kRGBA8UNorm,
    }),
    MakeTestFace(0x11),
    MakeTestFace(0x22),
    MakeTestFace(0x33),
    MakeTestFace(0x44),
    MakeTestFace(0x55),
  };

  auto result = AssembleCubeFromFaces(faces);

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kInvalidMipPolicy);
}

//=== ConvertEquirectangularToCube Tests
//===---------------------------------===//

//! Pixel dimensions of a test image.
struct ImageSize {
  uint32_t width;
  uint32_t height;
};

//! RGBA color of a solid test image.
struct Rgba {
  float r = 1.0F;
  float g = 0.5F;
  float b = 0.0F;
  float a = 1.0F;
};

//! Copy float values into a freshly allocated byte buffer.
auto FloatsToBytes(const std::span<const float> values)
  -> std::vector<std::byte>
{
  std::vector<std::byte> bytes(values.size_bytes());
  std::memcpy(bytes.data(), values.data(), values.size_bytes());
  return bytes;
}

//! Read the float at `float_index` of a byte buffer.
auto ReadFloat(const std::span<const std::byte> bytes, const size_t float_index)
  -> float
{
  float value = 0.0F;
  std::memcpy(
    &value, bytes.subspan(float_index * sizeof(value)).data(), sizeof(value));
  return value;
}

//! Create a test equirectangular image (2:1 aspect, RGBA32F).
auto MakeEquirect(const ImageSize size, const Rgba& color = {}) -> ScratchImage
{
  const size_t pixel_count = static_cast<size_t>(size.width) * size.height;
  std::vector<float> floats(pixel_count * 4);
  for (size_t i = 0; i < pixel_count; ++i) {
    floats[(i * 4) + 0] = color.r;
    floats[(i * 4) + 1] = color.g;
    floats[(i * 4) + 2] = color.b;
    floats[(i * 4) + 3] = color.a;
  }
  return ScratchImage::CreateFromData(size.width, size.height,
    Format::kRGBA32Float, size.width * 16, FloatsToBytes(floats));
}

//! Create a test equirectangular with gradient (longitude varies R, lat G).
auto MakeGradientEquirect(const uint32_t width, const uint32_t height)
  -> ScratchImage
{
  std::vector<float> floats(static_cast<size_t>(width) * height * 4);
  for (uint32_t y = 0; y < height; ++y) {
    for (uint32_t x = 0; x < width; ++x) {
      const size_t idx = ((static_cast<size_t>(y) * width) + x) * 4;
      // R = horizontal position (longitude)
      floats[idx + 0] = static_cast<float>(x) / static_cast<float>(width - 1);
      // G = vertical position (latitude)
      floats[idx + 1] = static_cast<float>(y) / static_cast<float>(height - 1);
      floats[idx + 2] = 0.0F;
      floats[idx + 3] = 1.0F;
    }
  }
  return ScratchImage::CreateFromData(
    width, height, Format::kRGBA32Float, width * 16, FloatsToBytes(floats));
}

//! Column and row of a texel, rows top first.
struct TexelCoord {
  uint32_t x;
  uint32_t y;
};

//! One channel of the texel at `texel` of a cube face.
auto CubeTexel(const ScratchImage& cube, const uint16_t face,
  const TexelCoord texel, const uint32_t channel) -> float
{
  const auto view = cube.GetImage(face, 0);
  const auto row
    = view.pixels.subspan(static_cast<size_t>(texel.y) * view.row_pitch_bytes);
  return ReadFloat(row, (static_cast<size_t>(texel.x) * 4U) + channel);
}

//! A panorama's centre (u = 0.5) is Oxygen's forward, -Y, which the cube holds
//! on hardware face +Z (index 4); u grows toward world -X
//! (`space::environment`), so world +X (hardware +X, index 0) holds u = 0.25;
//! its top row is Oxygen's up, +Z, on hardware face +Y (index 2). Faces keep
//! their rows top first, as the shaders sample them (CubemapGeometry.hlsli).
NOLINT_TEST(TextureSourceAssemblyTest, EquirectMapsOxygenAxesOntoHardwareFaces)
{
  constexpr uint32_t kFace = 32;
  auto equirect = MakeGradientEquirect(256, 128);
  const EquirectToCubeOptions options { .face_size = kFace };

  auto result = ConvertEquirectangularToCube(equirect, options);

  ASSERT_HAS_VALUE(result);
  const auto& cube = result.value();
  constexpr uint32_t kMid = kFace / 2;
  constexpr float kTolerance = 0.05F;
  // R holds the panorama's u, G its v.
  EXPECT_NEAR(CubeTexel(cube, 4, { kMid, kMid }, 0), 0.5F, kTolerance);
  EXPECT_NEAR(CubeTexel(cube, 4, { kMid, kMid }, 1), 0.5F, kTolerance);
  EXPECT_NEAR(CubeTexel(cube, 0, { kMid, kMid }, 0), 0.25F, kTolerance);
  EXPECT_NEAR(CubeTexel(cube, 1, { kMid, kMid }, 0), 0.75F, kTolerance);
  EXPECT_NEAR(CubeTexel(cube, 0, { kMid, kMid }, 1), 0.5F, kTolerance);
  EXPECT_LT(CubeTexel(cube, 2, { kMid, kMid }, 1), kTolerance);
  EXPECT_GT(CubeTexel(cube, 3, { kMid, kMid }, 1), 1.0F - kTolerance);
}

//! The panorama reads unmirrored from inside: on the forward face (index 4),
//! a viewer inside facing world -Y has world -X, the face's left column
//! (hardware -X), on their right, and that column holds the panorama's larger
//! u; the bottom row holds the larger v.
NOLINT_TEST(TextureSourceAssemblyTest, EquirectReadsUnmirroredFromInside)
{
  constexpr uint32_t kFace = 8;
  auto equirect = MakeGradientEquirect(256, 128);
  const EquirectToCubeOptions options { .face_size = kFace };

  auto result = ConvertEquirectangularToCube(equirect, options);

  ASSERT_HAS_VALUE(result);
  const auto& cube = result.value();
  constexpr uint32_t kMid = kFace / 2;
  EXPECT_GT(CubeTexel(cube, 4, { 0, kMid }, 0),
    CubeTexel(cube, 4, { kFace - 1, kMid }, 0));
  EXPECT_GT(CubeTexel(cube, 4, { kMid, kFace - 1 }, 1),
    CubeTexel(cube, 4, { kMid, 0 }, 1));
}

//! ConvertEquirectangularToCube creates valid cube map from valid input.
NOLINT_TEST(TextureSourceAssemblyTest, ValidInputCreatesCubeMap)
{
  auto equirect = MakeEquirect({ .width = 64, .height = 32 });
  EquirectToCubeOptions options { .face_size = 16 };

  auto result = ConvertEquirectangularToCube(equirect, options);

  ASSERT_HAS_VALUE(result);
  const auto& cube = result.value();
  EXPECT_TRUE(cube.IsValid());
  EXPECT_EQ(cube.Meta().texture_type, TextureType::kTextureCube);
  EXPECT_EQ(cube.Meta().width, 16);
  EXPECT_EQ(cube.Meta().height, 16);
  EXPECT_EQ(cube.Meta().array_layers, 6);
  EXPECT_EQ(cube.Meta().format, Format::kRGBA32Float);
}

//! ConvertEquirectangularToCube rejects invalid input image.
NOLINT_TEST(TextureSourceAssemblyTest, InvalidInputFails)
{
  const ScratchImage invalid {};
  const EquirectToCubeOptions options {};

  auto result = ConvertEquirectangularToCube(invalid, options);

  EXPECT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kDecodeFailed);
}

//! ConvertEquirectangularToCube rejects non-2:1 aspect ratio.
NOLINT_TEST(TextureSourceAssemblyTest, WrongAspectRatioFails)
{
  // 1:1 aspect ratio (square)
  auto square = MakeEquirect({ .width = 32, .height = 32 });
  const EquirectToCubeOptions options {};

  auto result = ConvertEquirectangularToCube(square, options);

  EXPECT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kInvalidDimensions);
}

//! An 8-bit panorama is not HDR: its cube stays 8-bit, each texel the
//! panorama's, so a cook neither tone-maps it nor stores it as float.
NOLINT_TEST(TextureSourceAssemblyTest, LdrPanoramaKeepsItsRange)
{
  constexpr auto kGrey = std::byte { 0x80 };
  auto rgba8 = ScratchImage::CreateFromData(64, 32, Format::kRGBA8UNorm, 64 * 4,
    std::vector<std::byte>(static_cast<size_t>(64) * 32 * 4, kGrey));
  const EquirectToCubeOptions options { .face_size = 4 };

  const auto result = ConvertEquirectangularToCube(rgba8, options);

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->Meta().format, Format::kRGBA8UNorm);
  EXPECT_EQ(result->Meta().array_layers, kCubeFaceCount);
  for (uint16_t face = 0; face < kCubeFaceCount; ++face) {
    for (const auto texel : result->GetImage(face, 0).pixels) {
      EXPECT_EQ(texel, kGrey) << "face " << face;
    }
  }
}

//! A 16-bit panorama is not HDR: its cube stays RGBA16UNorm, each texel the
//! panorama's at 16 bits, so a cook keeps its precision without tone-mapping.
NOLINT_TEST(TextureSourceAssemblyTest, SixteenBitPanoramaKeepsItsPrecision)
{
  // 0x1234: a grey 16 bits hold and 8 bits do not.
  constexpr auto kGrey = uint16_t { 0x1234 };
  auto words = std::vector<uint16_t>(static_cast<size_t>(64) * 32 * 4, kGrey);
  auto bytes = std::vector<std::byte>(words.size() * sizeof(uint16_t));
  std::memcpy(bytes.data(), words.data(), bytes.size());
  const auto rgba16 = ScratchImage::CreateFromData(
    64, 32, Format::kRGBA16UNorm, 64 * 8, std::move(bytes));
  const EquirectToCubeOptions options { .face_size = 4 };

  const auto result = ConvertEquirectangularToCube(rgba16, options);

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->Meta().format, Format::kRGBA16UNorm);
  for (uint16_t face = 0; face < kCubeFaceCount; ++face) {
    const auto pixels = result->GetImage(face, 0).pixels;
    auto texels = std::vector<uint16_t>(pixels.size() / sizeof(uint16_t));
    std::memcpy(texels.data(), pixels.data(), pixels.size());
    for (const auto texel : texels) {
      EXPECT_EQ(texel, kGrey) << "face " << face;
    }
  }
}

//! Rows are read at the panorama's pitch, not at its width.
NOLINT_TEST(TextureSourceAssemblyTest, PaddedRowsSampleLikeTightOnes)
{
  constexpr uint32_t kWidth = 64;
  constexpr uint32_t kHeight = 32;
  constexpr uint32_t kPitch = (kWidth * 16) + 64;
  constexpr auto kColor = std::array { 0.25F, 0.5F, 0.75F, 1.0F };
  constexpr auto kPadding = 100.0F;
  std::vector<float> floats(
    static_cast<size_t>(kPitch / 4) * kHeight, kPadding);
  for (uint32_t y = 0; y < kHeight; ++y) {
    for (uint32_t x = 0; x < kWidth; ++x) {
      const auto at = (static_cast<size_t>(y) * (kPitch / 4))
        + (static_cast<size_t>(x) * 4U);
      std::ranges::copy(
        kColor, floats.begin() + static_cast<std::ptrdiff_t>(at));
    }
  }
  const auto padded = ScratchImage::CreateFromData(
    kWidth, kHeight, Format::kRGBA32Float, kPitch, FloatsToBytes(floats));
  ASSERT_TRUE(padded.IsValid());

  const auto result = ConvertEquirectangularToCube(padded, { .face_size = 4 });

  ASSERT_HAS_VALUE(result);
  for (uint16_t face = 0; face < kCubeFaceCount; ++face) {
    for (uint32_t channel = 0; channel < 4; ++channel) {
      EXPECT_NEAR(
        CubeTexel(*result, face, { 1, 2 }, channel), kColor.at(channel), 1e-5F)
        << "face " << face << " channel " << channel;
    }
  }
}

//! A format other than RGBA8, RGBA16 or RGBA32Float is refused; a grey decode
//! is expanded by the caller first.
NOLINT_TEST(TextureSourceAssemblyTest, OtherFormatsAreUnsupported)
{
  auto grey = ScratchImage::CreateFromData(64, 32, Format::kR8UNorm, 64,
    std::vector<std::byte>(static_cast<size_t>(64) * 32));
  const EquirectToCubeOptions options {};

  const auto result = ConvertEquirectangularToCube(grey, options);

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kUnsupportedFormat);
}

//! ConvertEquirectangularToCube rejects zero face size.
NOLINT_TEST(TextureSourceAssemblyTest, ZeroFaceSizeFails)
{
  auto equirect = MakeEquirect({ .width = 64, .height = 32 });
  EquirectToCubeOptions options { .face_size = 0 };

  auto result = ConvertEquirectangularToCube(equirect, options);

  EXPECT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kInvalidDimensions);
}

//! A face size whose six float faces cannot fit one image is too large.
NOLINT_TEST(TextureSourceAssemblyTest, OversizedFaceSizeIsTooLarge)
{
  auto equirect = MakeEquirect({ .width = 64, .height = 32 });
  EquirectToCubeOptions options { .face_size = 1U << 16U };

  auto result = ConvertEquirectangularToCube(equirect, options);

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kSourceTooLarge);
}

//! ConvertEquirectangularToCube samples correct colors from solid equirect.
NOLINT_TEST(TextureSourceAssemblyTest, SolidColorPreservesColor)
{
  // Solid orange equirect
  auto equirect = MakeEquirect({ .width = 64, .height = 32 },
    { .r = 1.0F, .g = 0.5F, .b = 0.0F, .a = 1.0F });
  EquirectToCubeOptions options { .face_size = 4 };

  auto result = ConvertEquirectangularToCube(equirect, options);

  ASSERT_HAS_VALUE(result);
  const auto& cube = result.value();

  // Check center pixel of +X face
  const auto face_view = cube.GetImage(0, 0); // face 0, mip 0
  const std::span<const std::byte> pixels = face_view.pixels;
  // Center pixel at (2, 2) in 4x4 face
  constexpr size_t kFaceSize = 4;
  constexpr size_t kChannels = 4;
  constexpr size_t center_idx = ((2 * kFaceSize) + 2) * kChannels;
  EXPECT_NEAR(ReadFloat(pixels, center_idx + 0), 1.0F, 0.1F); // R
  EXPECT_NEAR(ReadFloat(pixels, center_idx + 1), 0.5F, 0.1F); // G
  EXPECT_NEAR(ReadFloat(pixels, center_idx + 2), 0.0F, 0.1F); // B
  EXPECT_NEAR(ReadFloat(pixels, center_idx + 3), 1.0F, 0.1F); // A
}

//! ConvertEquirectangularToCube works with bilinear (box) filter.
NOLINT_TEST(TextureSourceAssemblyTest, BoxFilterWorks)
{
  auto equirect = MakeEquirect({ .width = 64, .height = 32 });
  EquirectToCubeOptions options {
    .face_size = 8,
    .sample_filter = MipFilter::kBox,
  };

  auto result = ConvertEquirectangularToCube(equirect, options);

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result.value().Meta().width, 8);
}

//! ConvertEquirectangularToCube works with Kaiser filter.
NOLINT_TEST(TextureSourceAssemblyTest, KaiserFilterWorks)
{
  auto equirect = MakeEquirect({ .width = 64, .height = 32 });
  EquirectToCubeOptions options {
    .face_size = 8,
    .sample_filter = MipFilter::kKaiser,
  };

  auto result = ConvertEquirectangularToCube(equirect, options);

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result.value().Meta().width, 8);
}

//! ConvertEquirectangularToCube works with Lanczos filter.
NOLINT_TEST(TextureSourceAssemblyTest, LanczosFilterWorks)
{
  auto equirect = MakeEquirect({ .width = 64, .height = 32 });
  EquirectToCubeOptions options {
    .face_size = 8,
    .sample_filter = MipFilter::kLanczos,
  };

  auto result = ConvertEquirectangularToCube(equirect, options);

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result.value().Meta().width, 8);
}

} // namespace
