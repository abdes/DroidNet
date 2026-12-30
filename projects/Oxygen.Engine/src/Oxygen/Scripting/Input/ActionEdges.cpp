//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>

#include <fmt/format.h>

#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/Scripting/Api/Input/Actions.h>
#include <Oxygen/Scripting/Api/Input/Generated.Actions.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>
#include <Oxygen/Scripting/Input/ActionEdges.h>

namespace oxygen::scripting::input {

using api::input::ActionEdge;

auto HasHappened(const oxygen::input::InputSnapshot& snapshot,
  const data::AssetKey& action, const ActionEdge edge) -> bool
{
  switch (edge) {
  case ActionEdge::kStarted:
    return snapshot.DidActionStart(action);
  case ActionEdge::kTriggered:
    return snapshot.DidActionTrigger(action);
  case ActionEdge::kCompleted:
    return snapshot.DidActionComplete(action);
  case ActionEdge::kCanceled:
    return snapshot.DidActionCancel(action);
  }
  return false;
}

auto NameOfEvent(const data::AssetKey& action, const ActionEdge edge)
  -> std::string
{
  constexpr const auto& kWords = api::Words<ActionEdge>::kAll;
  const auto word
    = std::ranges::find(kWords, edge, &api::Word<ActionEdge>::value);
  return fmt::format("input.action.{}.{}", data::to_string(action), word->text);
}

} // namespace oxygen::scripting::input
