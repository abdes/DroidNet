//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/EditError.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene {

//! What makes one surface stand out from others with the same material.
/*!
 It lies on top of the material, whatever this is. Each value has one that
 changes nothing, which it begins with.
*/
struct SurfaceEffect {
  //! Its color is multiplied with this. Each part is from 0 to 1.
  Vec3 tint { 1.0F, 1.0F, 1.0F };
  //! How much of it is there, from 0 to 1. What is not transparent already
  //! dissolves in a fine pattern, and its shadow too.
  float opacity { 1.0F };
  //! Light that it gives off in addition, in the unit of the emission of a
  //! material.
  Vec3 glow { 0.0F, 0.0F, 0.0F };

  auto operator==(const SurfaceEffect&) const -> bool = default;

  [[nodiscard]] auto IsNeutral() const -> bool
  {
    return *this == SurfaceEffect {};
  }
  [[nodiscard]] auto Dissolves() const noexcept -> bool
  {
    return opacity < 1.0F;
  }
};

//! Why these values are not valid; empty when they are.
OXGN_SCN_NDAPI auto ValidateEffect(const SurfaceEffect& effect)
  -> std::optional<EditError>;

} // namespace oxygen::scene
