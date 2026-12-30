//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <Oxygen/Input/ActionValue.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/Replay/Recording.h>

namespace oxygen::replay {

auto ListActions(const Recording& recording) -> std::vector<RecordedAction>
{
  auto actions = std::vector<RecordedAction> {};
  auto tick = std::uint64_t { 0U };
  for (const auto& input : recording.ticks) {
    ++tick;
    if (input == nullptr || !input->HasEdges()) {
      continue;
    }
    for (const auto& action : input->GetActionKeys()) {
      const auto is_of_rules = recording.actions_of_rules.empty()
        || std::ranges::contains(recording.actions_of_rules, action);
      const auto is_pressed = input->GetActionValue(action).GetType()
        == input::ActionValueType::kBool;
      if (is_of_rules && is_pressed && input->DidActionStart(action)) {
        actions.push_back({
          .tick = tick,
          .name = std::string { input->GetActionName(action) },
        });
      }
    }
  }
  return actions;
}

} // namespace oxygen::replay
