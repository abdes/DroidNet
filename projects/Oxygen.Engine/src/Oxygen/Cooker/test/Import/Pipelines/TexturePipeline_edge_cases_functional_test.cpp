//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/Pipelines/TexturePipeline.cpp,
//   Import/TextureSourceAssembly.cpp

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Cooker/Import/IAsyncFileReader.h>
#include <Oxygen/Cooker/Import/ImportCodes.h>
#include <Oxygen/Cooker/Import/ImportDiagnostics.h>
#include <Oxygen/Cooker/Import/Internal/ImportEventLoop.h>
#include <Oxygen/Cooker/Import/Internal/Pipelines/TexturePipeline.h>
#include <Oxygen/Cooker/Import/ScratchImage.h>
#include <Oxygen/Cooker/Import/TextureImportDesc.h>
#include <Oxygen/Cooker/Import/TextureImportPresets.h>
#include <Oxygen/Cooker/Import/TextureImportTypes.h>
#include <Oxygen/Cooker/Import/TexturePackingPolicy.h>
#include <Oxygen/Cooker/Import/TextureSourceAssembly.h>
#include <Oxygen/Cooker/test/Support/FileIo.h>
#include <Oxygen/Cooker/test/Support/PipelineHarness.h>
#include <Oxygen/Cooker/test/Support/TestImages.h>
#include <Oxygen/Core/Types/ColorSpace.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/OxCo/ThreadPool.h>
#include <Oxygen/Serio/ByteBuffer.h>
#include <Oxygen/Serio/ByteReader.h>
#include <Oxygen/Serio/Types.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedTempDir.h>

using oxygen::Format;
using oxygen::TextureType;
using oxygen::co::ThreadPool;
using oxygen::content::import::Bc7Quality;
using oxygen::content::import::ImportEventLoop;
using oxygen::content::import::MakeDescFromPreset;
using oxygen::content::import::MipPolicy;
using oxygen::content::import::ScratchImage;
using oxygen::content::import::TextureImportDesc;
using oxygen::content::import::TexturePipeline;
using oxygen::content::import::TexturePreset;
using oxygen::content::import::TextureSourceSet;
using oxygen::content::import::TightPackedPolicy;

namespace {

//=== Test Utilities
//===---------------------------------------------------------//

using oxygen::cooker::test::MakeBmp;
using oxygen::cooker::test::MakePng;
using oxygen::cooker::test::MakeWebp;
using oxygen::cooker::test::PngColor;
using oxygen::cooker::test::TexelCoord;

//! A buffer holding a copy of `bytes`.
[[nodiscard]] auto ToBuffer(const std::span<const std::byte> bytes)
  -> oxygen::serio::ByteBuffer
{
  return oxygen::serio::ByteBuffer::CopyOf(bytes).value();
}

//! Returns the test BMP image as a span of bytes.
[[nodiscard]] auto GetTestImageBytes() -> std::span<const std::byte>
{
  static const auto kTestBmp = MakeBmp(2, 2);
  return { kTestBmp.data(), kTestBmp.size() };
}

auto MakeSourceBytes(std::vector<std::byte> bytes)
  -> TexturePipeline::SourceBytes
{
  auto owner = std::make_shared<std::vector<std::byte>>(std::move(bytes));
  const std::span<const std::byte> span(owner->data(), owner->size());
  return TexturePipeline::SourceBytes {
    .bytes = span,
    .owner = std::move(owner),
  };
}

auto MakeWorkItem(TextureImportDesc desc, std::string texture_id,
  TexturePipeline::SourceContent source, std::string packing_policy_id)
  -> TexturePipeline::WorkItem
{
  return TexturePipeline::WorkItem {
    .source_id = desc.source_id,
    .texture_id = std::move(texture_id),
    .source_key = nullptr,
    .desc = std::move(desc),
    .packing_policy_id = std::move(packing_policy_id),
    .output_format_policy = TexturePipeline::OutputFormatPolicy::kExplicit,
    .failure_policy = TexturePipeline::FailurePolicy::kStrict,
    .source = std::move(source),
    .stop_token = {},
  };
}

//=== Edge Case Tests
//===-----------------------------------------------------//

class TexturePipelineEdgeTest : public testing::Test {
protected:
  ImportEventLoop loop_;
  ThreadPool pool_ { loop_, 2 };

  auto RunOnce(TexturePipeline::WorkItem item) -> TexturePipeline::WorkResult
  {
    return oxygen::cooker::test::RunPipelineOnce<TexturePipeline>(loop_,
      std::move(item), pool_,
      TexturePipeline::Config {
        .queue_capacity = 4,
        .worker_count = 1,
      });
  }
};

NOLINT_TEST_F(
  TexturePipelineEdgeTest, MaterialPresetsKeepCompressionAndMipChains)
{
  for (const auto preset : { TexturePreset::kAlbedo, TexturePreset::kNormal }) {
    const auto desc = MakeDescFromPreset(preset);
    auto item
      = MakeWorkItem(desc, "material.bmp", MakeSourceBytes(MakeBmp(2, 2)),
        std::string(TightPackedPolicy::Instance().Id()));
    item.output_format_policy
      = TexturePipeline::OutputFormatPolicy::kMaterialPreset;

    const auto result = RunOnce(std::move(item));
    ASSERT_TRUE(result.success);
    ASSERT_HAS_VALUE(result.cooked);
    EXPECT_EQ(result.cooked->desc.format, desc.output_format);
    EXPECT_EQ(result.cooked->desc.mip_levels, 2U);
  }
}

using Rgba8 = std::array<uint8_t, 4>;
using Rgba16 = std::array<uint16_t, 4>;

//! Reads into `texel` texel `at` of mip 0 of the first layer of a cooked
//! RGBA texture whose texels are `Texel`.
template <typename Texel>
auto ReadMip0Texel(const TexturePipeline::WorkResult& result,
  const TexelCoord& at, Texel& texel) -> void
{
  ASSERT_HAS_VALUE(result.cooked);
  const auto& cooked = *result.cooked;
  const auto header
    = oxygen::serio::CopyAt<oxygen::data::pak::render::TexturePayloadHeader>(
      cooked.payload.Bytes());
  ASSERT_HAS_VALUE(header);
  ASSERT_FALSE(cooked.layouts.empty());
  const auto& layout = cooked.layouts.front();
  const auto offset = header->data_offset_bytes + layout.offset_bytes
    + (static_cast<std::size_t>(at.y) * layout.row_pitch_bytes)
    + (static_cast<std::size_t>(at.x) * sizeof(Texel));
  ASSERT_GE(cooked.payload.Size(), offset + sizeof(Texel));
  std::memcpy(texel.data(),
    cooked.payload.Bytes().subspan(offset, sizeof(Texel)).data(),
    sizeof(Texel));
}

//! Expects texel `at` of mip 0 of a cooked 8-bit RGBA texture to be
//! `expected`.
auto ExpectMip0Texel(const TexturePipeline::WorkResult& result,
  const TexelCoord& at, const Rgba8& expected) -> void
{
  auto texel = Rgba8 {};
  ASSERT_NO_FATAL_FAILURE(ReadMip0Texel(result, at, texel));
  EXPECT_EQ(texel, expected);
}

//! An explicit policy stores the format it is given; preserving the source
//! stores the decoded texels in the source's encoding: sRGB colour as sRGB,
//! not requantized to 8-bit linear, and linear data as linear.
NOLINT_TEST_F(
  TexturePipelineEdgeTest, SourceAndExplicitPoliciesRetainTheirStorageIntent)
{
  struct Case final {
    TexturePipeline::OutputFormatPolicy policy;
    TexturePreset preset;
    Format stored;
  };
  const auto check = [this](const Case& c) -> void {
    auto desc = MakeDescFromPreset(c.preset);
    desc.mip_policy = MipPolicy::kFullChain;
    if (c.policy == TexturePipeline::OutputFormatPolicy::kExplicit) {
      desc.output_format = Format::kRGBA8UNorm;
      desc.bc7_quality = Bc7Quality::kNone;
    }
    auto item
      = MakeWorkItem(desc, "storage.bmp", MakeSourceBytes(MakeBmp(2, 2)),
        std::string(TightPackedPolicy::Instance().Id()));
    item.output_format_policy = c.policy;
    const auto result = RunOnce(std::move(item));
    ASSERT_TRUE(result.success);
    ASSERT_HAS_VALUE(result.cooked);
    EXPECT_EQ(result.cooked->desc.format, c.stored);
    EXPECT_EQ(result.cooked->desc.mip_levels, 2U);
    // The BMP's top row is blue, green; its bottom row red, white.
    GCHECK_F(
      ExpectMip0Texel(result, { .x = 0, .y = 0 }, Rgba8 { 0, 0, 255, 255 }));
    GCHECK_F(ExpectMip0Texel(
      result, { .x = 1, .y = 1 }, Rgba8 { 255, 255, 255, 255 }));
  };
  TRACE_GCHECK_F(check({ TexturePipeline::OutputFormatPolicy::kPreserveSource,
                   TexturePreset::kAlbedo, Format::kRGBA8UNormSRGB }),
    "preserved sRGB albedo");
  TRACE_GCHECK_F(check({ TexturePipeline::OutputFormatPolicy::kPreserveSource,
                   TexturePreset::kData, Format::kRGBA8UNorm }),
    "preserved linear data");
  TRACE_GCHECK_F(check({ TexturePipeline::OutputFormatPolicy::kExplicit,
                   TexturePreset::kAlbedo, Format::kRGBA8UNorm }),
    "explicit RGBA8UNorm");
}

//! A grey image preserved from its source is stored as RGBA8, the grey in
//! red, green and blue: a one-channel texture would sample as red.
NOLINT_TEST_F(TexturePipelineEdgeTest, PreservedGreySourceIsStoredAsRgba)
{
  const auto grey = std::array { std::byte { 0x40 }, std::byte { 0x80 } };
  auto desc = MakeDescFromPreset(TexturePreset::kData);
  desc.mip_policy = MipPolicy::kNone;
  auto item = MakeWorkItem(desc, "grey.png",
    MakeSourceBytes(
      MakePng({ .width = 2, .height = 1 }, PngColor::kGray, grey)),
    std::string(TightPackedPolicy::Instance().Id()));
  item.desc.force_rgba_on_decode = false;
  item.output_format_policy
    = TexturePipeline::OutputFormatPolicy::kPreserveSource;

  const auto result = RunOnce(std::move(item));

  ASSERT_TRUE(result.success);
  ASSERT_HAS_VALUE(result.cooked);
  EXPECT_EQ(result.cooked->desc.format, Format::kRGBA8UNorm);
  GCHECK_F(ExpectMip0Texel(
    result, { .x = 1, .y = 0 }, Rgba8 { 0x80, 0x80, 0x80, 255 }));
}

//! A 16-bit grey image preserved from its source is stored as RGBA16UNorm:
//! its 16 bits are kept, the grey in red, green and blue.
NOLINT_TEST_F(TexturePipelineEdgeTest, PreservedSixteenBitSourceKeepsItsBits)
{
  const auto grey = std::array<uint16_t, 2> { 0x1234, 0xFEDC };
  auto desc = MakeDescFromPreset(TexturePreset::kData);
  desc.mip_policy = MipPolicy::kNone;
  auto item = MakeWorkItem(desc, "height.png",
    MakeSourceBytes(MakePng({ .width = 2, .height = 1 }, PngColor::kGray,
      std::as_bytes(std::span(grey)), { .bit_depth = 16U })),
    std::string(TightPackedPolicy::Instance().Id()));
  item.output_format_policy
    = TexturePipeline::OutputFormatPolicy::kPreserveSource;

  const auto result = RunOnce(std::move(item));

  ASSERT_TRUE(result.success);
  ASSERT_HAS_VALUE(result.cooked);
  EXPECT_EQ(result.cooked->desc.format, Format::kRGBA16UNorm);
  auto texel = Rgba16 {};
  ASSERT_NO_FATAL_FAILURE(ReadMip0Texel(result, { .x = 1, .y = 0 }, texel));
  EXPECT_EQ(texel, (Rgba16 { 0xFEDC, 0xFEDC, 0xFEDC, 0xFFFF }));
}

//! A grey equirectangular panorama is expanded before it is sampled into
//! cube faces, like any other decode.
NOLINT_TEST_F(TexturePipelineEdgeTest, GreyPanoramaConvertsToCube)
{
  const auto grey = std::vector<std::byte>(8, std::byte { 0x80 });
  auto desc = TextureImportDesc {};
  desc.source_id = "sky.png";
  desc.texture_type = TextureType::kTextureCube;
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.mip_policy = MipPolicy::kNone;
  desc.force_rgba_on_decode = false;
  auto item = MakeWorkItem(desc, "sky.png",
    MakeSourceBytes(
      MakePng({ .width = 4, .height = 2 }, PngColor::kGray, grey)),
    std::string(TightPackedPolicy::Instance().Id()));
  item.equirect_to_cubemap = true;
  item.cubemap_face_size = 2;

  const auto result = RunOnce(std::move(item));

  ASSERT_TRUE(result.success);
  ASSERT_HAS_VALUE(result.cooked);
  EXPECT_EQ(result.cooked->desc.texture_type, TextureType::kTextureCube);
  EXPECT_EQ(result.cooked->desc.array_layers, 6U);
  auto texel = Rgba8 {};
  ASSERT_NO_FATAL_FAILURE(ReadMip0Texel(result, { .x = 1, .y = 1 }, texel));
  for (const auto channel : { 0U, 1U, 2U }) {
    EXPECT_NEAR(texel.at(channel), 0x80, 1) << "channel " << channel;
  }
  EXPECT_EQ(texel.at(3), 255U);
}

NOLINT_TEST_F(TexturePipelineEdgeTest, MaterialPresetPreservesHdrRadiance)
{
  auto image = ScratchImage::Create(
    { .width = 1U, .height = 1U, .format = Format::kRGBA32Float });
  const auto pixel = std::array { 64.0F, 8.0F, 2.0F, 1.0F };
  std::memcpy(image.GetMutablePixels(0, 0).data(), pixel.data(), sizeof(pixel));
  auto desc = MakeDescFromPreset(TexturePreset::kEmissive);
  desc.source_color_space = oxygen::ColorSpace::kLinear;
  auto item = MakeWorkItem(desc, "emissive.exr", std::move(image),
    std::string(TightPackedPolicy::Instance().Id()));
  item.output_format_policy
    = TexturePipeline::OutputFormatPolicy::kMaterialPreset;
  const auto result = RunOnce(std::move(item));
  ASSERT_TRUE(result.success);
  ASSERT_HAS_VALUE(result.cooked);
  EXPECT_EQ(result.cooked->desc.format, Format::kRGBA32Float);
  ASSERT_FALSE(result.cooked->layouts.empty());
  const auto header_read
    = oxygen::serio::CopyAt<oxygen::data::pak::render::TexturePayloadHeader>(
      result.cooked->payload.Bytes());
  ASSERT_HAS_VALUE(header_read);
  const auto& header = *header_read;
  const auto& layout = result.cooked->layouts.front();
  std::array<float, 4> actual {};
  const auto offset = header.data_offset_bytes + layout.offset_bytes;
  ASSERT_GE(result.cooked->payload.Size(), offset + sizeof(actual));
  std::memcpy(actual.data(),
    result.cooked->payload.Bytes().subspan(offset, sizeof(actual)).data(),
    sizeof(actual));
  EXPECT_EQ(actual, pixel);
}

//! Empty byte payloads should fail with a cook diagnostic.
NOLINT_TEST_F(TexturePipelineEdgeTest, CollectEmptySourceBytesFails)
{
  TextureImportDesc desc;
  desc.source_id = "empty_bytes.bmp";
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.mip_policy = MipPolicy::kNone;

  auto source_bytes = MakeSourceBytes({});
  auto item = MakeWorkItem(desc, "empty_bytes.bmp", std::move(source_bytes),
    std::string(TightPackedPolicy::Instance().Id()));

  const auto result = RunOnce(std::move(item));

  EXPECT_FALSE(result.success);
  EXPECT_FALSE(result.cooked.has_value());
  ASSERT_EQ(result.diagnostics.size(), 1U);
  EXPECT_EQ(result.diagnostics.at(0).code,
    oxygen::content::import::import_codes::kTextureCookFailed);
}

//! Empty source sets should fail with a cook diagnostic.
NOLINT_TEST_F(TexturePipelineEdgeTest, CollectEmptySourceSetFails)
{
  TextureImportDesc desc;
  desc.source_id = "empty_set.bmp";
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.mip_policy = MipPolicy::kNone;

  TextureSourceSet sources;
  auto item = MakeWorkItem(desc, "empty_set.bmp", std::move(sources),
    std::string(TightPackedPolicy::Instance().Id()));

  const auto result = RunOnce(std::move(item));

  EXPECT_FALSE(result.success);
  EXPECT_FALSE(result.cooked.has_value());
  ASSERT_EQ(result.diagnostics.size(), 1U);
  EXPECT_EQ(result.diagnostics.at(0).code,
    oxygen::content::import::import_codes::kTextureCookFailed);
}

//! Nonzero depth slices with a non-3D target should fail.
NOLINT_TEST_F(TexturePipelineEdgeTest, CollectDepthSliceNon3DFails)
{
  TextureImportDesc desc;
  desc.source_id = "slice_non3d.bmp";
  desc.texture_type = TextureType::kTexture2D;
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.mip_policy = MipPolicy::kNone;

  const auto bytes = GetTestImageBytes();
  TextureSourceSet sources;
  sources.AddDepthSlice(1, ToBuffer(bytes), "slice1.bmp");

  auto item = MakeWorkItem(desc, "slice_non3d.bmp", std::move(sources),
    std::string(TightPackedPolicy::Instance().Id()));

  const auto result = RunOnce(std::move(item));

  EXPECT_FALSE(result.success);
  EXPECT_FALSE(result.cooked.has_value());
  ASSERT_EQ(result.diagnostics.size(), 1U);
  EXPECT_EQ(result.diagnostics.at(0).code,
    oxygen::content::import::import_codes::kTextureCookFailed);
}

//! Duplicate array layers should fail assembly.
NOLINT_TEST_F(TexturePipelineEdgeTest, CollectDuplicateArrayLayerFails)
{
  TextureImportDesc desc;
  desc.source_id = "dup_layer.bmp";
  desc.texture_type = TextureType::kTexture2DArray;
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.mip_policy = MipPolicy::kNone;

  const auto bytes = GetTestImageBytes();
  TextureSourceSet sources;
  sources.AddArrayLayer(0, ToBuffer(bytes), "layer0_a.bmp");
  sources.AddArrayLayer(0, ToBuffer(bytes), "layer0_b.bmp");

  auto item = MakeWorkItem(desc, "dup_layer.bmp", std::move(sources),
    std::string(TightPackedPolicy::Instance().Id()));

  const auto result = RunOnce(std::move(item));

  EXPECT_FALSE(result.success);
  EXPECT_FALSE(result.cooked.has_value());
  ASSERT_EQ(result.diagnostics.size(), 1U);
  EXPECT_EQ(result.diagnostics.at(0).code,
    oxygen::content::import::import_codes::kTextureCookFailed);
}

///! An unknown packing policy fails the item, even under the placeholder
//! policy: the request is broken, not the source.
NOLINT_TEST_F(TexturePipelineEdgeTest, CollectUnknownPackingPolicyFails)
{
  TextureImportDesc desc;
  desc.source_id = "unknown_policy.bmp";
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.mip_policy = MipPolicy::kNone;

  const auto bytes = GetTestImageBytes();
  auto source_bytes
    = MakeSourceBytes(std::vector<std::byte>(bytes.begin(), bytes.end()));

  auto item = MakeWorkItem(
    desc, "unknown_policy.bmp", std::move(source_bytes), "unknown-policy");
  item.failure_policy = TexturePipeline::FailurePolicy::kPlaceholder;

  const auto result = RunOnce(std::move(item));

  EXPECT_FALSE(result.success);
  EXPECT_FALSE(result.cooked.has_value());
  EXPECT_FALSE(result.used_placeholder);
  ASSERT_EQ(result.diagnostics.size(), 1U);
  EXPECT_EQ(result.diagnostics.at(0).code,
    oxygen::content::import::import_codes::kTexturePackingPolicyUnknown);
  EXPECT_EQ(result.diagnostics.at(0).severity,
    oxygen::content::import::ImportSeverity::kError);
}

//! A failed cook under the placeholder policy is a warning: the job
//! substitutes the fallback texture.
NOLINT_TEST_F(TexturePipelineEdgeTest, PlaceholderCookFailureWarns)
{
  TextureImportDesc desc;
  desc.source_id = "corrupt.png";
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.mip_policy = MipPolicy::kNone;

  auto item = MakeWorkItem(desc, "corrupt.png",
    MakeSourceBytes(std::vector<std::byte>(16, std::byte { 0x5A })),
    std::string(TightPackedPolicy::Instance().Id()));
  item.failure_policy = TexturePipeline::FailurePolicy::kPlaceholder;

  const auto result = RunOnce(std::move(item));

  EXPECT_FALSE(result.success);
  EXPECT_FALSE(result.cooked.has_value());
  EXPECT_TRUE(result.used_placeholder);
  ASSERT_EQ(result.diagnostics.size(), 1U);
  EXPECT_EQ(result.diagnostics.at(0).code,
    oxygen::content::import::import_codes::kTextureCookFailed);
  EXPECT_EQ(result.diagnostics.at(0).severity,
    oxygen::content::import::ImportSeverity::kWarning);
}

//! Two cubes of 2x2 faces assemble into a cube array of 12 layers.
NOLINT_TEST_F(TexturePipelineEdgeTest, FaceSetsAssembleACubeArray)
{
  TextureImportDesc desc;
  desc.source_id = "cubes.bmp";
  desc.texture_type = TextureType::kTextureCubeArray;
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.mip_policy = MipPolicy::kNone;

  const auto bytes = GetTestImageBytes();
  TextureSourceSet sources;
  for (uint16_t layer = 0U; layer < 12U; ++layer) {
    sources.AddArrayLayer(layer, ToBuffer(bytes), "face.bmp");
  }
  auto item = MakeWorkItem(desc, "cubes.bmp", std::move(sources),
    std::string(TightPackedPolicy::Instance().Id()));

  const auto result = RunOnce(std::move(item));

  ASSERT_TRUE(result.success);
  ASSERT_HAS_VALUE(result.cooked);
  EXPECT_EQ(result.cooked->desc.texture_type, TextureType::kTextureCubeArray);
  EXPECT_EQ(result.cooked->desc.array_layers, 12U);
}

//! A cube needs all six faces: one left out fails the cook.
NOLINT_TEST_F(TexturePipelineEdgeTest, MissingCubeFaceFails)
{
  TextureImportDesc desc;
  desc.source_id = "five_faces.bmp";
  desc.texture_type = TextureType::kTextureCube;
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.mip_policy = MipPolicy::kNone;

  const auto bytes = GetTestImageBytes();
  TextureSourceSet sources;
  for (uint16_t layer = 0U; layer < 5U; ++layer) {
    sources.AddArrayLayer(layer, ToBuffer(bytes), "face.bmp");
  }
  auto item = MakeWorkItem(desc, "five_faces.bmp", std::move(sources),
    std::string(TightPackedPolicy::Instance().Id()));

  const auto result = RunOnce(std::move(item));

  EXPECT_FALSE(result.success);
  ASSERT_EQ(result.diagnostics.size(), 1U);
  EXPECT_EQ(result.diagnostics.at(0).code,
    oxygen::content::import::import_codes::kTextureCookFailed);
}

//! Pre-authored mips of a volume: mip 1 of a 2x2x2 volume is one 1x1 slice.
NOLINT_TEST_F(TexturePipelineEdgeTest, VolumeKeepsAuthoredMips)
{
  TextureImportDesc desc;
  desc.source_id = "volume.bmp";
  desc.texture_type = TextureType::kTexture3D;
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.mip_policy = MipPolicy::kNone;

  const auto slice = MakeBmp(2, 2);
  const auto mip = MakeBmp(1, 1);
  TextureSourceSet sources;
  sources.AddDepthSlice(0, ToBuffer(slice), "slice0.bmp");
  sources.AddDepthSlice(1, ToBuffer(slice), "slice1.bmp");
  sources.Add(oxygen::content::import::TextureSource {
    .bytes = ToBuffer(mip),
    .subresource = { .array_layer = 0, .mip_level = 1, .depth_slice = 0 },
    .source_id = "mip1.bmp",
  });
  auto item = MakeWorkItem(desc, "volume.bmp", std::move(sources),
    std::string(TightPackedPolicy::Instance().Id()));

  const auto result = RunOnce(std::move(item));

  ASSERT_TRUE(result.success);
  ASSERT_HAS_VALUE(result.cooked);
  EXPECT_EQ(result.cooked->desc.texture_type, TextureType::kTexture3D);
  EXPECT_EQ(result.cooked->desc.depth, 2U);
  EXPECT_EQ(result.cooked->desc.mip_levels, 2U);
}

//! A texture of one opaque 1x1 BMP texel, B=10 G=20 R=30, cooked to RGBA8
//! without mips, given the coverage image `coverage`.
[[nodiscard]] auto CoveredItem(TexturePipeline::CoverageSource coverage)
  -> TexturePipeline::WorkItem
{
  TextureImportDesc desc;
  desc.source_id = "base.bmp";
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.mip_policy = MipPolicy::kNone;
  auto item = MakeWorkItem(desc, "base.bmp", MakeSourceBytes(MakeBmp(1, 1)),
    std::string(TightPackedPolicy::Instance().Id()));
  coverage.source_id = "mask.webp";
  item.coverage = std::move(coverage);
  return item;
}

//! The first texel of a cooked RGBA8 texture.
[[nodiscard]] auto FirstTexel(const TexturePipeline::WorkResult& result)
  -> std::array<uint8_t, 4>
{
  auto texel = std::array<uint8_t, 4> {};
  if (!result.cooked.has_value() || result.cooked->layouts.empty()) {
    ADD_FAILURE() << "the texture did not cook";
    return texel;
  }
  const auto header
    = oxygen::serio::CopyAt<oxygen::data::pak::render::TexturePayloadHeader>(
      result.cooked->payload.Bytes());
  if (!header) {
    ADD_FAILURE() << "the payload has no header";
    return texel;
  }
  const auto offset
    = header->data_offset_bytes + result.cooked->layouts.front().offset_bytes;
  std::memcpy(texel.data(),
    result.cooked->payload.Bytes().subspan(offset, texel.size()).data(),
    texel.size());
  return texel;
}

//! A coverage image gives the texture its alpha from its red channel, and
//! the texture keeps its colour.
NOLINT_TEST_F(TexturePipelineEdgeTest, CoverageGivesTheTextureItsAlpha)
{
  constexpr auto kCoverage = uint8_t { 128 };
  const auto mask = std::array {
    std::byte { kCoverage },
    std::byte { 0 },
    std::byte { 0 },
    std::byte { 255 },
  };

  const auto result
    = RunOnce(CoveredItem({ .source = MakeSourceBytes(MakeWebp(1, 1, mask)) }));

  ASSERT_TRUE(result.success);
  EXPECT_TRUE(result.diagnostics.empty());
  EXPECT_EQ(
    FirstTexel(result), (std::array<uint8_t, 4> { 30, 20, 10, kCoverage }));
}

//! A coverage image that cannot be read, or differs from the texture in
//! size, is a warning, and the texture keeps its own alpha.
NOLINT_TEST_F(TexturePipelineEdgeTest, UnusableCoverageKeepsTheTextureAlpha)
{
  const auto missing = RunOnce(CoveredItem({}));
  const auto other_size
    = RunOnce(CoveredItem({ .source = MakeSourceBytes(MakeBmp(2, 2)) }));

  for (const auto* result : { &missing, &other_size }) {
    ASSERT_TRUE(result->success);
    ASSERT_EQ(result->diagnostics.size(), 1U);
    EXPECT_EQ(result->diagnostics.front().code,
      oxygen::content::import::import_codes::kTextureCoverageUnused);
    EXPECT_EQ(
      FirstTexel(*result), (std::array<uint8_t, 4> { 30, 20, 10, 255 }));
  }
}

//! A coverage image is optional: one over the source limit costs the texture
//! only its coverage, with a warning, never the limit's error.
NOLINT_TEST_F(TexturePipelineEdgeTest, OversizedCoverageOnlyWarns)
{
  const auto dir = oxygen::testing::ScopedTempDir {};
  const auto mask = dir.Path() / "mask.bmp";
  const auto mask_bytes = MakeBmp(8, 8);
  oxygen::cooker::test::WriteBytes(mask, mask_bytes);
  const auto reader = oxygen::content::import::CreateAsyncFileReader(
    loop_.Driver(), oxygen::serio::ByteCount { mask_bytes.size() - 1U });

  const auto result = oxygen::cooker::test::RunPipelineOnce<TexturePipeline>(
    loop_, CoveredItem({ .source_path = mask }), pool_,
    TexturePipeline::Config {
      .queue_capacity = 4,
      .worker_count = 1,
      .file_reader = oxygen::observer_ptr { reader.get() },
      .on_io_duration = {},
    });

  ASSERT_TRUE(result.success);
  ASSERT_EQ(result.diagnostics.size(), 1U);
  EXPECT_EQ(result.diagnostics.front().code,
    oxygen::content::import::import_codes::kTextureCoverageUnused);
  EXPECT_EQ(result.diagnostics.front().severity,
    oxygen::content::import::ImportSeverity::kWarning);
  EXPECT_EQ(FirstTexel(result), (std::array<uint8_t, 4> { 30, 20, 10, 255 }));
}

//! A transparency map gives one minus its value, scaled; a mask whose alpha
//! is not opaque holds its value there.
NOLINT_TEST_F(TexturePipelineEdgeTest, CoverageTakesItsMapping)
{
  constexpr auto kHalf = uint8_t { 128 };
  const auto grey = std::array {
    std::byte { kHalf },
    std::byte { kHalf },
    std::byte { kHalf },
    std::byte { 255 },
  };
  const auto cutout = std::array {
    std::byte { 0 },
    std::byte { 0 },
    std::byte { 0 },
    std::byte { 64 },
  };

  const auto transparency = RunOnce(CoveredItem({
    .source = MakeSourceBytes(MakeWebp(1, 1, grey)),
    .mapping = { .factor = 1.0F, .inverted = true },
  }));
  const auto in_alpha = RunOnce(
    CoveredItem({ .source = MakeSourceBytes(MakeWebp(1, 1, cutout)) }));

  ASSERT_TRUE(transparency.success);
  ASSERT_TRUE(in_alpha.success);
  EXPECT_EQ(FirstTexel(transparency).back(), 127U);
  EXPECT_EQ(FirstTexel(in_alpha).back(), 64U);
}

} // namespace
