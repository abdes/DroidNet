//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <glm/ext/vector_float4.hpp>

#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Data/MaterialAsset.h>
#include <Oxygen/Data/MaterialDomain.h>
#include <Oxygen/Data/Vertex.h>
#include <Oxygen/Scene/SceneNode.h>

namespace oxygen::examples::multiview {

//! A material of one color, without textures.
/*!
 \param emission_only It shines in this color, times `emissive_scale`, and
 reflects nothing.
*/
[[nodiscard]] auto MakeSolidColorMaterial(const char* name,
  const glm::vec4& rgba,
  data::MaterialDomain domain = data::MaterialDomain::kOpaque,
  bool emission_only = false, float emissive_scale = 4.0F)
  -> std::shared_ptr<const data::MaterialAsset>;

//! As the functions of `ProceduralMeshes.h` make them.
using MeshBuffers
  = std::optional<std::pair<std::vector<data::Vertex>, std::vector<uint32_t>>>;

//! A shape of one part.
/*!
 \param lods From the finest to the coarsest, all of the same size.
*/
[[nodiscard]] auto MakeGeometry(const std::string& name,
  const std::vector<MeshBuffers>& lods,
  const std::shared_ptr<const data::MaterialAsset>& material)
  -> std::shared_ptr<const data::GeometryAsset>;

//! Gives a shape from `MakeGeometry` another material.
auto Repaint(const scene::SceneNode& shape,
  std::shared_ptr<const data::MaterialAsset> material) -> void;

} // namespace oxygen::examples::multiview
