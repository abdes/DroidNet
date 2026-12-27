//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <Oxygen/Vortex/Types/LightingIndices.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex::shadows::internal {

//! Whether anybody knows how large the sphere is. If not, it can be anywhere.
OXGN_VRTX_NDAPI auto HasKnownSize(const glm::vec4& sphere) -> bool;

//! The sphere, a little larger, so that rounding never leaves out what it
//! touches.
[[nodiscard]] inline auto WithMargin(const glm::vec4& sphere) -> glm::vec4
{
  return { sphere.x, sphere.y, sphere.z, (sphere.w * 1.01F) + 1.0e-4F };
}

//! All that a light reaches.
struct LightSphere {
  LocalLightIndex light {};
  glm::vec3 position { 0.0F };
  float range { 0.0F };
};

//! Finds the lights that reach something, without a look at all of them.
/*!
 The ground is cut into squares, and each square has the lights that reach into
 it. Height is left out, since a world is much wider than high. A square is
 found by a hash of its place, so the world has no edge.

 It is made anew when a light is different, and then only read.
*/
class LightReach {
public:
  //! A light that reaches into more squares is tested with everything.
  static constexpr auto kMostSquares = 64U;

  OXGN_VRTX_API auto Rebuild(std::span<const LightSphere> lights) -> void;

  //! Finds the lights whose range the sphere reaches into.
  /*!
   \param sphere Reaches everything when nobody knows how large it is.
   \param found Only what is found is in it then. A light can be in it several
   times.
  */
  OXGN_VRTX_API auto FindTouched(
    const glm::vec4& sphere, std::vector<LocalLightIndex>& found) const -> void;

private:
  //! At which place in `lights_` a light is.
  using Place = std::uint32_t;

  std::vector<LightSphere> lights_;
  std::vector<Place> wide_; //!< Those that reach into too many squares.
  //! For each hash, where its lights begin in `in_squares_`, and at last the
  //! end.
  std::vector<std::uint32_t> first_;
  std::vector<Place> in_squares_;
};

} // namespace oxygen::vortex::shadows::internal
