//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <functional>
#include <span>
#include <string_view>

#include <Oxygen/Base/StringUtils.h>
#include <Oxygen/Scripting/Analysis/SimilarName.h>

namespace oxygen::scripting {

auto FindSimilarName(const std::string_view wrong,
  const std::span<const std::string_view> known) -> std::string_view
{
  if (known.empty()) {
    return {};
  }
  const auto distance = std::bind_front(string_utils::EditDistance, wrong);
  const auto nearest = *std::ranges::min_element(known, {}, distance);
  // One letter in three may be wrong, and always one.
  const auto allowed = std::max(wrong.size() / 3, std::size_t { 1 });
  return distance(nearest) <= allowed ? nearest : std::string_view {};
}

} // namespace oxygen::scripting
