//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Import/Internal/Jobs/TextureImportJob.cpp (subresource sources)

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include <Oxygen/Cooker/Cooked/CookedContent.h>
#include <Oxygen/Cooker/Import/ImportRequest.h>
#include <Oxygen/Cooker/Import/TextureSourceAssembly.h>
#include <Oxygen/Cooker/test/Support/Diagnostics.h>
#include <Oxygen/Cooker/test/Support/FileIo.h>
#include <Oxygen/Cooker/test/Support/ImportHarness.h>
#include <Oxygen/Cooker/test/Support/TestImages.h>
#include <Oxygen/Cooker/test/Support/TestPaths.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Data/PakFormat_core.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::content::import::test {
namespace {

  using oxygen::cooker::test::DiagnosticSummary;
  using oxygen::cooker::test::ImportServiceTest;
  using oxygen::cooker::test::MakeBmp;
  using oxygen::cooker::test::WriteBytes;

  class TextureImportJobTest : public ImportServiceTest {
  protected:
    //! A request for a texture whose subresources are `subresources`, one
    //! 2x2 file each.
    [[nodiscard]] auto LayeredRequest(const std::string& name,
      const std::vector<SubresourceId>& subresources) const -> ImportRequest
    {
      const auto folder = TempPath("source") / name;
      auto request = ImportRequest {};
      auto index = 0U;
      for (const auto& subresource : subresources) {
        const auto path = folder / ("part" + std::to_string(index++) + ".bmp");
        WriteBytes(path, MakeBmp(2, 2));
        request.additional_sources.push_back({
          .path = path,
          .subresource = subresource,
        });
      }
      request.source_path = request.additional_sources.front().path;
      request.cooked_root = CookedRoot();
      request.asset_virtual_path = "/Cooked/Textures/" + name + ".otex";
      request.source_mount_path
        = oxygen::cooker::test::SourceMountPath(request.source_path);
      return request;
    }

    //! The descriptor of the one texture the import cooked.
    [[nodiscard]] auto CookedTexture() const
      -> data::pak::core::TextureResourceDesc
    {
      const auto content = LoadInspection(CookedRoot());
      const auto& textures = content.ResourceTable(cooked::TableKind::kTexture);
      // Row zero is the fallback texture.
      EXPECT_EQ(textures.RowCount(), 2U);
      return textures.Row<data::pak::core::TextureResourceDesc>(
        ResourceIndexT { 1U });
    }
  };

  //! Sources of two layers cook one array texture.
  NOLINT_TEST_F(TextureImportJobTest, LayerSourcesCookAnArray)
  {
    const auto report = Import(LayeredRequest("Layers",
      {
        { .array_layer = 0, .mip_level = 0, .depth_slice = 0 },
        { .array_layer = 1, .mip_level = 0, .depth_slice = 0 },
      }));

    ASSERT_HAS_VALUE(report);
    ASSERT_TRUE(report->success) << DiagnosticSummary(report->diagnostics);
    const auto texture = CookedTexture();
    EXPECT_EQ(
      texture.texture_type, static_cast<uint8_t>(TextureType::kTexture2DArray));
    EXPECT_EQ(texture.array_layers, 2U);
  }

  //! Sources of three depth slices cook one volume.
  NOLINT_TEST_F(TextureImportJobTest, SliceSourcesCookAVolume)
  {
    const auto report = Import(LayeredRequest("Volume",
      {
        { .array_layer = 0, .mip_level = 0, .depth_slice = 0 },
        { .array_layer = 0, .mip_level = 0, .depth_slice = 1 },
        { .array_layer = 0, .mip_level = 0, .depth_slice = 2 },
      }));

    ASSERT_HAS_VALUE(report);
    ASSERT_TRUE(report->success) << DiagnosticSummary(report->diagnostics);
    const auto texture = CookedTexture();
    EXPECT_EQ(
      texture.texture_type, static_cast<uint8_t>(TextureType::kTexture3D));
    EXPECT_EQ(texture.depth, 3U);
  }

  //! A layer gap fails the import.
  NOLINT_TEST_F(TextureImportJobTest, LayerGapFails)
  {
    const auto report = Import(LayeredRequest("Gap",
      {
        { .array_layer = 0, .mip_level = 0, .depth_slice = 0 },
        { .array_layer = 2, .mip_level = 0, .depth_slice = 0 },
      }));

    ASSERT_HAS_VALUE(report);
    EXPECT_FALSE(report->success);
  }

} // namespace
} // namespace oxygen::content::import::test
