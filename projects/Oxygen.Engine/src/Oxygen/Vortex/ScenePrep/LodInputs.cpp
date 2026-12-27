//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <limits>
#include <ranges>

#include <glm/vec4.hpp>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/Types/RenderablePolicies.h>
#include <Oxygen/Vortex/ScenePrep/LodInputs.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>

namespace oxygen::vortex::sceneprep {

auto LodInputs::Put(const ShapeIndex shape, const glm::vec4& sphere,
  const scene::LodBorders& borders) -> void
{
  const auto index = std::size_t { shape.get() };
  if (index >= ShapeCount()) {
    const auto count = index + 1U;
    for (auto* const centers : { &center_x, &center_y, &center_z }) {
      centers->resize(count);
    }
    for (auto* const distances : { &coarser_beyond, &finer_within }) {
      for (auto& border : *distances) {
        border.resize(count, std::numeric_limits<float>::infinity());
      }
    }
    by_size.resize(count);
  }

  center_x.at(index) = sphere.x;
  center_y.at(index) = sphere.y;
  center_z.at(index) = sphere.z;
  // Infinite borders stay infinite, also when the shape has no size.
  const auto radius = (std::max)(sphere.w, math::Epsilon);
  const auto squared = [radius](const float distance) -> float {
    return distance * radius * distance * radius;
  };
  for (auto&& [to, from] :
    std::views::zip(coarser_beyond, borders.coarser_beyond)) {
    to.at(index) = squared(from);
  }
  for (auto&& [to, from] :
    std::views::zip(finer_within, borders.finer_within)) {
    to.at(index) = squared(from);
  }
  by_size.at(index) = borders.by_size ? 1U : 0U;
}

auto LodInputs::Remove(const ShapeIndex shape) -> void
{
  Put(shape, glm::vec4 { 0.0F }, scene::LodBorders {});
}

} // namespace oxygen::vortex::sceneprep
