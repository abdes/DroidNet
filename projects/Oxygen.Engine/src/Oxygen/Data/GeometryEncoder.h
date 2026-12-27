//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <vector>

#include <Oxygen/Data/DescriptorStrings.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Data/api_export.h>

namespace oxygen::data {

//! A submesh of a mesh to encode.
struct GeometrySubmesh final {
  //! The record; the encoder sets its view count.
  pak::geometry::SubMeshDesc record {};
  std::vector<pak::geometry::MeshViewDesc> views;
};

//! The mesh of one LOD to encode.
struct GeometryMesh final {
  //! The record, with the arm of its mesh type filled in; the encoder sets
  //! its counts, and the whole arm of a procedural mesh.
  pak::geometry::MeshDesc record {};
  //! The parameter blob of a procedural mesh; empty for the other types.
  std::vector<std::byte> procedural_params;
  std::vector<GeometrySubmesh> submeshes;
};

//! What a geometry descriptor holds.
struct GeometryContent final {
  //! The asset's record: its name, bounds and default LOD policy. The encoder
  //! sets the rest of the header, and the counts.
  pak::geometry::GeometryAssetDesc record {};
  //! The strings the records name by offset.
  DescriptorStringsBuilder strings;
  //! One mesh per LOD, finest first.
  std::vector<GeometryMesh> meshes;
  //! The defaults of each surface the submeshes declare.
  std::vector<pak::geometry::SurfaceDesc> surfaces;
};

//! Encodes `content` as the geometry descriptor `LoadGeometryAsset` reads.
/*!
 The one place that lays out a geometry: its header, each mesh with its
 procedural parameters and its submeshes, each followed by its views, then
 the surface defaults and the strings. Equal content encodes to equal bytes.
 The header records no content hash; whoever stores the descriptor stamps it
 (`StampDescriptorHash`).

 The values of the records are the producer's; the reader refuses a geometry
 that breaks a rule of its format.

 @throw std::invalid_argument When a mesh that is not procedural has
   procedural parameters.
 @throw std::length_error When a count, the parameters or the string table
   exceed the 32 bits the format records them in.
*/
OXGN_DATA_NDAPI auto EncodeGeometry(const GeometryContent& content)
  -> std::vector<std::byte>;

} // namespace oxygen::data
