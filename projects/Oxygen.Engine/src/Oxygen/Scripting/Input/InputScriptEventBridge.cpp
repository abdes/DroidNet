//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <fmt/format.h>
#include <lua.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Input/ActionValue.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/Scripting/Api/Input/Actions.h>
#include <Oxygen/Scripting/Api/Input/Generated.Actions.h>
#include <Oxygen/Scripting/Api/Input/Handles.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/StackGuard.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>
#include <Oxygen/Scripting/Input/ActionEdges.h>
#include <Oxygen/Scripting/Input/InputScriptEventBridge.h>

namespace oxygen::scripting::input {

namespace {
  constexpr std::string_view kActionEventPrefix = "input.action.";

  //! Logging settings for one frame's edge events.
  struct EdgeEventLog {
    bool enabled { false };
    int verbosity { 0 };
    frame::SequenceNumber frame_seq;
  };

  //! Tells scripts of it in the gameplay phase, with the value of the action.
  auto QueueEdgeEvent(lua_State* state, const EdgeEventLog& log,
    const oxygen::input::InputSnapshot& snapshot, const data::AssetKey& action,
    const api::input::ActionEdge edge) -> void
  {
    const auto event_name = NameOfEvent(action, edge);
    if (log.enabled) {
      VLOG_F(log.verbosity,
        "ScriptingModule: action edge detected (frame={}) -> queue event '{}'",
        log.frame_seq, event_name);
    }
    using Value = bindings::bridge::Conversion<oxygen::input::ActionValue>;
    Value::Write(state, snapshot.GetActionValue(action));
    bindings::QueueEngineEventWithPayload(state, event_name, "gameplay", -1);
    lua_pop(state, 1);
  }
} // namespace

auto InputScriptEventBridge::QueueActionEdgeEvents(lua_State* state,
  const observer_ptr<engine::FrameContext> context, const bool logging_enabled,
  const int log_verbosity) -> void
{
  if (state == nullptr || context == nullptr) {
    return;
  }

  const auto input_blob = context->GetInputSnapshot();
  if (!input_blob) {
    return;
  }

  const auto snapshot
    = std::static_pointer_cast<const oxygen::input::InputSnapshot>(input_blob);
  if (!snapshot) {
    return;
  }
  snapshot_ = snapshot;

  const auto action_keys = snapshot->GetActionKeys();
  if (logging_enabled) {
    LogActionInventoryOnce(action_keys, log_verbosity);
  }
  const auto stack_guard
    = bindings::StackGuard { state, "QueueActionEdgeEvents" };
  const auto log = EdgeEventLog {
    .enabled = logging_enabled,
    .verbosity = log_verbosity,
    .frame_seq = context->GetFrameSequenceNumber(),
  };

  for (const auto& action_key : action_keys) {
    for (const auto& word : api::Words<api::input::ActionEdge>::kAll) {
      if (HasHappened(*snapshot, action_key, word.value)) {
        QueueEdgeEvent(state, log, *snapshot, action_key, word.value);
      }
    }
  }
}

auto InputScriptEventBridge::EventText(const std::string_view event_name) const
  -> std::string
{
  if (snapshot_ != nullptr && event_name.starts_with(kActionEventPrefix)) {
    const auto rest = event_name.substr(kActionEventPrefix.size());
    const auto dot = rest.find('.');
    for (const auto& key : snapshot_->GetActionKeys()) {
      if (dot != std::string_view::npos
        && data::to_string(key) == rest.substr(0, dot)) {
        return fmt::format("input action {} ({})",
          snapshot_->GetActionName(key), rest.substr(dot + 1));
      }
    }
  }
  return std::string(event_name);
}

auto InputScriptEventBridge::LogActionInventoryOnce(
  const std::vector<data::AssetKey>& action_keys, const int log_verbosity)
  -> void
{
  if (logged_action_inventory_) {
    return;
  }
  logged_action_inventory_ = true;

  std::string joined;
  for (const auto& key : action_keys) {
    if (!joined.empty()) {
      joined.append(", ");
    }
    joined.append(data::to_string(key));
  }

  VLOG_F(log_verbosity,
    "ScriptingModule: input snapshot asset actions discovered (count={}): {}",
    action_keys.size(), joined);
}

} // namespace oxygen::scripting::input
