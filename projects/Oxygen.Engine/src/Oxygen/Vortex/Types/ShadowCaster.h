//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <memory>

#include <glm/vec4.hpp>

#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Vortex/ScenePrep/Handles.h>
#include <Oxygen/Vortex/Types/MaterialRevision.h>
#include <Oxygen/Vortex/Types/MeshRevision.h>
#include <Oxygen/Vortex/Types/PassMask.h>

namespace oxygen::vortex {

//! All that decides about the shadow of a draw. Two equal ones have the same.
struct ShadowCasterRecord {
  scene::NodeHandle node;
  scene::PlaceRevision place;
  data::LodIndex lod;
  data::SubmeshIndex submesh;
  data::MeshViewIndex mesh_view;
  sceneprep::GeometryHandle mesh;
  MeshRevision mesh_revision;
  PassMask state; //!< As from `PipelineStateOf`.
  //! Only of a caster with holes, since others have the same shadow with any
  //! material.
  sceneprep::MaterialHandle material;
  MaterialRevision material_revision;

  auto operator==(const ShadowCasterRecord&) const -> bool = default;
};

//! A draw of a view that casts a shadow.
struct ShadowCaster {
  ShadowCasterRecord record;
  glm::vec4 sphere { 0.0F }; //!< Around its shape, in the world.
};

//! Borrowed by all views that draw the same snapshot in this frame. The record
//! is shared, and outlives the frame that provided the evidence.
struct ShadowCasterDependency {
  glm::vec4 sphere { 0.0F };
  std::uint64_t fingerprint { 0U };
  std::shared_ptr<const ShadowCasterRecord> record;
};

} // namespace oxygen::vortex
