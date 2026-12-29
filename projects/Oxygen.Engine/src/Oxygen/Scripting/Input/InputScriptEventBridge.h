//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/AssetKey.h>

struct lua_State;

namespace oxygen::engine {
class FrameContext;
}

namespace oxygen::input {
class InputSnapshot;
}

namespace oxygen::scripting::input {

class InputScriptEventBridge final {
public:
  auto QueueActionEdgeEvents(lua_State* state,
    observer_ptr<engine::FrameContext> context, bool logging_enabled,
    int log_verbosity) -> void;

  //! What a person calls an event: `input action Jump (triggered)` for one of
  //! an action, whose own name has its key. Other events keep their name.
  [[nodiscard]] auto EventText(std::string_view event_name) const
    -> std::string;

private:
  auto LogActionInventoryOnce(
    const std::vector<data::AssetKey>& action_keys, int log_verbosity) -> void;

  bool logged_action_inventory_ { false };
  //! The last one that events were made from.
  std::shared_ptr<const oxygen::input::InputSnapshot> snapshot_;
};

} // namespace oxygen::scripting::input
