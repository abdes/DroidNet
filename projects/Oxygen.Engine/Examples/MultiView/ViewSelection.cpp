//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <string_view>
#include <vector>

#include "MultiView/Scenario.h"
#include "MultiView/ViewSelection.h"

#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Vortex/CompositionView.h>

namespace oxygen::examples::multiview {

namespace {

  auto Reads(const vortex::CompositionView& reader,
    const vortex::CompositionView& other) -> bool
  {
    return reader.exposure_source_view_id == other.id
      || std::ranges::any_of(
        reader.consumed_aux_outputs, [&](const auto& input) -> bool {
          return std::ranges::contains(other.produced_aux_outputs, input.id,
            &vortex::CompositionView::AuxOutputDesc::id);
        });
  }

} // namespace

auto KeepOnly(std::vector<TitledView>& views, const std::string_view name)
  -> void
{
  const auto wanted = std::ranges::find(views, name,
    [](const TitledView& view) -> std::string_view { return view.view.name; });
  if (wanted == views.end()) {
    return;
  }
  auto needed = std::vector<ViewId> { wanted->view.id };
  for (auto i = std::size_t { 0U }; i < needed.size(); ++i) {
    const auto reader = std::ranges::find(views, needed.at(i),
      [](const TitledView& view) -> ViewId { return view.view.id; });
    for (const auto& other : views) {
      if (Reads(reader->view, other.view)
        && !std::ranges::contains(needed, other.view.id)) {
        needed.push_back(other.view.id);
      }
    }
  }
  std::erase_if(views, [&](const TitledView& view) -> bool {
    return !std::ranges::contains(needed, view.view.id);
  });
}

} // namespace oxygen::examples::multiview
