//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/TextureImporter.cpp (multi-file imports)

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

#include <Oxygen/Cooker/Import/TextureImportDesc.h>
#include <Oxygen/Cooker/Import/TextureImportError.h>
#include <Oxygen/Cooker/Import/TextureImportPresets.h>
#include <Oxygen/Cooker/Import/TextureImportTypes.h>
#include <Oxygen/Cooker/Import/TextureImporter.h>
#include <Oxygen/Cooker/Import/TexturePackingPolicy.h>
#include <Oxygen/Cooker/Import/TextureSourceAssembly.h>
#include <Oxygen/Cooker/test/Support/FileIo.h>
#include <Oxygen/Cooker/test/Support/TestImages.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedTempDir.h>

namespace {

using oxygen::Format;
using oxygen::kCubeFaceCount;
using oxygen::TextureType;
using oxygen::content::import::Bc7Quality;
using oxygen::content::import::ImportCubeMap;
using oxygen::content::import::ImportTexture3D;
using oxygen::content::import::IsHdrImageFile;
using oxygen::content::import::MakeDescFromPreset;
using oxygen::content::import::MipPolicy;
using oxygen::content::import::TextureImportBuilder;
using oxygen::content::import::TextureImportDesc;
using oxygen::content::import::TextureImportError;
using oxygen::content::import::TexturePreset;
using oxygen::content::import::TightPackedPolicy;
using oxygen::cooker::test::ImageSize;
using oxygen::cooker::test::MakeBmp;
using oxygen::cooker::test::MakeExr;
using oxygen::cooker::test::MakePng;
using oxygen::cooker::test::PngColor;
using oxygen::cooker::test::WriteBytes;

//! An uncompressed, mip-less RGBA8 descriptor.
[[nodiscard]] auto PlainDesc() -> TextureImportDesc
{
  auto desc = MakeDescFromPreset(TexturePreset::kData);
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.mip_policy = MipPolicy::kNone;
  return desc;
}

class TextureImporterTest : public testing::Test {
protected:
  oxygen::testing::ScopedTempDir dir_;

  //! Writes `bytes` to `name` in the test directory and returns its path.
  auto Write(const std::string& name, const std::vector<std::byte>& bytes)
    -> std::filesystem::path
  {
    auto path = dir_.Path() / name;
    WriteBytes(path, bytes);
    return path;
  }
};

//! An image is HDR when it decodes to float values: an EXR is, a 16-bit PNG
//! is not; a missing file is reported, not guessed from its extension.
NOLINT_TEST_F(TextureImporterTest, HdrIsTheSourceDecodingToFloat)
{
  const auto rgba = std::array { 1.0F, 2.0F, 3.0F, 1.0F };
  const auto exr = Write("sky.exr", MakeExr({ .width = 1, .height = 1 }, rgba));
  const auto grey = std::array<uint16_t, 1> { 0x1234 };
  const auto png = Write("height.png",
    MakePng({ .width = 1, .height = 1 }, PngColor::kGray,
      std::as_bytes(std::span(grey)), { .bit_depth = 16U }));

  const auto exr_is_hdr = IsHdrImageFile(exr);
  const auto png_is_hdr = IsHdrImageFile(png);
  const auto missing = IsHdrImageFile(dir_.Path() / "missing.hdr");

  ASSERT_HAS_VALUE(exr_is_hdr);
  EXPECT_TRUE(*exr_is_hdr);
  ASSERT_HAS_VALUE(png_is_hdr);
  EXPECT_FALSE(*png_is_hdr);
  ASSERT_FALSE(missing.has_value());
  EXPECT_EQ(missing.error(), TextureImportError::kFileNotFound);
}

//! The builder cooks an array with its overrides, not the bare preset.
NOLINT_TEST_F(TextureImporterTest, ArrayBuildKeepsOverrides)
{
  const auto layer = Write("layer.bmp", MakeBmp(2, 2));

  auto result = TextureImportBuilder {}
                  .AddArrayLayer(0, layer)
                  .AddArrayLayer(1, layer)
                  .WithPreset(TexturePreset::kData)
                  .WithOutputFormat(Format::kRGBA8UNorm)
                  .WithBc7Quality(Bc7Quality::kNone)
                  .WithMipPolicy(MipPolicy::kNone)
                  .Build(TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->payload.desc.texture_type, TextureType::kTexture2DArray);
  EXPECT_EQ(result->payload.desc.array_layers, 2U);
  EXPECT_EQ(result->payload.desc.mip_levels, 1U);
  EXPECT_EQ(result->payload.desc.format, Format::kRGBA8UNorm);
  EXPECT_EQ(result->source_path, layer.string());
  EXPECT_EQ(result->applied_preset, TexturePreset::kData);
}

//! A layer left out between two given ones is refused.
NOLINT_TEST_F(TextureImporterTest, ArrayLayerGapIsRefused)
{
  const auto layer = Write("layer.bmp", MakeBmp(2, 2));

  auto result = TextureImportBuilder {}
                  .AddArrayLayer(0, layer)
                  .AddArrayLayer(2, layer)
                  .WithDescriptor(PlainDesc())
                  .Build(TightPackedPolicy::Instance());

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kSubresourceMissing);
}

//! A cube built from five faces is refused.
NOLINT_TEST_F(TextureImporterTest, CubeMissingFaceIsRefused)
{
  const auto face = Write("face.bmp", MakeBmp(2, 2));

  auto builder = TextureImportBuilder {};
  builder.WithDescriptor(PlainDesc());
  for (uint8_t i = 0; i < kCubeFaceCount - 1U; ++i) {
    builder.AddCubeFace(
      static_cast<oxygen::content::import::CubeFace>(i), face);
  }
  auto result = builder.Build(TightPackedPolicy::Instance());

  ASSERT_FALSE(result.has_value());
  EXPECT_EQ(result.error(), TextureImportError::kSubresourceMissing);
}

//! Six face files make one cube, named after its first face.
NOLINT_TEST_F(TextureImporterTest, FaceFilesMakeACube)
{
  const auto face = Write("face.bmp", MakeBmp(2, 2));
  const auto faces = std::array<std::filesystem::path, kCubeFaceCount> {
    face,
    face,
    face,
    face,
    face,
    face,
  };

  auto result
    = ImportCubeMap(faces, PlainDesc(), TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->payload.desc.texture_type, TextureType::kTextureCube);
  EXPECT_EQ(result->payload.desc.array_layers, kCubeFaceCount);
  EXPECT_EQ(result->source_path, face.string());
}

//! The descriptor's flip reaches every layer: a flipped layer cooks like the
//! upside-down image.
NOLINT_TEST_F(TextureImporterTest, FlipReachesEveryLayer)
{
  const auto red = std::array {
    std::byte { 0xFF },
    std::byte { 0x00 },
    std::byte { 0x00 },
    std::byte { 0xFF },
  };
  const auto blue = std::array {
    std::byte { 0x00 },
    std::byte { 0x00 },
    std::byte { 0xFF },
    std::byte { 0xFF },
  };
  auto top_red = std::vector<std::byte>(red.begin(), red.end());
  top_red.insert(top_red.end(), blue.begin(), blue.end());
  auto top_blue = std::vector<std::byte>(blue.begin(), blue.end());
  top_blue.insert(top_blue.end(), red.begin(), red.end());
  const auto extent = ImageSize { .width = 1, .height = 2 };
  const auto image
    = Write("image.png", MakePng(extent, PngColor::kRgba, top_red));
  const auto upside_down
    = Write("upside_down.png", MakePng(extent, PngColor::kRgba, top_blue));

  auto flipped = TextureImportBuilder {}
                   .AddArrayLayer(0, image)
                   .AddArrayLayer(1, image)
                   .WithDescriptor(PlainDesc())
                   .FlipYOnDecode(true)
                   .Build(TightPackedPolicy::Instance());
  auto expected = TextureImportBuilder {}
                    .AddArrayLayer(0, upside_down)
                    .AddArrayLayer(1, upside_down)
                    .WithDescriptor(PlainDesc())
                    .Build(TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(flipped);
  ASSERT_HAS_VALUE(expected);
  EXPECT_TRUE(std::ranges::equal(
    flipped->payload.payload.Bytes(), expected->payload.payload.Bytes()));
}

//! Grey slices, one byte a texel, assemble into a volume.
NOLINT_TEST_F(TextureImporterTest, GreySlicesMakeAVolume)
{
  const auto grey = std::vector<std::byte>(4, std::byte { 0x80 });
  const auto slice = Write(
    "slice.png", MakePng({ .width = 2, .height = 2 }, PngColor::kGray, grey));
  const auto slices = std::array { slice, slice, slice };
  auto desc = PlainDesc();
  desc.force_rgba_on_decode = false;

  auto result = ImportTexture3D(slices, desc, TightPackedPolicy::Instance());

  ASSERT_HAS_VALUE(result);
  EXPECT_EQ(result->payload.desc.texture_type, TextureType::kTexture3D);
  EXPECT_EQ(result->payload.desc.depth, 3U);
  EXPECT_EQ(result->payload.desc.width, 2U);
}

} // namespace
