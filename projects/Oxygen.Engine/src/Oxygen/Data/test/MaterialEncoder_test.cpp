//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// Covers: Data/MaterialEncoder.h

#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>

#include <Oxygen/Content/Loaders/MaterialLoader.h>
#include <Oxygen/Cooker/testing/ProductLoad.h>
#include <Oxygen/Cooker/testing/ProductRefusal.h>
#include <Oxygen/Core/Types/ShaderType.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Data/MaterialEncoder.h>
#include <Oxygen/Data/PakFormat_render.h>
#include <Oxygen/Testing/GTest.h>

namespace {

namespace data = oxygen::data;
namespace render = oxygen::data::pak::render;
using data::EncodeMaterial;
using data::MaterialContent;
using oxygen::ShaderType;
using oxygen::content::loaders::LoadMaterialAsset;
using oxygen::cooker::testing::LoadDescriptor;
using oxygen::cooker::testing::MaterialRefusal;

//! An opaque material `Wood` without shaders.
auto Wood() -> MaterialContent
{
  auto content = MaterialContent {};
  content.record.header.name_offset = content.strings.Add("Wood");
  content.record.material_domain
    = static_cast<uint8_t>(data::MaterialDomain::kOpaque);
  return content;
}

//! A shader of `stage`, its strings in `content`.
auto Shader(MaterialContent& content, const ShaderType stage)
  -> render::ShaderReferenceDesc
{
  return {
    .shader_type = static_cast<uint8_t>(stage),
    .source_path_offset = content.strings.Add("wood.hlsl"),
    .entry_point_offset = content.strings.Add("Main"),
  };
}

//! `Wood` with a shader of each of `stages`.
auto WoodWith(const std::vector<ShaderType>& stages) -> MaterialContent
{
  auto content = Wood();
  for (const auto stage : stages) {
    content.shaders.push_back(Shader(content, stage));
  }
  return content;
}

NOLINT_TEST(MaterialEncoderTest, MaterialWithoutShadersReadsBack)
{
  const auto bytes = EncodeMaterial(Wood());

  EXPECT_EQ(MaterialRefusal(bytes), std::nullopt);
  const auto read
    = LoadDescriptor(bytes, data::AssetReferences {}, LoadMaterialAsset);
  EXPECT_EQ(read->GetAssetName(), "Wood");
  EXPECT_TRUE(read->GetShaders().empty());
}

//! The stages the material declares are those of its shaders, whatever its
//! record says.
NOLINT_TEST(MaterialEncoderTest, StagesComeFromTheShaders)
{
  auto content = WoodWith({ ShaderType::kVertex, ShaderType::kPixel });
  content.record.shader_stages = std::numeric_limits<uint32_t>::max();

  const auto bytes = EncodeMaterial(content);

  EXPECT_EQ(MaterialRefusal(bytes), std::nullopt);
  const auto read
    = LoadDescriptor(bytes, data::AssetReferences {}, LoadMaterialAsset);
  ASSERT_EQ(read->GetShaders().size(), 2U);
  EXPECT_EQ(read->GetShaders().front().GetShaderType(), ShaderType::kVertex);
  EXPECT_EQ(read->GetShaders().back().GetShaderType(), ShaderType::kPixel);
  EXPECT_EQ(read->GetShaders().back().GetEntryPoint(), "Main");
}

//! The record says which stages follow, not in which order: shaders out of
//! stage order, or two of one stage, cannot be told apart by a reader.
NOLINT_TEST(MaterialEncoderTest, RefusesShadersItsRecordCannotDescribe)
{
  const auto of_descending_stages
    = WoodWith({ ShaderType::kPixel, ShaderType::kVertex });
  const auto of_a_stage_twice
    = WoodWith({ ShaderType::kPixel, ShaderType::kPixel });
  auto of_no_stage_bit = WoodWith({ ShaderType::kPixel });
  of_no_stage_bit.shaders.front().shader_type
    = std::numeric_limits<uint32_t>::digits;

  EXPECT_THROW(static_cast<void>(EncodeMaterial(of_descending_stages)),
    std::invalid_argument);
  EXPECT_THROW(
    static_cast<void>(EncodeMaterial(of_a_stage_twice)), std::invalid_argument);
  EXPECT_THROW(
    static_cast<void>(EncodeMaterial(of_no_stage_bit)), std::invalid_argument);
}

} // namespace
