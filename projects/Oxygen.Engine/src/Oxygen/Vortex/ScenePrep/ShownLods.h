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

#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>
#include <Oxygen/Vortex/api_export.h>

namespace oxygen::vortex::sceneprep {

struct LodInputs;

//! From where a view looks at the shapes.
struct LodCamera {
  glm::vec3 position { 0.0F };
  //! In pixels. Zero when the view has no height.
  float focal_length { 0.0F };
};

//! The LOD that one view shows of each shape of a scene.
/*!
 It belongs to the view and not to the scene, because two views can look at the
 same shape from near and from far. It stays from frame to frame: the next LOD
 follows from this one, so that a shape at the border between two does not
 flicker.
*/
class ShownLods {
public:
  //! Works out the LODs of all shapes anew, from those that are shown now.
  OXGN_VRTX_API auto Choose(const LodInputs& shapes, const LodCamera& camera)
    -> void;

  //! The LOD that the view shows. The finest one for a shape that it has not
  //! shown yet.
  [[nodiscard]] auto At(const ShapeIndex shape) const -> data::LodIndex
  {
    return data::LodIndex { shown_.at(shape.get()) };
  }

  //! One for each shape, at its `ShapeIndex`.
  [[nodiscard]] auto All() const noexcept -> std::span<const std::uint8_t>
  {
    return shown_;
  }

  //! The LOD that it showed before the last `Choose`.
  [[nodiscard]] auto LastAt(const ShapeIndex shape) const -> data::LodIndex
  {
    return data::LodIndex { last_.at(shape.get()) };
  }

  //! Takes back what the last `Choose` has decided for this shape.
  OXGN_VRTX_API auto KeepLast(ShapeIndex shape) -> void;

private:
  std::vector<std::uint8_t> shown_;
  // The loops of `Choose` have 32 bits for each number.
  std::vector<std::uint32_t> last_;
  std::vector<std::uint32_t> chosen_;
  std::vector<float> distances_; //!< To the camera, squared.
};

} // namespace oxygen::vortex::sceneprep
