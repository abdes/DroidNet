//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/Pipelines/TexturePipeline.cpp,
//   Import/Internal/TextureCooker.cpp

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Cooker/Import/ImportCodes.h>
#include <Oxygen/Cooker/Import/Internal/ImportEventLoop.h>
#include <Oxygen/Cooker/Import/Internal/Pipelines/TexturePipeline.h>
#include <Oxygen/Cooker/Import/Internal/TextureCooker.h>
#include <Oxygen/Cooker/Import/TextureImportDesc.h>
#include <Oxygen/Cooker/Import/TextureImportTypes.h>
#include <Oxygen/Cooker/Import/TexturePackingPolicy.h>
#include <Oxygen/Cooker/Import/TextureSourceAssembly.h>
#include <Oxygen/Cooker/test/Support/PipelineHarness.h>
#include <Oxygen/Cooker/test/Support/TestImages.h>
#include <Oxygen/Core/Types/Format.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/OxCo/ThreadPool.h>
#include <Oxygen/Serio/ByteBuffer.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::Format;
using oxygen::TextureType;
using oxygen::co::ThreadPool;
using oxygen::content::import::Bc7Quality;
using oxygen::content::import::CookTexture;
using oxygen::content::import::ImportEventLoop;
using oxygen::content::import::MipPolicy;
using oxygen::content::import::TextureImportDesc;
using oxygen::content::import::TexturePipeline;
using oxygen::content::import::TextureSourceSet;
using oxygen::content::import::TightPackedPolicy;
using oxygen::cooker::test::RunPipelineOnce;

namespace {

//=== Test Utilities
//===---------------------------------------------------------//

using oxygen::cooker::test::MakeBmp;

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
  TexturePipeline::SourceContent source) -> TexturePipeline::WorkItem
{
  return TexturePipeline::WorkItem {
    .source_id = desc.source_id,
    .texture_id = std::move(texture_id),
    .source_key = nullptr,
    .desc = std::move(desc),
    .packing_policy_id = std::string(TightPackedPolicy::Instance().Id()),
    .output_format_policy = TexturePipeline::OutputFormatPolicy::kExplicit,
    .failure_policy = TexturePipeline::FailurePolicy::kStrict,
    .source = std::move(source),
    .stop_token = {},
  };
}

//=== Basic Parity Tests
//===-----------------------------------------------------//

class TexturePipelineNonRegTest : public testing::Test {
protected:
  ImportEventLoop loop_;
  ThreadPool pool_ { loop_, 2 };
};

NOLINT_TEST_F(TexturePipelineNonRegTest, CollectParityWithSyncCookerMatches)
{
  TextureImportDesc desc;
  desc.source_id = "parity.bmp";
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.mip_policy = MipPolicy::kNone;

  const auto bytes = GetTestImageBytes();
  const auto sync = CookTexture(bytes, desc, TightPackedPolicy::Instance());
  ASSERT_HAS_VALUE(sync);

  auto source_bytes
    = MakeSourceBytes(std::vector<std::byte>(bytes.begin(), bytes.end()));

  const auto result = RunPipelineOnce<TexturePipeline>(loop_,
    MakeWorkItem(desc, "parity.bmp", std::move(source_bytes)), pool_,
    TexturePipeline::Config {
      .queue_capacity = 4,
      .worker_count = 1,
    });

  EXPECT_TRUE(result.success);
  ASSERT_HAS_VALUE(result.cooked);
  EXPECT_TRUE(result.diagnostics.empty());
  EXPECT_TRUE(
    std::ranges::equal(result.cooked->payload.Bytes(), sync->payload.Bytes()));
  EXPECT_EQ(result.cooked->desc.width, sync->desc.width);
  EXPECT_EQ(result.cooked->desc.height, sync->desc.height);
  EXPECT_EQ(result.cooked->desc.format, sync->desc.format);
  EXPECT_EQ(result.cooked->desc.mip_levels, sync->desc.mip_levels);
  EXPECT_EQ(result.cooked->payload.Sha256(), sync->payload.Sha256());
}

NOLINT_TEST_F(TexturePipelineNonRegTest, CollectDepthSlicesParityMatches)
{
  TextureImportDesc desc;
  desc.source_id = "volume.bmp";
  desc.texture_type = TextureType::kTexture3D;
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.mip_policy = MipPolicy::kNone;

  constexpr uint16_t kDepth = 2;
  const auto bytes = GetTestImageBytes();
  TextureSourceSet sources;
  for (uint16_t slice = 0; slice < kDepth; ++slice) {
    sources.AddDepthSlice(slice, ToBuffer(bytes), "slice.bmp");
  }
  const auto expected
    = CookTexture(sources, desc, TightPackedPolicy::Instance());
  ASSERT_HAS_VALUE(expected);

  const auto result = RunPipelineOnce<TexturePipeline>(loop_,
    MakeWorkItem(desc, "volume.bmp", std::move(sources)), pool_,
    TexturePipeline::Config {
      .queue_capacity = 4,
      .worker_count = 1,
    });

  EXPECT_TRUE(result.success);
  ASSERT_HAS_VALUE(result.cooked);
  EXPECT_TRUE(result.diagnostics.empty());
  EXPECT_TRUE(std::ranges::equal(
    result.cooked->payload.Bytes(), expected->payload.Bytes()));
  EXPECT_EQ(result.cooked->desc.depth, kDepth);
  EXPECT_EQ(result.cooked->desc.texture_type, TextureType::kTexture3D);
}

//! Two layers with an authored second mip cook like the sync cooker does.
NOLINT_TEST_F(TexturePipelineNonRegTest, CollectArrayMipsParityMatches)
{
  TextureImportDesc desc;
  desc.source_id = "array.bmp";
  desc.texture_type = TextureType::kTexture2DArray;
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.mip_policy = MipPolicy::kNone;

  const auto mip0 = MakeBmp(2, 2);
  const auto mip1 = MakeBmp(1, 1);
  TextureSourceSet sources;
  for (uint16_t layer = 0; layer < 2U; ++layer) {
    sources.AddMipLevel(layer, 0, ToBuffer(mip0), "mip0.bmp");
    sources.AddMipLevel(layer, 1, ToBuffer(mip1), "mip1.bmp");
  }
  const auto expected
    = CookTexture(sources, desc, TightPackedPolicy::Instance());
  ASSERT_HAS_VALUE(expected);

  const auto result = RunPipelineOnce<TexturePipeline>(loop_,
    MakeWorkItem(desc, "array.bmp", std::move(sources)), pool_,
    TexturePipeline::Config {
      .queue_capacity = 4,
      .worker_count = 1,
    });

  EXPECT_TRUE(result.success);
  ASSERT_HAS_VALUE(result.cooked);
  EXPECT_TRUE(result.diagnostics.empty());
  EXPECT_TRUE(std::ranges::equal(
    result.cooked->payload.Bytes(), expected->payload.Bytes()));
  EXPECT_EQ(result.cooked->desc.array_layers, 2U);
  EXPECT_EQ(result.cooked->desc.mip_levels, 2U);
}

NOLINT_TEST_F(
  TexturePipelineNonRegTest, CollectDepthSlicesWithGapEmitsDiagnostic)
{
  TextureImportDesc desc;
  desc.source_id = "volume_gap.bmp";
  desc.texture_type = TextureType::kTexture3D;
  desc.output_format = Format::kRGBA8UNorm;
  desc.bc7_quality = Bc7Quality::kNone;
  desc.mip_policy = MipPolicy::kNone;

  const auto bytes = GetTestImageBytes();
  TextureSourceSet sources;
  sources.AddDepthSlice(0, ToBuffer(bytes), "slice0.bmp");
  sources.AddDepthSlice(2, ToBuffer(bytes), "slice2.bmp");

  const auto result = RunPipelineOnce<TexturePipeline>(loop_,
    MakeWorkItem(desc, "volume_gap.bmp", std::move(sources)), pool_,
    TexturePipeline::Config {
      .queue_capacity = 4,
      .worker_count = 1,
    });

  EXPECT_FALSE(result.success);
  EXPECT_FALSE(result.cooked.has_value());
  ASSERT_EQ(result.diagnostics.size(), 1U);
  EXPECT_EQ(result.diagnostics.at(0).code,
    oxygen::content::import::import_codes::kTextureCookFailed);
}

} // namespace
