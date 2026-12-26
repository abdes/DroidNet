//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <variant>
#include <vector>

#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Scene/api_export.h>

namespace oxygen::scene {
//! Invariant: LOD 0 is the finest quality. Index i denotes the boundary
//! between LOD i and LOD i+1. Increasing the LOD index moves to coarser
//! representations.
struct FixedPolicy {
  static constexpr data::LodIndex kFinest {};
  data::LodIndex index { kFinest };
  // Clamp to existing LOD count
  [[nodiscard]] auto Clamp(std::size_t lod_count) const noexcept
    -> data::LodIndex;

  auto operator==(const FixedPolicy&) const -> bool = default;
};

//! Goes by the distance to the camera, in radii of the shape.
struct DistancePolicy {
  //! Border `i` lies between LOD `i` and LOD `i + 1`. They never decrease.
  std::vector<float> thresholds;
  //! How far around a border both LODs are right, as a part of the distance.
  float hysteresis_ratio { 0.1F };

  auto operator==(const DistancePolicy&) const -> bool = default;
};

//! Goes by the radius of the shape in the picture, in pixels.
struct ScreenSpaceErrorPolicy {
  //! From this size on, a shape goes back to LOD `i`. They never increase.
  std::vector<float> enter_finer_sse;
  //! Down to this size, it stays at LOD `i`. They never increase.
  std::vector<float> exit_coarser_sse;

  auto operator==(const ScreenSpaceErrorPolicy&) const -> bool = default;
};

//! The LOD policy a renderable selects its LOD with.
using LodPolicy
  = std::variant<FixedPolicy, DistancePolicy, ScreenSpaceErrorPolicy>;

//! The runtime policy a cooked LOD policy record describes.
/*!
 Takes the first `boundary_count` values of the record's lists. A record of an
 unknown type gives the fixed finest-LOD policy.
*/
OXGN_SCN_NDAPI auto MakeLodPolicy(
  const data::pak::geometry::LodPolicyRecord& record) -> LodPolicy;

//! Where a shape changes its LOD, whatever its policy is.
/*!
 Border `k` lies between LOD `k` and LOD `k + 1`. All are distances from the
 camera to the middle of the shape, in radii of the shape. They never decrease,
 and `finer_within` is never beyond `coarser_beyond`, so that a shape at a
 border does not change its LOD in each frame.
*/
struct LodBorders {
  using Distances
    = std::array<float, data::pak::geometry::kMaxLodBoundaryCount>;

  //! From here on, a shape at LOD `k` goes to the next coarser one. Infinite
  //! where there is none.
  Distances coarser_beyond { MakeInfinite() };
  //! Nearer than this, a shape at a coarser LOD goes back to LOD `k`.
  Distances finer_within { MakeInfinite() };
  //! Whether they are for a view with a focal length of one pixel, and grow
  //! with it.
  bool by_size { false };

  auto operator==(const LodBorders&) const -> bool = default;

private:
  static constexpr auto MakeInfinite() -> Distances
  {
    auto distances = Distances {};
    std::ranges::fill(distances, std::numeric_limits<float>::infinity());
    return distances;
  }
};

//! The borders that `policy` gives to a geometry with `lod_count` LODs.
/*!
 A policy from a script can have borders that are out of order. Then a border
 counts as if it were where the one before it is.
*/
OXGN_SCN_NDAPI auto MakeLodBorders(
  const LodPolicy& policy, std::size_t lod_count) -> LodBorders;

} // namespace oxygen::scene
