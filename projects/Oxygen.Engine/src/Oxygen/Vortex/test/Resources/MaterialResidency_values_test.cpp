//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <tuple>
#include <vector>

#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Core/Bindless/Generated.BindlessAbi.h>
#include <Oxygen/Core/Bindless/Types.h>
#include <Oxygen/Core/Types/TextureSampling.h>
#include <Oxygen/Core/Types/TextureType.h>
#include <Oxygen/Data/MaterialTextureSlot.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Vortex/Resources/MaterialResidency.h>
#include <Oxygen/Vortex/Resources/ResidentMaterials.h>
#include <Oxygen/Vortex/Resources/ResidentTextures.h>
#include <Oxygen/Vortex/test/Fakes/Graphics.h>
#include <Oxygen/Vortex/test/Fixtures/MaterialResidencyTest.h>

namespace {

using oxygen::kInvalidShaderVisibleIndex;
using oxygen::ShaderVisibleIndex;
using oxygen::content::ResourceKey;
using TextureState = oxygen::vortex::resources::ResidentTexture::State;

constexpr auto kBaseColor = ResourceKey { 1001U };
constexpr auto kNormal = ResourceKey { 1002U };

//! What shaders know of materials, and what is sent for it.
class MaterialValuesTest
  : public oxygen::vortex::testing::MaterialResidencyTest { };

//=== What is one material ==================================================//

NOLINT_TEST_F(MaterialValuesTest, SameMaterialKeepsItsRow)
{
  const auto material = MakeMaterial("stone", {}, { kBaseColor, kNormal });
  const auto handle = Ask(material);
  ASSERT_TRUE(Contains(handle));
  const auto holds = Textures().HoldCount();

  EXPECT_EQ(Ask(material), handle);
  BeginFrame();
  EXPECT_EQ(Ask(material), handle);
  EXPECT_EQ(Textures().HoldCount(), holds);
}

NOLINT_TEST_F(MaterialValuesTest, EqualMaterialsShareARow)
{
  EXPECT_EQ(Ask(MakeMaterial("a", {}, { kBaseColor, kNormal })),
    Ask(MakeMaterial("b", {}, { kBaseColor, kNormal })));
}

NOLINT_TEST_F(MaterialValuesTest, AnotherTextureGivesAnotherRow)
{
  const auto handle = Ask(MakeMaterial("a", {}, { kBaseColor, kNormal }));

  EXPECT_NE(Ask(MakeMaterial("b", {}, { kNormal, kBaseColor })), handle);
  EXPECT_NE(Ask(MakeMaterial("c", {}, { kBaseColor })), handle);
}

//! The smallest difference in any value counts: nobody ever sees the color of
//! another material.
NOLINT_TEST_F(MaterialValuesTest, NearlyEqualMaterialsHaveTheirOwnRows)
{
  auto desc = Desc {};
  desc.flags |= oxygen::data::pak::render::kMaterialFlag_ProceduralGrid;
  desc.base_color[0] = 0.5F;
  desc.emissive_factor[0] = 9.7F;
  desc.grid_spacing[0] = 1.0F;
  desc.grid_spacing[1] = 1.0F;
  const auto grow = [](float& value) -> void {
    value = std::nextafter(value, std::numeric_limits<float>::infinity());
  };
  const auto changes = std::array<std::function<void(Desc&)>, 7U> {
    [](Desc&) -> void { },
    [&](Desc& d) -> void { grow(d.base_color[0]); },
    [&](Desc& d) -> void { grow(d.normal_scale); },
    [&](Desc& d) -> void { grow(d.emissive_factor[0]); },
    [&](Desc& d) -> void { grow(d.emissive_factor[1]); },
    [&](Desc& d) -> void { grow(d.texture_sampling[0].uv_offset[0]); },
    [&](Desc& d) -> void { grow(d.grid_spacing[1]); },
  };

  auto handles = std::vector<oxygen::vortex::sceneprep::MaterialHandle> {};
  for (const auto& change : changes) {
    auto changed = desc;
    change(changed);
    const auto handle
      = Ask(MakeMaterial(std::to_string(handles.size()), changed));
    ASSERT_TRUE(Contains(handle));
    EXPECT_FALSE(std::ranges::contains(handles, handle))
      << "change " << handles.size();
    handles.push_back(handle);
  }
}

NOLINT_TEST_F(MaterialValuesTest, ImpossibleValuesGiveNoRow)
{
  auto bright = Desc {};
  bright.base_color[1] = 11.0F;
  auto broken = Desc {};
  broken.normal_scale = std::numeric_limits<float>::quiet_NaN();
  auto endless = Desc {};
  endless.flags |= oxygen::data::pak::render::kMaterialFlag_ProceduralGrid;
  endless.grid_spacing[0] = 0.0F;

  EXPECT_FALSE(Ask(MakeMaterial("bright", bright)).IsValid());
  EXPECT_FALSE(Ask(MakeMaterial("broken", broken)).IsValid());
  EXPECT_FALSE(Ask(MakeMaterial("endless", endless)).IsValid());
  EXPECT_FALSE(Ask(nullptr).IsValid());
  EXPECT_TRUE(Residency().Materials().ShadingConstants().empty());
}

//=== What a row says =======================================================//

NOLINT_TEST_F(MaterialValuesTest, EachSlotHasItsOwnSampling)
{
  using oxygen::TextureAddress;
  using oxygen::TextureFilter;
  using oxygen::data::MaterialTextureSlot;
  constexpr auto kSlots = std::array {
    MaterialTextureSlot::kBaseColor,
    MaterialTextureSlot::kNormal,
    MaterialTextureSlot::kMetallic,
    MaterialTextureSlot::kRoughness,
    MaterialTextureSlot::kAmbientOcclusion,
    MaterialTextureSlot::kEmissive,
  };
  auto desc = Desc {};
  for (const auto slot : kSlots) {
    const auto n = static_cast<float>(slot) + 1.0F;
    desc.texture_sampling[static_cast<std::size_t>(slot)] = {
      .uv_scale = { 2.0F * n, 3.0F * n },
      .uv_offset = { 0.25F * n, -0.5F * n },
      .uv_rotation_radians = 0.1F * n,
      .uv_set = static_cast<std::uint8_t>(static_cast<std::uint8_t>(slot) % 2U),
      .address_u = static_cast<std::uint8_t>(TextureAddress::kClamp),
      .address_v
      = static_cast<std::uint8_t>(static_cast<std::uint8_t>(slot) % 3U),
      .mag_filter = static_cast<std::uint8_t>(TextureFilter::kNearest),
    };
  }

  const auto& shading = ShadingOf(Ask(MakeMaterial("sampled", desc)));

  const auto samplings = std::array {
    shading.base_color_sampling,
    shading.normal_sampling,
    shading.metallic_sampling,
    shading.roughness_sampling,
    shading.ambient_occlusion_sampling,
    shading.emissive_sampling,
  };
  for (std::size_t index = 0U; index < samplings.size(); ++index) {
    SCOPED_TRACE(index);
    const auto& sampling = samplings.at(index);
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
        .address_u = TextureAddress::kClamp,
        .address_v = static_cast<TextureAddress>(index % 3U),
        .mag_filter = TextureFilter::kNearest,
      }));
  }
}

NOLINT_TEST_F(MaterialValuesTest, SamplingIsTrilinearUnlessTheMaterialSaysSo)
{
  const auto& shading = ShadingOf(Ask(MakeMaterial("plain")));

  EXPECT_EQ(shading.base_color_sampling.sampler_index.get(),
    oxygen::bindless::generated::kTextureSamplerTableIndex
      + oxygen::TextureSamplerOffset({}));
  EXPECT_EQ(shading.base_color_sampling.uv_set, 0U);
}

NOLINT_TEST_F(MaterialValuesTest, GridHasItsOwnTable)
{
  auto desc = Desc {};
  desc.flags |= oxygen::data::pak::render::kMaterialFlag_ProceduralGrid;
  desc.base_color[0] = 0.8F;
  desc.grid_spacing[0] = 2.5F;
  desc.grid_spacing[1] = 4.0F;
  desc.grid_major_every = 8U;
  desc.grid_minor_color[3] = 0.4F;

  const auto handle = Ask(MakeMaterial("grid", desc));

  EXPECT_FLOAT_EQ(ShadingOf(handle).base_color.x, 0.8F);
  EXPECT_FLOAT_EQ(GridOf(handle).grid_spacing.x, 2.5F);
  EXPECT_FLOAT_EQ(GridOf(handle).grid_spacing.y, 4.0F);
  EXPECT_EQ(GridOf(handle).grid_major_every, 8U);
  EXPECT_FLOAT_EQ(GridOf(handle).grid_minor_color.w, 0.4F);
  ASSERT_EQ(SendAndCount(), 1U);
  EXPECT_TRUE(Residency().GetMaterialShadingSrvIndex().IsValid());
  EXPECT_TRUE(Residency().GetProceduralGridMaterialsSrvIndex().IsValid());
  EXPECT_NE(Residency().GetProceduralGridMaterialsSrvIndex(),
    Residency().GetMaterialShadingSrvIndex());
}

//=== Its textures ==========================================================//

NOLINT_TEST_F(MaterialValuesTest, MaterialShowsItsTextures)
{
  const auto& shading
    = ShadingOf(Ask(MakeMaterial("stone", {}, { kBaseColor, kNormal })));

  EXPECT_EQ(
    shading.base_color_texture_index, Textures().Hold(kBaseColor)->index);
  EXPECT_EQ(shading.normal_texture_index, Textures().Hold(kNormal)->index);
  EXPECT_EQ(shading.metallic_texture_index, kInvalidShaderVisibleIndex);
}

NOLINT_TEST_F(MaterialValuesTest, MaterialThatSamplesNothingHoldsNoTexture)
{
  auto desc = Desc {};
  desc.flags = oxygen::data::pak::render::kMaterialFlag_NoTextureSampling;

  const auto& shading = ShadingOf(Ask(MakeMaterial("paint", desc)));

  EXPECT_EQ(Textures().HoldCount(), 0U);
  EXPECT_EQ(shading.base_color_texture_index, kInvalidShaderVisibleIndex);
  EXPECT_EQ(shading.normal_texture_index, kInvalidShaderVisibleIndex);
  EXPECT_EQ(shading.metallic_texture_index, kInvalidShaderVisibleIndex);
  EXPECT_EQ(shading.roughness_texture_index, kInvalidShaderVisibleIndex);
  EXPECT_EQ(
    shading.ambient_occlusion_texture_index, kInvalidShaderVisibleIndex);
}

//! White stands in for a picture that is on its way. It would be a wrong
//! normal, so that slot waits. When the texture arrives, only it and the
//! materials that use it change.
NOLINT_TEST_F(MaterialValuesTest, ArrivingTextureChangesItsMaterialsOnly)
{
  const auto white = ShaderVisibleIndex { 500U };
  const auto coming = oxygen::vortex::resources::ResidentTexture {
    .index = white,
    .state = TextureState::kComing,
  };
  Textures().Show(kBaseColor, coming);
  Textures().Show(kNormal, coming);
  BeginFrame();
  const auto material = MakeMaterial("a", {}, { kBaseColor, kNormal });
  const auto other_material = MakeMaterial("b", {}, { ResourceKey { 1003U } });
  const auto handle = Ask(material);
  const auto other = Ask(other_material);
  const auto& materials = Residency().Materials();
  EXPECT_EQ(ShadingOf(handle).base_color_texture_index, white);
  EXPECT_EQ(ShadingOf(handle).normal_texture_index, kInvalidShaderVisibleIndex);
  const auto before = materials.RevisionOf(handle);
  const auto other_before = materials.RevisionOf(other);
  EXPECT_EQ(SendAndCount(), 2U);

  const auto normal = ShaderVisibleIndex { 501U };
  Textures().Show(kNormal, { .index = normal, .state = TextureState::kReady });
  BeginFrame();

  EXPECT_EQ(ShadingOf(handle).base_color_texture_index, white);
  EXPECT_EQ(ShadingOf(handle).normal_texture_index, normal);
  EXPECT_NE(materials.RevisionOf(handle), before);
  EXPECT_EQ(materials.LatestRevision(), materials.RevisionOf(handle));
  EXPECT_EQ(materials.RevisionOf(other), other_before);
  EXPECT_EQ(SendAndCount(), 1U);
}

NOLINT_TEST_F(MaterialValuesTest, TextureThatNoMaterialUsesSendsNothing)
{
  const auto material = MakeMaterial("a", {}, { kBaseColor });
  const auto handle = Ask(material);
  const auto revision = Residency().Materials().RevisionOf(handle);
  EXPECT_EQ(SendAndCount(), 1U);

  Textures().Show(kNormal,
    { .index = ShaderVisibleIndex { 501U }, .state = TextureState::kReady });
  BeginFrame();

  EXPECT_EQ(Residency().Materials().RevisionOf(handle), revision);
  EXPECT_EQ(SendAndCount(), 0U);
}

//! Shaders read a 2D texture in each slot, so a cube shows the error texture.
NOLINT_TEST_F(MaterialValuesTest, TextureOfAnotherShapeShowsTheError)
{
  Textures().Show(kBaseColor,
    {
      .index = ShaderVisibleIndex { 501U },
      .state = TextureState::kReady,
      .type = oxygen::TextureType::kTextureCube,
    });

  EXPECT_EQ(ShadingOf(Ask(MakeMaterial("a", {}, { kBaseColor })))
              .base_color_texture_index,
    Textures().Hold(ResourceKey::kError)->index);
}

//=== Sending ===============================================================//

//! A material that a later view asks for is there for the draws of that view.
NOLINT_TEST_F(MaterialValuesTest, EachMaterialIsSentOnce)
{
  const auto first = MakeMaterial("a", {}, { kBaseColor });
  const auto second = MakeMaterial("b", {}, { kNormal });
  std::ignore = Ask(first);
  EXPECT_EQ(SendAndCount(), 1U);
  EXPECT_EQ(SendAndCount(), 0U);

  std::ignore = Ask(second);
  EXPECT_EQ(SendAndCount(), 1U);
  BeginFrame();
  EXPECT_EQ(SendAndCount(), 0U);
}

NOLINT_TEST_F(MaterialValuesTest, MaterialsThatCouldNotBeSentAreTriedAgain)
{
  const auto first = MakeMaterial("a", {}, { kBaseColor });
  const auto second = MakeMaterial("b", {}, { kNormal });
  std::ignore = Ask(first);
  Staging().SetFails(true);
  EXPECT_FALSE(SendAndCount().has_value());
  Staging().SetFails(false);

  std::ignore = Ask(second);
  Gfx().SetFailSubmission(true);
  EXPECT_FALSE(SendAndCount().has_value());
  Gfx().SetFailSubmission(false);

  BeginFrame();
  EXPECT_EQ(SendAndCount(), 2U);
  EXPECT_EQ(SendAndCount(), 0U);
}

//! The rows move to the larger table on the GPU, and are not sent again.
NOLINT_TEST_F(MaterialValuesTest, GrowingSendsOnlyTheNewMaterials)
{
  const auto first = MakeMaterial("first", {}, { kBaseColor });
  std::ignore = Ask(first);
  EXPECT_EQ(SendAndCount(), 1U);
  const auto table = Residency().GetMaterialShadingSrvIndex();

  constexpr auto kMore = 200U;
  auto more = std::vector<Material> {};
  for (auto i = 0U; i < kMore; ++i) {
    auto desc = Desc {};
    desc.normal_scale = static_cast<float>(i);
    more.push_back(MakeMaterial("more-" + std::to_string(i), desc));
    ASSERT_TRUE(Contains(Ask(more.back())));
  }
  EXPECT_EQ(SendAndCount(), kMore);
  EXPECT_NE(Residency().GetMaterialShadingSrvIndex(), table);
}

//! Nothing is sent for a material that has left.
NOLINT_TEST_F(MaterialValuesTest, MaterialThatLeavesSendsNothing)
{
  auto material = MakeMaterial("a", {}, { kBaseColor });
  const auto handle = Ask(material);
  EXPECT_EQ(SendAndCount(), 1U);

  material.reset();
  BeginFrame();
  ASSERT_FALSE(Contains(handle));
  EXPECT_EQ(SendAndCount(), 0U);
}

} // namespace
