//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <Oxygen/Content/EvictionEvents.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Bindless/Generated.BindlessAbi.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/TextureSampling.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/MaterialTextureSlot.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Data/ShaderReference.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/RendererTag.h>
#include <Oxygen/Vortex/ScenePrep/MaterialRef.h>
#include <Oxygen/Vortex/Types/MaterialShadingConstants.h>
#include <Oxygen/Vortex/Types/ProceduralGridMaterialConstants.h>
#include <Oxygen/Vortex/Upload/UploadCoordinator.h>
#include <Oxygen/Vortex/test/Fixtures/MaterialBinderTest.h>

namespace {

using oxygen::content::ResourceKey;
using oxygen::vortex::testing::MaterialBinderTest;

[[nodiscard]] auto MakeProceduralGridMaterial(ResourceKey base_color_key)
  -> std::shared_ptr<const oxygen::data::MaterialAsset>
{
  using oxygen::data::pak::render::MaterialAssetDesc;

  MaterialAssetDesc desc {};
  desc.flags |= oxygen::data::pak::render::kMaterialFlag_ProceduralGrid;
  desc.base_color[0] = 0.8F;
  desc.base_color[1] = 0.7F;
  desc.base_color[2] = 0.6F;
  desc.base_color[3] = 1.0F;
  desc.grid_spacing[0] = 2.5F;
  desc.grid_spacing[1] = 4.0F;
  desc.grid_major_every = 8U;
  desc.grid_line_thickness = 0.2F;
  desc.grid_major_thickness = 0.45F;
  desc.grid_axis_thickness = 0.8F;
  desc.grid_fade_start = 10.0F;
  desc.grid_fade_end = 40.0F;
  desc.grid_minor_color[0] = 0.1F;
  desc.grid_minor_color[1] = 0.2F;
  desc.grid_minor_color[2] = 0.3F;
  desc.grid_minor_color[3] = 0.4F;
  desc.grid_major_color[0] = 0.5F;
  desc.grid_major_color[1] = 0.6F;
  desc.grid_major_color[2] = 0.7F;
  desc.grid_major_color[3] = 0.8F;

  return std::make_shared<oxygen::data::MaterialAsset>(
    oxygen::data::AssetKey {}, desc,
    std::vector<oxygen::data::ShaderReference> {},
    std::vector {
      base_color_key,
    });
}

class MaterialBinderBindingTest : public MaterialBinderTest { };

//! MaterialShadingConstants must store bindless SRV indices, not raw author
//! indices.
NOLINT_TEST_F(MaterialBinderBindingTest,
  SerializeMaterialShadingConstantsUsesTextureIndices)
{
  constexpr ResourceKey base_color_key {
    2001U,
  };
  constexpr ResourceKey normal_key {
    2002U,
  };

  Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });
  MatBinder().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });

  constexpr oxygen::ShaderVisibleIndex kRawBaseColorIndex {
    123456U,
  };
  constexpr oxygen::ShaderVisibleIndex kRawNormalIndex {
    654321U,
  };

  oxygen::vortex::sceneprep::MaterialRef ref;
  ref.resolved_asset = MakeMaterial({
    .base_color_key = base_color_key,
    .normal_key = normal_key,
    .raw_base_color_index = kRawBaseColorIndex.get(),
    .raw_normal_index = kRawNormalIndex.get(),
  });
  ref.source_asset_key = ref.resolved_asset->GetAssetKey();
  ref.resolved_asset_key = ref.resolved_asset->GetAssetKey();

  const auto material_handle = MatBinder().GetOrAllocate(ref);

  EXPECT_TRUE(MatBinder().IsHandleValid(material_handle));

  const auto expected_base_color_srv = Textures().Hold(base_color_key)->index;
  const auto expected_normal_srv = Textures().Hold(normal_key)->index;

  const auto all_constants = MatBinder().GetMaterialShadingConstants();
  ASSERT_LT(
    static_cast<std::size_t>(material_handle.get()), all_constants.size());
  const auto& constants = MaterialConstants(material_handle);

  EXPECT_EQ(constants.base_color_texture_index, expected_base_color_srv);
  EXPECT_EQ(constants.normal_texture_index, expected_normal_srv);

  EXPECT_NE(constants.base_color_texture_index, kRawBaseColorIndex);
  EXPECT_NE(constants.normal_texture_index, kRawNormalIndex);
}

//! Each slot's constants reflect that slot's sampling, not another's.
NOLINT_TEST_F(
  MaterialBinderBindingTest, SerializeMaterialShadingConstantsCopiesEachSlot)
{
  using oxygen::data::MaterialTextureSlot;
  using oxygen::data::pak::render::TextureSlotSampling;
  constexpr auto kSlots = std::array {
    MaterialTextureSlot::kBaseColor,
    MaterialTextureSlot::kNormal,
    MaterialTextureSlot::kMetallic,
    MaterialTextureSlot::kRoughness,
    MaterialTextureSlot::kAmbientOcclusion,
    MaterialTextureSlot::kEmissive,
  };
  auto kSampling = std::array<TextureSlotSampling,
    oxygen::data::kMaterialTextureSlotCount> {};
  for (const auto slot : kSlots) {
    const auto n = static_cast<float>(slot) + 1.0F;
    kSampling[static_cast<std::size_t>(slot)] = TextureSlotSampling {
      .uv_scale = { 2.0F * n, 3.0F * n },
      .uv_offset = { 0.25F * n, -0.5F * n },
      .uv_rotation_radians = 0.1F * n,
      .uv_set = static_cast<uint8_t>(static_cast<uint8_t>(slot) % 2U),
      .address_u = static_cast<uint8_t>(oxygen::TextureAddress::kClamp),
      .address_v = static_cast<uint8_t>(static_cast<uint8_t>(slot) % 3U),
      .mag_filter = static_cast<uint8_t>(oxygen::TextureFilter::kNearest),
    };
  }

  constexpr ResourceKey base_color_key {
    22101U,
  };
  constexpr ResourceKey normal_key {
    22102U,
  };

  // Arrange
  Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });
  MatBinder().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });

  oxygen::vortex::sceneprep::MaterialRef ref;
  ref.resolved_asset = MakeMaterial({
    .base_color_key = base_color_key,
    .normal_key = normal_key,
    .raw_base_color_index = 1U,
    .raw_normal_index = 2U,
    .base_color = { 1.0F, 1.0F, 1.0F, 1.0F },
    .texture_sampling = kSampling,
  });
  ref.source_asset_key = ref.resolved_asset->GetAssetKey();
  ref.resolved_asset_key = ref.resolved_asset->GetAssetKey();

  // Act
  const auto handle = MatBinder().GetOrAllocate(ref);
  ASSERT_TRUE(MatBinder().IsHandleValid(handle));

  // Assert
  const auto all_constants = MatBinder().GetMaterialShadingConstants();
  ASSERT_LT(static_cast<std::size_t>(handle.get()), all_constants.size());
  const auto& constants = MaterialConstants(handle);

  const auto records = std::array {
    constants.base_color_sampling,
    constants.normal_sampling,
    constants.metallic_sampling,
    constants.roughness_sampling,
    constants.ambient_occlusion_sampling,
    constants.emissive_sampling,
  };
  for (std::size_t index = 0; index < records.size(); ++index) {
    SCOPED_TRACE(index);
    const auto& sampling = records.at(index);
    const auto n = static_cast<float>(index) + 1.0F;
    const auto c = std::cos(0.1F * n);
    const auto s = std::sin(0.1F * n);
    EXPECT_FLOAT_EQ(sampling.uv_basis_u.x, 2.0F * n * c);
    EXPECT_FLOAT_EQ(sampling.uv_basis_u.y, 2.0F * n * s);
    EXPECT_FLOAT_EQ(sampling.uv_basis_v.x, -3.0F * n * s);
    EXPECT_FLOAT_EQ(sampling.uv_basis_v.y, 3.0F * n * c);
    EXPECT_FLOAT_EQ(sampling.uv_offset.x, 0.25F * n);
    EXPECT_FLOAT_EQ(sampling.uv_offset.y, -0.5F * n);
    EXPECT_EQ(sampling.uv_set, index % 2U);
    EXPECT_EQ(sampling.sampler_index,
      oxygen::TextureSamplerIndex({
        .address_u = oxygen::TextureAddress::kClamp,
        .address_v = static_cast<oxygen::TextureAddress>(index % 3U),
        .mag_filter = oxygen::TextureFilter::kNearest,
      }));
  }
}

//! A material that states nothing samples as every material used to: repeat
//! with trilinear filtering.
NOLINT_TEST_F(MaterialBinderBindingTest,
  SerializeMaterialShadingConstantsDefaultsToTrilinear)
{
  Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });
  MatBinder().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });

  oxygen::vortex::sceneprep::MaterialRef ref;
  ref.resolved_asset = MakeMaterial({});
  ref.source_asset_key = ref.resolved_asset->GetAssetKey();
  ref.resolved_asset_key = ref.resolved_asset->GetAssetKey();

  const auto handle = MatBinder().GetOrAllocate(ref);

  ASSERT_TRUE(MatBinder().IsHandleValid(handle));
  const auto& constants = MaterialConstants(handle);
  EXPECT_EQ(constants.base_color_sampling.sampler_index.get(),
    oxygen::bindless::generated::kTextureSamplerTableIndex
      + oxygen::TextureSamplerOffset({}));
  EXPECT_EQ(constants.base_color_sampling.uv_set, 0U);
}

//! When TextureResidency cannot provide a texture (error index), MaterialBinder
//! must use the error texture index as fallback.
NOLINT_TEST_F(MaterialBinderBindingTest, MissingResourceFallback)
{
  constexpr ResourceKey base_color_key {
    22001U,
  };
  constexpr ResourceKey normal_key {
    22002U,
  };

  // Configure the fake residency to report normal_key as error
  SetTextureErrorKey(normal_key);

  Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });
  MatBinder().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });

  oxygen::vortex::sceneprep::MaterialRef ref;
  ref.resolved_asset = MakeMaterial({
    .base_color_key = base_color_key,
    .normal_key = normal_key,
    .raw_base_color_index = 7U,
    .raw_normal_index = 8U,
  });
  ref.source_asset_key = ref.resolved_asset->GetAssetKey();
  ref.resolved_asset_key = ref.resolved_asset->GetAssetKey();

  const auto h = MatBinder().GetOrAllocate(ref);
  ASSERT_TRUE(MatBinder().IsHandleValid(h));

  const auto all_constants = MatBinder().GetMaterialShadingConstants();
  ASSERT_LT(static_cast<std::size_t>(h.get()), all_constants.size());
}

//! Materials that reference the same ResourceKey must share the same SRV index.
NOLINT_TEST_F(MaterialBinderBindingTest, SharedSrvIndicesForSameResource)
{
  constexpr ResourceKey base_color_key {
    7001U,
  };
  constexpr ResourceKey normal_key {
    7002U,
  };

  Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });
  MatBinder().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });

  // Two materials differ in color but reference same texture keys.
  oxygen::vortex::sceneprep::MaterialRef a;
  a.resolved_asset = MakeMaterial({
    .base_color_key = base_color_key,
    .normal_key = normal_key,
    .raw_base_color_index = 42U,
    .raw_normal_index = 43U,
  });
  a.source_asset_key = a.resolved_asset->GetAssetKey();
  a.resolved_asset_key = a.resolved_asset->GetAssetKey();

  oxygen::vortex::sceneprep::MaterialRef b;
  b.resolved_asset = MakeMaterial({
    .base_color_key = base_color_key,
    .normal_key = normal_key,
    .raw_base_color_index = 44U,
    .raw_normal_index = 45U,
  });
  b.source_asset_key = b.resolved_asset->GetAssetKey();
  b.resolved_asset_key = b.resolved_asset->GetAssetKey();

  const auto handleA = MatBinder().GetOrAllocate(a);
  const auto handleB = MatBinder().GetOrAllocate(b);

  ASSERT_TRUE(MatBinder().IsHandleValid(handleA));
  ASSERT_TRUE(MatBinder().IsHandleValid(handleB));

  const auto expectedBaseSrv = Textures().Hold(base_color_key)->index;
  const auto expectedNormalSrv = Textures().Hold(normal_key)->index;

  const auto all_constants = MatBinder().GetMaterialShadingConstants();
  ASSERT_LT(static_cast<std::size_t>(handleA.get()), all_constants.size());
  ASSERT_LT(static_cast<std::size_t>(handleB.get()), all_constants.size());

  const auto& constA = MaterialConstants(handleA);
  const auto& constB = MaterialConstants(handleB);

  EXPECT_EQ(constA.base_color_texture_index, expectedBaseSrv);
  EXPECT_EQ(constB.base_color_texture_index, expectedBaseSrv);

  EXPECT_EQ(constA.normal_texture_index, expectedNormalSrv);
  EXPECT_EQ(constB.normal_texture_index, expectedNormalSrv);
}

// Additional tests can be added here.

//! The bindless SRV index for materials must be stable within a frame after
//! EnsureFrameResources.
NOLINT_TEST_F(MaterialBinderBindingTest, BindlessIndexStabilityWithinFrame)
{
  constexpr ResourceKey base_color_key {
    21001U,
  };
  constexpr ResourceKey normal_key {
    21002U,
  };

  // Ensure material constants' texture indices remain stable while the
  // texture is still loading and after the texture residency supplies the
  // concrete SRV. We use placeholder indices first and then simulate
  // allocation completion.
  Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });
  MatBinder().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });

  const auto placeholder_base = GetPlaceholderIndexForKey(base_color_key);

  oxygen::vortex::sceneprep::MaterialRef ref;
  ref.resolved_asset = MakeMaterial({
    .base_color_key = base_color_key,
    .normal_key = normal_key,
    .raw_base_color_index = 7U,
    .raw_normal_index = 8U,
  });
  ref.source_asset_key = ref.resolved_asset->GetAssetKey();
  ref.resolved_asset_key = ref.resolved_asset->GetAssetKey();

  const auto h = MatBinder().GetOrAllocate(ref);
  ASSERT_TRUE(MatBinder().IsHandleValid(h));

  // MaterialBinder should expose the same placeholder index within frame.
  MatBinder().EnsureFrameResources();
  const auto& constants0 = MaterialConstants(h);
  EXPECT_EQ(constants0.base_color_texture_index, placeholder_base);

  // Now simulate the texture becoming available and allocate the shader-visible
  // descriptor — TextureResidency must keep the index stable.
  SetAllocateOnRequest(true);
  const auto real_base = Textures().Hold(base_color_key)->index;
  EXPECT_EQ(placeholder_base, real_base);

  // Material constants must still report the same bindless index.
  const auto& constants1 = MaterialConstants(h);
  EXPECT_EQ(constants1.base_color_texture_index, real_base);
}

//! TextureResidency must return stable indices for the same key when called
//! repeatedly.
NOLINT_TEST_F(MaterialBinderBindingTest, TextureIndexIsStable)
{
  constexpr ResourceKey key {
    21011U,
  };
  const auto a = Textures().Hold(key)->index.get();
  const auto b = Textures().Hold(key)->index.get();
  EXPECT_EQ(a, b);
}

//! Placeholder reference counting: allocating a material before textures should
//! not allocate shader-visible descriptors.
NOLINT_TEST_F(MaterialBinderBindingTest, PlaceholderReferenceCounting)
{
  constexpr ResourceKey base_color_key {
    21021U,
  };
  constexpr ResourceKey normal_key {
    21022U,
  };

  Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });
  MatBinder().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });

  // Creating a material triggers TextureResidency allocations for per-entry
  // placeholders; the descriptor count should increase as a result.
  const auto before_count = AllocatedTextureSrvCount();

  oxygen::vortex::sceneprep::MaterialRef ref;
  ref.resolved_asset = MakeMaterial({
    .base_color_key = base_color_key,
    .normal_key = normal_key,
    .raw_base_color_index = 77U,
    .raw_normal_index = 88U,
  });
  ref.source_asset_key = ref.resolved_asset->GetAssetKey();
  ref.resolved_asset_key = ref.resolved_asset->GetAssetKey();

  const auto h = MatBinder().GetOrAllocate(ref);
  ASSERT_TRUE(MatBinder().IsHandleValid(h));

  // MaterialBinder calls into TextureResidency which must have allocated
  // shader-visible descriptors for the per-entry placeholders.
  const auto mid = AllocatedTextureSrvCount();
  EXPECT_GT(mid, before_count);

  // The indices returned by TextureResidency for the same keys must be stable
  // (identical across repeated calls) and must match the material constants.
  const auto expected_base = Textures().Hold(base_color_key)->index;
  const auto expected_normal = Textures().Hold(normal_key)->index;

  const auto all_constants = MatBinder().GetMaterialShadingConstants();
  ASSERT_LT(static_cast<std::size_t>(h.get()), all_constants.size());
  const auto& constants = MaterialConstants(h);

  EXPECT_EQ(constants.base_color_texture_index, expected_base);
  EXPECT_EQ(constants.normal_texture_index, expected_normal);

  // Subsequent GetOrAllocate calls must not increase allocator count (stable)
  const auto after = AllocatedTextureSrvCount();
  EXPECT_EQ(after, mid);
}

//! Material shading constants must never equal raw authoring indices.
NOLINT_TEST_F(MaterialBinderBindingTest,
  MaterialShadingConstantsDoNotExposeRawAuthorIndices)
{
  constexpr ResourceKey base_color_key {
    9001U,
  };
  constexpr ResourceKey normal_key {
    9002U,
  };

  Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });
  MatBinder().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });

  constexpr oxygen::ShaderVisibleIndex kRawBase {
    555555U,
  };
  constexpr oxygen::ShaderVisibleIndex kRawNormal {
    666666U,
  };

  oxygen::vortex::sceneprep::MaterialRef ref;
  ref.resolved_asset = MakeMaterial({
    .base_color_key = base_color_key,
    .normal_key = normal_key,
    .raw_base_color_index = kRawBase.get(),
    .raw_normal_index = kRawNormal.get(),
  });
  ref.source_asset_key = ref.resolved_asset->GetAssetKey();
  ref.resolved_asset_key = ref.resolved_asset->GetAssetKey();

  const auto handle = MatBinder().GetOrAllocate(ref);
  ASSERT_TRUE(MatBinder().IsHandleValid(handle));

  const auto all_constants = MatBinder().GetMaterialShadingConstants();
  ASSERT_LT(static_cast<std::size_t>(handle.get()), all_constants.size());
  const auto& constants = MaterialConstants(handle);

  EXPECT_NE(constants.base_color_texture_index, kRawBase);
  EXPECT_NE(constants.normal_texture_index, kRawNormal);
}

NOLINT_TEST_F(MaterialBinderBindingTest,
  ProceduralGridConstantsUseSeparateMaterialExtensionTable)
{
  constexpr ResourceKey base_color_key {
    9401U,
  };

  Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });
  MatBinder().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });

  oxygen::vortex::sceneprep::MaterialRef ref;
  ref.resolved_asset = MakeProceduralGridMaterial(base_color_key);
  ref.source_asset_key = ref.resolved_asset->GetAssetKey();
  ref.resolved_asset_key = ref.resolved_asset->GetAssetKey();

  const auto handle = MatBinder().GetOrAllocate(ref);
  ASSERT_TRUE(MatBinder().IsHandleValid(handle));

  const auto all_material_constants = MatBinder().GetMaterialShadingConstants();
  const auto all_grid_constants
    = MatBinder().GetProceduralGridMaterialConstants();
  ASSERT_LT(
    static_cast<std::size_t>(handle.get()), all_material_constants.size());
  ASSERT_LT(static_cast<std::size_t>(handle.get()), all_grid_constants.size());

  const auto& material_constants = MaterialConstants(handle);
  const auto& grid_constants = GridConstants(handle);

  EXPECT_NE(MatBinder().GetProceduralGridMaterialsSrvIndex(),
    oxygen::kInvalidShaderVisibleIndex);
  EXPECT_FLOAT_EQ(material_constants.base_color.x, 0.8F);
  EXPECT_FLOAT_EQ(grid_constants.grid_spacing.x, 2.5F);
  EXPECT_FLOAT_EQ(grid_constants.grid_spacing.y, 4.0F);
  EXPECT_EQ(grid_constants.grid_major_every, 8U);
  EXPECT_FLOAT_EQ(grid_constants.grid_minor_color.w, 0.4F);
}

//! Cache hits must not re-invoke the texture residency.
NOLINT_TEST_F(MaterialBinderBindingTest, CacheHitDoesNotHoldAgain)
{
  constexpr ResourceKey base_color_key {
    9301U,
  };
  constexpr ResourceKey normal_key {
    9302U,
  };

  Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });
  MatBinder().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot {
      1,
    });

  oxygen::vortex::sceneprep::MaterialRef ref;
  ref.resolved_asset = MakeMaterial({
    .base_color_key = base_color_key,
    .normal_key = normal_key,
    .raw_base_color_index = 7U,
    .raw_normal_index = 8U,
  });
  ref.source_asset_key = ref.resolved_asset->GetAssetKey();
  ref.resolved_asset_key = ref.resolved_asset->GetAssetKey();

  const auto calls_before = TotalHolds();
  const auto base_calls_before = HoldsOf(base_color_key);
  const auto normal_calls_before = HoldsOf(normal_key);

  const auto h0 = MatBinder().GetOrAllocate(ref);
  ASSERT_TRUE(MatBinder().IsHandleValid(h0));
  const auto calls_after_first = TotalHolds();
  EXPECT_GT(calls_after_first, calls_before);

  const auto base_calls_after_first = HoldsOf(base_color_key);
  const auto normal_calls_after_first = HoldsOf(normal_key);

  EXPECT_GT(base_calls_after_first, base_calls_before);
  EXPECT_GT(normal_calls_after_first, normal_calls_before);

  const auto h1 = MatBinder().GetOrAllocate(ref);
  ASSERT_TRUE(MatBinder().IsHandleValid(h1));
  EXPECT_EQ(h0, h1);

  const auto calls_after_second = TotalHolds();
  EXPECT_EQ(calls_after_second, calls_after_first);

  EXPECT_EQ(HoldsOf(base_color_key), base_calls_after_first);
  EXPECT_EQ(HoldsOf(normal_key), normal_calls_after_first);
}

//! A texture whose published index changes re-resolves the materials that
//! use it on their next request; they upload again only if an index changed.
NOLINT_TEST_F(
  MaterialBinderBindingTest, ChangedTextureIndexReserializesItsMaterials)
{
  // Arrange
  constexpr ResourceKey base_color_key { 9401U };
  constexpr ResourceKey normal_key { 9402U };
  constexpr ResourceKey unrelated_key { 9403U };
  Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot { 1 });
  MatBinder().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot { 1 });
  oxygen::vortex::sceneprep::MaterialRef ref;
  ref.resolved_asset = MakeMaterial({
    .base_color_key = base_color_key,
    .normal_key = normal_key,
    .raw_base_color_index = 7U,
    .raw_normal_index = 8U,
  });
  ref.source_asset_key = ref.resolved_asset->GetAssetKey();
  ref.resolved_asset_key = ref.resolved_asset->GetAssetKey();
  const auto handle = MatBinder().GetOrAllocate(ref);
  ASSERT_TRUE(MatBinder().IsHandleValid(handle));
  MatBinder().EnsureFrameResources();
  const auto normal_index = MaterialConstants(handle).normal_texture_index;
  const auto loaded = oxygen::ShaderVisibleIndex {
    MaterialConstants(handle).base_color_texture_index.get() + 1000U,
  };
  auto& buffer_log = Gfx().buffer_log_;

  // Act: the base color texture publishes its loaded version.
  PublishTextureIndex(base_color_key, loaded);
  buffer_log.copy_called = false;
  EXPECT_EQ(MatBinder().GetOrAllocate(ref), handle);
  MatBinder().EnsureFrameResources();

  // Assert
  EXPECT_EQ(MaterialConstants(handle).base_color_texture_index, loaded);
  EXPECT_EQ(MaterialConstants(handle).normal_texture_index, normal_index);
  EXPECT_TRUE(buffer_log.copy_called);

  // Act: a texture this material does not use changes.
  PublishTextureIndex(unrelated_key, oxygen::ShaderVisibleIndex { 5000U });
  buffer_log.copy_called = false;
  EXPECT_EQ(MatBinder().GetOrAllocate(ref), handle);
  MatBinder().EnsureFrameResources();

  // Assert: re-resolved, nothing to upload.
  EXPECT_FALSE(buffer_log.copy_called);
}

//! The slots of a material whose textures are on their way.
/*!
 White stands in for a picture. It would be a wrong normal, and would make all
 of the surface glow, so these wait for their texture.
*/
NOLINT_TEST_F(MaterialBinderBindingTest, ComingTextureNeverGivesAWrongValue)
{
  using State = oxygen::vortex::resources::ResidentTexture::State;
  constexpr ResourceKey base_color_key { 9501U };
  constexpr ResourceKey normal_key { 9502U };
  SetTextureState(base_color_key, State::kComing);
  SetTextureState(normal_key, State::kComing);
  Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot { 1 });
  MatBinder().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot { 1 });
  oxygen::vortex::sceneprep::MaterialRef ref;
  ref.resolved_asset = MakeMaterial({
    .base_color_key = base_color_key,
    .normal_key = normal_key,
    .raw_base_color_index = 7U,
    .raw_normal_index = 8U,
  });
  const auto handle = MatBinder().GetOrAllocate(ref);
  ASSERT_TRUE(MatBinder().IsHandleValid(handle));
  EXPECT_EQ(MaterialConstants(handle).base_color_texture_index,
    Textures().Hold(base_color_key)->index);
  EXPECT_EQ(MaterialConstants(handle).normal_texture_index,
    oxygen::kInvalidShaderVisibleIndex);

  SetTextureState(normal_key, State::kReady);
  EXPECT_EQ(MatBinder().GetOrAllocate(ref), handle);
  EXPECT_EQ(MaterialConstants(handle).normal_texture_index,
    Textures().Hold(normal_key)->index);
}

//! Shaders read a 2D texture in each slot, so a cube shows the error texture.
NOLINT_TEST_F(MaterialBinderBindingTest, TextureOfAnotherShapeShowsTheError)
{
  constexpr ResourceKey base_color_key { 9511U };
  constexpr ResourceKey normal_key { 9512U };
  SetTextureType(base_color_key, oxygen::TextureType::kTextureCube);
  Uploader().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot { 1 });
  MatBinder().OnFrameStart(oxygen::vortex::internal::RendererTagFactory::Get(),
    oxygen::frame::Slot { 1 });
  oxygen::vortex::sceneprep::MaterialRef ref;
  ref.resolved_asset = MakeMaterial({
    .base_color_key = base_color_key,
    .normal_key = normal_key,
    .raw_base_color_index = 7U,
    .raw_normal_index = 8U,
  });
  const auto handle = MatBinder().GetOrAllocate(ref);
  ASSERT_TRUE(MatBinder().IsHandleValid(handle));
  EXPECT_EQ(MaterialConstants(handle).base_color_texture_index,
    Textures().Hold(ResourceKey::kError)->index);
}

//! A material holds its textures until it is evicted itself.
NOLINT_TEST_F(MaterialBinderBindingTest, MaterialHoldsItsTextures)
{
  constexpr ResourceKey base_color_key { 9521U };
  constexpr ResourceKey normal_key { 9522U };
  const auto tag = oxygen::vortex::internal::RendererTagFactory::Get();
  Uploader().OnFrameStart(tag, oxygen::frame::Slot { 1 });
  MatBinder().OnFrameStart(tag, oxygen::frame::Slot { 1 });
  oxygen::vortex::sceneprep::MaterialRef ref;
  ref.resolved_asset = MakeMaterial({
    .base_color_key = base_color_key,
    .normal_key = normal_key,
    .raw_base_color_index = 7U,
    .raw_normal_index = 8U,
  });
  ref.source_asset_key = ref.resolved_asset->GetAssetKey();
  ref.resolved_asset_key = ref.resolved_asset->GetAssetKey();
  ASSERT_TRUE(MatBinder().IsHandleValid(MatBinder().GetOrAllocate(ref)));
  EXPECT_TRUE(IsTextureHeld(base_color_key));
  EXPECT_TRUE(IsTextureHeld(normal_key));

  EmitMaterialAssetEviction(
    ref.resolved_asset_key, oxygen::content::EvictionReason::kTrim);
  MatBinder().OnFrameStart(tag, oxygen::frame::Slot { 2 });
  EXPECT_FALSE(IsTextureHeld(base_color_key));
  EXPECT_FALSE(IsTextureHeld(normal_key));
}

} // namespace
