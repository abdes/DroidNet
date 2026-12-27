//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/Revisions.h>
#include <Oxygen/Vortex/Lighting/Internal/LightRows.h>
#include <Oxygen/Vortex/Lighting/Types/LightingPreparationFailure.h>
#include <Oxygen/Vortex/Types/LocalLight.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex::lighting::internal {

//! The row that a light has, and from what it was made.
struct PreparedLight {
  scene::NodeHandle node;
  LightHandle row {};
  LocalLightKind kind { LocalLightKind::kPoint };
  scene::LightRevision revision;
  //! Whether it shines: it is switched on, its node can be seen, and it has a
  //! range.
  bool is_active { false };
  //! Why nobody can compute with it.
  std::optional<LightingPreparationError> error;
};

//! What the lighting service knows of the point and spot lights of one scene.
/*!
 It stays from frame to frame. A light that nobody touched for a long time is
 still in there, and is found to be the same.
*/
class PreparedLights {
public:
  //! Null when the node has no light that was prepared.
  OXGN_VRTX_NDAPI auto Find(const scene::NodeHandle& node) const noexcept
    -> const PreparedLight*;

  //! Those of all nodes, at the index of the node. Some are of no node.
  [[nodiscard]] auto ByNodeIndex() const noexcept
    -> std::span<const PreparedLight>
  {
    return lights_;
  }

  //! Takes the place of what is known of its node.
  OXGN_VRTX_API auto Put(const PreparedLight& light) -> void;
  OXGN_VRTX_API auto Remove(const scene::NodeHandle& node) -> void;

  //! A light that shines and that nobody can compute with. Null when there is
  //! none.
  OXGN_VRTX_NDAPI auto FindUnusable() const noexcept -> const PreparedLight*;

  [[nodiscard]] auto Revision() const noexcept -> LocalLightsRevision
  {
    return revision_;
  }

private:
  auto Replace(PreparedLight& known, const PreparedLight& light) -> void;

  std::vector<PreparedLight> lights_; //!< At the index of the node.
  std::size_t unusable_count_ { 0U };
  LocalLightsRevision revision_ { 1U };
};

} // namespace oxygen::vortex::lighting::internal
