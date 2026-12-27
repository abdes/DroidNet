//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <vector>

#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/GeometryEncoder.h>
#include <Oxygen/Data/Internal/DescriptorBytes.h>
#include <Oxygen/Data/PakFormat_geometry.h>

namespace oxygen::data {

namespace {

  namespace geometry = pak::geometry;
  using internal::AppendBytes;
  using internal::AppendRecord;
  using internal::AppendRecords;
  using internal::ToField32;

  //! The record of `mesh`, with its counts and its procedural arm.
  auto RecordOf(const GeometryMesh& mesh) -> geometry::MeshDesc
  {
    auto record = mesh.record;
    if (record.IsProcedural()) {
      record.info.procedural = geometry::ProceduralMeshInfo {
        .params_size = ToField32(
          mesh.procedural_params.size(), "a mesh's procedural parameters"),
      };
    } else if (!mesh.procedural_params.empty()) {
      throw std::invalid_argument(
        "a mesh that is not procedural has procedural parameters");
    }
    auto view_count = uint64_t { 0U };
    for (const auto& submesh : mesh.submeshes) {
      view_count += submesh.views.size();
    }
    record.submesh_count
      = ToField32(mesh.submeshes.size(), "a mesh's submesh count");
    record.mesh_view_count = ToField32(view_count, "a mesh's view count");
    return record;
  }

  auto AppendMesh(std::vector<std::byte>& bytes, const GeometryMesh& mesh)
    -> void
  {
    AppendRecord(bytes, RecordOf(mesh));
    AppendBytes(bytes, mesh.procedural_params);
    for (const auto& submesh : mesh.submeshes) {
      auto record = submesh.record;
      record.mesh_view_count
        = ToField32(submesh.views.size(), "a submesh's view count");
      AppendRecord(bytes, record);
      AppendRecords(bytes, std::span { submesh.views });
    }
  }

} // namespace

auto EncodeGeometry(const GeometryContent& content) -> std::vector<std::byte>
{
  auto desc = content.record;
  desc.header.asset_type = static_cast<uint8_t>(AssetType::kGeometry);
  desc.header.version = geometry::kGeometryAssetVersion;
  desc.lod_count = ToField32(content.meshes.size(), "the geometry's LOD count");
  desc.surface_count
    = ToField32(content.surfaces.size(), "the geometry's surface count");

  auto bytes = std::vector<std::byte> {};
  AppendRecord(bytes, desc);
  for (const auto& mesh : content.meshes) {
    AppendMesh(bytes, mesh);
  }
  AppendRecords(bytes, std::span { content.surfaces });
  AppendDescriptorStrings(bytes, content.strings);
  return bytes;
}

} // namespace oxygen::data
