//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <ranges>
#include <span>
#include <variant>
#include <vector>

#include <Oxygen/Base/VariantHelpers.h>
#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Data/PakFormat_geometry.h>
#include <Oxygen/Scene/Types/RenderablePolicies.h>

using oxygen::data::LodIndex;
using oxygen::scene::DistancePolicy;
using oxygen::scene::FixedPolicy;
using oxygen::scene::LodBorders;
using oxygen::scene::LodPolicy;
using oxygen::scene::ScreenSpaceErrorPolicy;

auto FixedPolicy::Clamp(std::size_t lod_count) const noexcept -> LodIndex
{
  if (lod_count == 0) {
    return kFinest;
  }
  return (index.get() < lod_count)
    ? index
    : LodIndex { static_cast<std::uint32_t>(lod_count - 1) };
}

namespace {

//! Each border counts from the one before it on, or later.
auto MakeBorders(const DistancePolicy& policy, const std::size_t border_count)
  -> LodBorders
{
  constexpr auto kMaxMargin = 0.99F;
  const auto margin = std::clamp(policy.hysteresis_ratio, 0.0F, kMaxMargin);
  auto borders = LodBorders {};
  auto distance = 0.0F;
  for (auto&& [coarser_beyond, finer_within, threshold] :
    std::views::zip(borders.coarser_beyond, borders.finer_within,
      policy.thresholds | std::views::take(border_count))) {
    distance = (std::max)(distance, threshold);
    coarser_beyond = distance * (1.0F + margin);
    finer_within = distance * (1.0F - margin);
  }
  return borders;
}

auto MakeBorders(const ScreenSpaceErrorPolicy& policy,
  const std::size_t border_count) -> LodBorders
{
  // A shape with a radius of 1 is this large at this distance.
  const auto distance_of = [](const float pixels) -> float {
    return pixels > 0.0F ? 1.0F / pixels
                         : std::numeric_limits<float>::infinity();
  };
  auto borders = LodBorders { .by_size = true };
  auto enter = std::numeric_limits<float>::infinity();
  auto exit = enter;
  for (auto&& [border, enter_finer] : std::views::enumerate(
         policy.enter_finer_sse | std::views::take(border_count))) {
    const auto k = static_cast<std::size_t>(border);
    enter = (std::min)(enter, enter_finer);
    exit = (std::min)(exit, enter);
    if (k < policy.exit_coarser_sse.size()) {
      exit = (std::min)(exit, policy.exit_coarser_sse.at(k));
    }
    borders.finer_within.at(k) = distance_of(enter);
    borders.coarser_beyond.at(k) = distance_of(exit);
  }
  return borders;
}

} // namespace

auto oxygen::scene::MakeLodBorders(
  const LodPolicy& policy, const std::size_t lod_count) -> LodBorders
{
  const auto border_count
    = (std::min)(lod_count - (std::min)(lod_count, std::size_t { 1U }),
      std::size_t { data::pak::geometry::kMaxLodBoundaryCount });
  return std::visit(
    Overloads {
      [&](const FixedPolicy& fixed) -> LodBorders {
        // It is beyond all borders before its LOD, wherever the camera is.
        auto borders = LodBorders {};
        const auto finer_lods = fixed.Clamp(lod_count).get();
        std::ranges::fill(
          borders.coarser_beyond | std::views::take(finer_lods), 0.0F);
        std::ranges::fill(
          borders.finer_within | std::views::take(finer_lods), 0.0F);
        return borders;
      },
      [&](const auto& changing) -> LodBorders {
        return MakeBorders(changing, border_count);
      },
    },
    policy);
}

auto oxygen::scene::MakeLodPolicy(
  const data::pak::geometry::LodPolicyRecord& record) -> LodPolicy
{
  using data::pak::geometry::kMaxLodBoundaryCount;
  using data::pak::geometry::LodPolicyType;

  const auto count = (std::min)(std::size_t { record.boundary_count },
    std::size_t { kMaxLodBoundaryCount });
  const auto first = [count](const auto& values) {
    const auto list = std::span<const float> { values }.first(count);
    return std::vector<float>(list.begin(), list.end());
  };
  switch (record.type) {
  case LodPolicyType::kFixed:
    return FixedPolicy { .index = LodIndex { record.lod_index } };
  case LodPolicyType::kDistance:
    return DistancePolicy {
      .thresholds = first(record.thresholds),
      .hysteresis_ratio = record.hysteresis_ratio,
    };
  case LodPolicyType::kScreenSpaceError:
    return ScreenSpaceErrorPolicy {
      .enter_finer_sse = first(record.enter_finer_sse),
      .exit_coarser_sse = first(record.exit_coarser_sse),
    };
  }
  return FixedPolicy {};
}
