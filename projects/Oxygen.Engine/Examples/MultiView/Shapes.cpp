//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "MultiView/Shapes.h"
#include <glm/ext/vector_float4.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Data/PakFormat.h>
#include <Oxygen/Data/ShaderReference.h>
#include <Oxygen/Data/Unorm16.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::examples::multiview {

auto MakeSolidColorMaterial(const char* name, const glm::vec4& rgba,
  data::MaterialDomain domain, const bool emission_only,
  const float emissive_scale) -> std::shared_ptr<const data::MaterialAsset>
{
  using data::AssetKey;
  using data::AssetType;
  using data::MaterialAsset;
  using data::MaterialDomain;
  using data::ShaderReference;
  using data::Unorm16;
  namespace pak = data::pak;

  pak::render::MaterialAssetDesc desc {};
  desc.header.asset_type = static_cast<uint8_t>(AssetType::kMaterial);
  desc.header.version = oxygen::data::pak::render::kMaterialAssetVersion;
  desc.material_domain = static_cast<uint8_t>(domain);
  desc.flags = pak::render::kMaterialFlag_NoTextureSampling;
  desc.shader_stages = 0;
  desc.base_color[0] = rgba.r;
  desc.base_color[1] = rgba.g;
  desc.base_color[2] = rgba.b;
  desc.base_color[3] = rgba.a;
  desc.normal_scale = 1.0F;
  desc.metalness = Unorm16 { 0.0F };
  desc.roughness = Unorm16 { 0.5F };
  desc.ambient_occlusion = Unorm16 { 1.0F };
  if (emission_only) {
    // Keep the lit shader path (including AP). Direct-light isolation is
    // established by backlighting the cards, not by unsupported material
    // knobs.
    desc.emissive_factor[0] = emissive_scale * rgba.r;
    desc.emissive_factor[1] = emissive_scale * rgba.g;
    desc.emissive_factor[2] = emissive_scale * rgba.b;
    desc.base_color[0] = 0.0F;
    desc.base_color[1] = 0.0F;
    desc.base_color[2] = 0.0F;
  }

  const AssetKey asset_key = AssetKey::FromVirtualPath(
    "/Engine/Examples/MultiView/Materials/" + std::string(name) + ".omat");
  auto material = std::make_shared<MaterialAsset>(
    asset_key, desc, std::vector<ShaderReference> {});
  material->SetAssetName(name);
  return material;
}

auto MakeGeometry(const std::string& name, const std::vector<MeshBuffers>& lods,
  const std::shared_ptr<const data::MaterialAsset>& material)
  -> std::shared_ptr<const data::GeometryAsset>
{
  auto meshes = std::vector<std::shared_ptr<data::Mesh>> {};
  for (const auto& buffers : lods) {
    CHECK_F(buffers.has_value(), "Failed to make the mesh of {}", name);
    const auto& [vertices, indices] = *buffers;
    const auto lod
      = data::LodIndex { static_cast<std::uint32_t>(meshes.size()) };
    meshes.push_back(data::MeshBuilder(lod, name)
        .WithVertices(vertices)
        .WithIndices(indices)
        .BeginSubMesh("surface", material)
        .WithMeshView(data::pak::geometry::MeshViewDesc {
          .first_index = 0U,
          .index_count = static_cast<std::uint32_t>(indices.size()),
          .first_vertex = 0U,
          .vertex_count = static_cast<std::uint32_t>(vertices.size()),
        })
        .EndSubMesh()
        .Build());
  }

  auto desc = data::pak::geometry::GeometryAssetDesc {};
  desc.lod_count = static_cast<std::uint32_t>(meshes.size());
  const auto low = meshes.front()->BoundingBoxMin();
  const auto high = meshes.front()->BoundingBoxMax();
  desc.bounding_box_min[0] = low.x;
  desc.bounding_box_min[1] = low.y;
  desc.bounding_box_min[2] = low.z;
  desc.bounding_box_max[0] = high.x;
  desc.bounding_box_max[1] = high.y;
  desc.bounding_box_max[2] = high.z;
  return std::make_shared<const data::GeometryAsset>(
    data::AssetKey::FromVirtualPath(
      "/Engine/Examples/MultiView/Geometry/" + name + ".ogeo"),
    desc, std::move(meshes));
}

auto Repaint(const scene::SceneNode& shape,
  std::shared_ptr<const data::MaterialAsset> material) -> void
{
  auto renderable = shape.GetRenderable();
  const auto surface = renderable.GetGeometry()
                         ->MeshAt(data::LodIndex { 0U })
                         ->SubMeshes()
                         .front()
                         .SurfaceIdentity();
  CHECK_F(renderable.SetMaterialOverride(surface, std::move(material)),
    "{} has no such surface", shape.GetName());
}

} // namespace oxygen::examples::multiview
