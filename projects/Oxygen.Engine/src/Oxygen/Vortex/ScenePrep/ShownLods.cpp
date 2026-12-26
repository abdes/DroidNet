//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

#include <Oxygen/Vortex/ScenePrep/LodInputs.h>
#include <Oxygen/Vortex/ScenePrep/ShownLods.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>

namespace oxygen::vortex::sceneprep {

namespace {

  auto MeasureDistances(const LodInputs& shapes, const LodCamera& camera,
    const std::span<float> squared) -> void
  {
    // Without a picture, every shape is as large as can be.
    const auto per_size = camera.focal_length > 0.0F
      ? 1.0F / (camera.focal_length * camera.focal_length)
      : 0.0F;
    // A copy: the compiler makes no SIMD code when `squared` could overlap it.
    const auto from = camera.position;
    const auto x = std::span { shapes.center_x };
    const auto y = std::span { shapes.center_y };
    const auto z = std::span { shapes.center_z };
    const auto by_size = std::span { shapes.by_size };
    for (auto i = std::size_t { 0U }; i < squared.size(); ++i) {
      const auto dx = x[i] - from.x;
      const auto dy = y[i] - from.y;
      const auto dz = z[i] - from.z;
      const auto scale = by_size[i] != 0U ? per_size : 1.0F;
      squared[i] = ((dx * dx) + (dy * dy) + (dz * dz)) * scale;
    }
  }

  //! Counts border `k` for all shapes that are beyond it.
  /*!
   A shape that is at a coarser LOD now has to come nearer to go back. To choose
   one of the two distances would be simpler, but the compiler makes SIMD code
   only when both are compared.
  */
  auto CountBorder(const std::uint32_t k, const LodInputs& shapes,
    const std::span<const float> squared,
    const std::span<const std::uint32_t> last,
    const std::span<std::uint32_t> chosen) -> void
  {
    const auto coarser_beyond = std::span { shapes.coarser_beyond.at(k) };
    const auto finer_within = std::span { shapes.finer_within.at(k) };
    for (auto i = std::size_t { 0U }; i < chosen.size(); ++i) {
      const auto goes_beyond = squared[i] >= coarser_beyond[i] ? 1U : 0U;
      const auto was_beyond = k < last[i] ? 1U : 0U;
      const auto stays_beyond = squared[i] >= finer_within[i] ? 1U : 0U;
      chosen[i] += goes_beyond | (was_beyond & stays_beyond);
    }
  }

} // namespace

/*!
 One loop for each border, without branches, so that the compiler makes SIMD
 code of them. The borders of a shape never decrease, so those that it is beyond
 are the number of its LOD.
*/
auto ShownLods::Choose(const LodInputs& shapes, const LodCamera& camera) -> void
{
  const auto count = shapes.ShapeCount();
  shown_.resize(count);
  last_.assign(shown_.begin(), shown_.end());
  chosen_.assign(count, 0U);
  distances_.resize(count);

  MeasureDistances(shapes, camera, distances_);
  for (auto k = 0U; k < LodInputs::kBorderCount; ++k) {
    CountBorder(k, shapes, distances_, last_, chosen_);
  }
  std::ranges::transform(
    chosen_, shown_.begin(), [](const std::uint32_t lod) -> std::uint8_t {
      return static_cast<std::uint8_t>(lod);
    });
}

auto ShownLods::KeepLast(const ShapeIndex shape) -> void
{
  shown_.at(shape.get()) = static_cast<std::uint8_t>(last_.at(shape.get()));
}

} // namespace oxygen::vortex::sceneprep
