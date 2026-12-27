//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <ranges>
#include <span>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <Oxygen/Base/Hash.h>
#include <Oxygen/Vortex/Shadows/Internal/LightReach.h>

namespace oxygen::vortex::shadows::internal {

namespace {

  constexpr auto kSquareSize = 20.0; // m

  //! The squares that a sphere reaches into. Their places are whole numbers,
  //! which are too large for an integer when something is very far away.
  struct Squares {
    double first_x { 0.0 };
    double first_y { 0.0 };
    double columns { 0.0 };
    double rows { 0.0 };

    [[nodiscard]] auto Count() const -> double { return columns * rows; }
  };

  auto SquaresOf(const glm::vec3 middle, const float radius) -> Squares
  {
    const auto square_of = [](const double place) -> double {
      return std::floor(place / kSquareSize);
    };
    const auto x = double { middle.x };
    const auto y = double { middle.y };
    const auto reach = double { radius };
    const auto first_x = square_of(x - reach);
    const auto first_y = square_of(y - reach);
    return {
      .first_x = first_x,
      .first_y = first_y,
      .columns = square_of(x + reach) - first_x + 1.0,
      .rows = square_of(y + reach) - first_y + 1.0,
    };
  }

  //! \param visit Gets the hash of each square, below `hash_count`.
  template <typename Visit>
  auto ForEachSquare(const Squares& squares, const std::size_t hash_count,
    const Visit& visit) -> void
  {
    const auto columns = static_cast<std::uint32_t>(squares.columns);
    const auto rows = static_cast<std::uint32_t>(squares.rows);
    for (auto row = 0U; row < rows; ++row) {
      for (auto column = 0U; column < columns; ++column) {
        auto hash = std::size_t { 0U };
        HashCombine(hash, squares.first_x + column);
        HashCombine(hash, squares.first_y + row);
        visit(hash & (hash_count - 1U));
      }
    }
  }

  //! Also false for a light that is at no place.
  auto IsNarrow(const Squares& squares) -> bool
  {
    return squares.Count() <= double { LightReach::kMostSquares };
  }

  auto IsKnown(const glm::vec4& sphere) -> bool
  {
    return std::isfinite(sphere.x) && std::isfinite(sphere.y)
      && std::isfinite(sphere.z) && std::isfinite(sphere.w) && sphere.w > 0.0F;
  }

} // namespace

/*!
 It counts how many lights each hash has, then where each begins, and then puts
 the lights there.
*/
auto LightReach::Rebuild(const std::span<const LightSphere> lights) -> void
{
  lights_.assign_range(lights);
  wide_.clear();
  auto narrow = std::vector<Squares> {};
  narrow.reserve(lights.size());
  auto entry_count = std::size_t { 0U };
  for (const auto& light : lights) {
    const auto& squares
      = narrow.emplace_back(SquaresOf(light.position, light.range));
    entry_count
      += IsNarrow(squares) ? static_cast<std::size_t>(squares.Count()) : 0U;
  }
  const auto hash_count = std::bit_ceil(entry_count + 1U);

  first_.assign(hash_count + 1U, 0U);
  for (const auto& squares : narrow | std::views::filter(IsNarrow)) {
    ForEachSquare(squares, hash_count,
      [this](const std::size_t hash) -> void { ++first_[hash]; });
  }
  std::partial_sum(first_.begin(), first_.end(), first_.begin());
  in_squares_.resize(entry_count);
  for (auto place = Place { 0U }; place < narrow.size(); ++place) {
    if (!IsNarrow(narrow[place])) {
      wide_.push_back(place);
      continue;
    }
    // From the end of each hash to its beginning.
    ForEachSquare(
      narrow[place], hash_count, [&](const std::size_t hash) -> void {
        in_squares_[--first_[hash]] = place;
      });
  }
}

auto LightReach::FindTouched(
  const glm::vec4& sphere, std::vector<bool>& found) const -> void
{
  if (!IsKnown(sphere)) {
    for (const auto& light : lights_) {
      found[light.light.get()] = true;
    }
    return;
  }
  const auto middle = glm::vec3 { sphere };
  // A little more, so that rounding never leaves out a light.
  const auto radius = (sphere.w * 1.01F) + 1.0e-4F;
  const auto test = [&](const LightSphere& light) -> void {
    if (found[light.light.get()]) {
      return;
    }
    const auto apart = middle - light.position;
    const auto reach = radius + light.range;
    if (glm::dot(apart, apart) <= reach * reach) {
      found[light.light.get()] = true;
    }
  };

  const auto squares = SquaresOf(middle, radius);
  if (squares.Count() >= static_cast<double>(lights_.size())) {
    std::ranges::for_each(lights_, test);
    return;
  }
  for (const auto place : wide_) {
    test(lights_[place]);
  }
  ForEachSquare(
    squares, first_.size() - 1U, [&](const std::size_t hash) -> void {
      const auto in_square = std::span { in_squares_ }.subspan(
        first_[hash], first_[hash + 1U] - first_[hash]);
      for (const auto place : in_square) {
        test(lights_[place]);
      }
    });
}

} // namespace oxygen::vortex::shadows::internal
