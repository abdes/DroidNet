//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Content/Loaders/MaterialLoader.h>
#include <Oxygen/Cooker/Import/Internal/AssetReferenceBuilder.h>
#include <Oxygen/Cooker/testing/MaterialBuilder.h>
#include <Oxygen/Cooker/testing/ProductLoad.h>
#include <Oxygen/Core/Meta/Data/ResourceIndex.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/ShaderType.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/DescriptorHash.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Data/MaterialEncoder.h>
#include <Oxygen/Data/PakFormat_render.h>

namespace oxygen::cooker::testing {

namespace {

  namespace render = data::pak::render;

} // namespace

auto MaterialBuilder::Record() -> render::MaterialAssetDesc
{
  auto record = render::MaterialAssetDesc {};
  record.material_domain = static_cast<uint8_t>(data::MaterialDomain::kOpaque);
  return record;
}

MaterialBuilder::MaterialBuilder(
  const std::string_view name, const render::MaterialAssetDesc record)
  : name_(name)
  , record_(record)
{
}

auto MaterialBuilder::Texture(const TextureSlot slot, const ResourceIndexT row)
  -> MaterialBuilder&
{
  textures_.emplace_back(slot, data::TextureTarget { row });
  return *this;
}

auto MaterialBuilder::ExternalTexture(
  const TextureSlot slot, const data::AssetKey& texture) -> MaterialBuilder&
{
  textures_.emplace_back(slot, data::TextureTarget { texture });
  return *this;
}

auto MaterialBuilder::PixelShader(std::string source, std::string entry,
  std::string defines) -> MaterialBuilder&
{
  pixel_shader_.emplace(Shader {
    .source = std::move(source),
    .entry = std::move(entry),
    .defines = std::move(defines),
  });
  return *this;
}

auto MaterialBuilder::Bytes() const -> std::vector<std::byte>
{
  auto content = data::MaterialContent { .record = record_ };
  auto& strings = content.strings;
  content.record.header.name_offset = strings.Add(name_);
  auto references = content::import::AssetReferenceBuilder {};
  for (const auto& [slot, target] : textures_) {
    content.record.*slot = references.AddTexture(target);
  }
  if (pixel_shader_.has_value()) {
    content.shaders.push_back({
      .shader_type = static_cast<uint8_t>(ShaderType::kPixel),
      .source_path_offset = strings.Add(pixel_shader_->source),
      .entry_point_offset = strings.Add(pixel_shader_->entry),
      .defines_offset = strings.Add(pixel_shader_->defines),
    });
  }
  auto bytes = data::EncodeMaterial(content);
  data::StampDescriptorHash(bytes);
  const auto encoded_references = std::move(references).Build();
  detail::CheckWithLoader("material '" + name_ + "'", bytes, encoded_references,
    content::loaders::LoadMaterialAsset);
  return bytes;
}

auto MaterialBuilder::References() const -> data::AssetReferences
{
  auto references = content::import::AssetReferenceBuilder {};
  for (const auto& texture : textures_) {
    static_cast<void>(references.AddTexture(texture.second));
  }
  return std::move(references).Build();
}

} // namespace oxygen::cooker::testing
