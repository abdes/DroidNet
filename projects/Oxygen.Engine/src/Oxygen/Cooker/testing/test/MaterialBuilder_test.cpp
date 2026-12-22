//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <limits>

#include <Oxygen/Content/Loaders/MaterialLoader.h>
#include <Oxygen/Cooker/testing/MaterialBuilder.h>
#include <Oxygen/Cooker/testing/ProductLoad.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Core/Meta/Data/ResourceIndex.h>
#include <Oxygen/Core/Types/ShaderType.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/CookedFormatError.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::content::loaders::LoadMaterialAsset;
using oxygen::cooker::testing::BuildRefusal;
using oxygen::cooker::testing::DescriptorRefused;
using oxygen::cooker::testing::LoadDescriptor;
using oxygen::cooker::testing::MaterialBuilder;
using oxygen::data::CookedDefect;
namespace data = oxygen::data;
namespace render = oxygen::data::pak::render;

using Code = DescriptorRefused::Code;

//! A material without anything set is opaque, has no shader and references
//! nothing.
NOLINT_TEST(MaterialBuilderTest, DefaultIsOpaqueAndReferencesNothing)
{
  const auto plain = MaterialBuilder { "Plain" };

  const auto references = plain.References();
  const auto read
    = LoadDescriptor(plain.Bytes(), references, LoadMaterialAsset);

  EXPECT_EQ(read->GetAssetName(), "Plain");
  EXPECT_EQ(read->GetMaterialDomain(), data::MaterialDomain::kOpaque);
  EXPECT_EQ(read->GetBaseColorTexture(), data::kNoResourceReference);
  EXPECT_TRUE(read->GetShaders().empty());
  EXPECT_TRUE(references.Resources().empty());
  EXPECT_TRUE(references.Keys().empty());
}

//! The record a test passes keeps its values.
NOLINT_TEST(MaterialBuilderTest, RecordKeepsItsValues)
{
  auto record = MaterialBuilder::Record();
  record.flags = render::kMaterialFlag_DoubleSided;
  record.normal_scale = 0.25F;

  const auto glass = MaterialBuilder { "Glass", record };
  const auto read
    = LoadDescriptor(glass.Bytes(), glass.References(), LoadMaterialAsset);

  EXPECT_TRUE(read->IsDoubleSided());
  EXPECT_FLOAT_EQ(read->GetNormalScale(), 0.25F);
}

//! Two slots bound to one texture row share one binding; another source's
//! texture is bound by its key.
NOLINT_TEST(MaterialBuilderTest, SlotsBindTheirTextures)
{
  constexpr auto kRow = oxygen::ResourceIndexT { 3U };
  const auto external
    = data::TextureKeyFromVirtualPath("/Props/Textures/Brick.otex");
  auto wood = MaterialBuilder { "Wood" };
  wood.Texture(&render::MaterialAssetDesc::base_color_texture, kRow)
    .Texture(&render::MaterialAssetDesc::normal_texture, kRow)
    .ExternalTexture(&render::MaterialAssetDesc::emissive_texture, external);

  const auto references = wood.References();
  const auto read = LoadDescriptor(wood.Bytes(), references, LoadMaterialAsset);

  EXPECT_EQ(references.Resources().size(), 2U);
  EXPECT_EQ(read->GetBaseColorTexture(), read->GetNormalTexture());
  const auto base_color
    = references.ResolveTexture(read->GetBaseColorTexture());
  const auto emissive = references.ResolveTexture(read->GetEmissiveTexture());
  ASSERT_HAS_VALUE(base_color);
  ASSERT_HAS_VALUE(emissive);
  EXPECT_EQ(*base_color, data::TextureTarget { kRow });
  EXPECT_EQ(*emissive, data::TextureTarget { external });
}

//! A pixel shader reads back as the material's only stage.
NOLINT_TEST(MaterialBuilderTest, PixelShaderReadsBack)
{
  auto wood = MaterialBuilder { "Wood" };
  wood.PixelShader("wood.hlsl", "Main", "ALPHA,LOD=2");

  const auto read
    = LoadDescriptor(wood.Bytes(), wood.References(), LoadMaterialAsset);

  ASSERT_EQ(read->GetShaders().size(), 1U);
  const auto& shader = read->GetShaders().front();
  EXPECT_EQ(shader.GetShaderType(), oxygen::ShaderType::kPixel);
  EXPECT_EQ(shader.GetSourcePath(), "wood.hlsl");
  EXPECT_EQ(shader.GetEntryPoint(), "Main");
  EXPECT_EQ(shader.GetDefines(), "ALPHA,LOD=2");
}

//! A material has a domain and flags the format defines, an emissive factor
//! that is a number, and shaders of the shaders directory.
NOLINT_TEST(MaterialBuilderTest, RefusesWhatTheLoaderRefuses)
{
  const auto refusal_of = [](const auto& change) -> auto {
    auto record = MaterialBuilder::Record();
    change(record);
    return BuildRefusal(
      [&record] -> auto { return MaterialBuilder { "Wood", record }.Bytes(); });
  };
  auto outside = MaterialBuilder { "Wood" };
  outside.PixelShader("../wood.hlsl");

  EXPECT_EQ(refusal_of([](render::MaterialAssetDesc& record) -> void {
    record.material_domain = 0xFFU;
  }),
    Code(CookedDefect::kInvalidValue));
  EXPECT_EQ(refusal_of([](render::MaterialAssetDesc& record) -> void {
    record.flags = 1U << 31U;
  }),
    Code(CookedDefect::kInvalidValue));
  EXPECT_EQ(refusal_of([](render::MaterialAssetDesc& record) -> void {
    record.emissive_factor[0] = std::numeric_limits<float>::quiet_NaN();
  }),
    Code(CookedDefect::kInvalidValue));
  EXPECT_EQ(BuildRefusal([&outside] -> auto { return outside.Bytes(); }),
    Code(CookedDefect::kInvalidPath));
}

} // namespace
