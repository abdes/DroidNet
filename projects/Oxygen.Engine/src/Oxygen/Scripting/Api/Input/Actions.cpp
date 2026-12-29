//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <chrono>
#include <memory>
#include <optional>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Data/InputActionAsset.h>
#include <Oxygen/Data/PakFormat_input.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Input/ActionValue.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/Scripting/Api/Core/Events.h>
#include <Oxygen/Scripting/Api/Input/Actions.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Callback.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/ListenOptions.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Input/ActionEdges.h>

namespace oxygen::scripting::api::input {

namespace {

  using Snapshot = std::shared_ptr<const oxygen::input::InputSnapshot>;

  //! The input of the present frame, or null when it has none.
  auto FindSnapshot(const EngineAccess& now) -> Snapshot
  {
    const auto frame = now.Frame();
    return frame != nullptr
      ? std::static_pointer_cast<const oxygen::input::InputSnapshot>(
          frame->GetInputSnapshot())
      : nullptr;
  }

  //! What an action gives when no set of keys uses it. It has the kind of value
  //! that the action says, so a script can calculate with it.
  auto NothingOf(const EngineAccess& now, const InputAction& action)
    -> oxygen::input::ActionValue
  {
    using oxygen::input::ActionValue;
    using Type = data::pak::input::InputActionValueType;
    const auto loader = now.Engine().GetAssetLoader();
    const auto asset
      = loader != nullptr ? loader->GetInputActionAsset(action.Key()) : nullptr;
    switch (asset != nullptr ? asset->GetValueType() : Type::kBool) {
    case Type::kAxis1D:
      return ActionValue { Axis1D { .x = 0.0F } };
    case Type::kAxis2D:
      return ActionValue { Axis2D { .x = 0.0F, .y = 0.0F } };
    case Type::kBool:
      break;
    }
    return ActionValue { false };
  }

  auto HasHappened(const EngineAccess& now, const InputAction& action,
    const ActionEdge edge) -> bool
  {
    // A frame can have no fixed step, or several.
    if (const auto step = now.StepEdges(); step != nullptr) {
      return step->Has(action.Key(), edge);
    }
    const auto snapshot = FindSnapshot(now);
    return snapshot != nullptr
      && scripting::input::HasHappened(*snapshot, action.Key(), edge);
  }

  auto Listen(const EngineAccess& now, const InputAction& action,
    const ActionEdge edge, const Callback<oxygen::input::ActionValue>& callback,
    const bindings::EventListenerOptions& options)
    -> Result<events::EventConnection, Mistake>
  {
    const auto listener
      = now.Listeners().Add(scripting::input::NameOfEvent(action.Key(), edge),
        callback.Index(), options);
    if (!listener) {
      return Err(listener.error());
    }
    return Ok(events::EventConnection { *listener });
  }

  auto OptionsOf(const std::optional<ListenOptions>& given, const bool once)
    -> bindings::EventListenerOptions
  {
    const auto options = given.value_or(ListenOptions {});
    return {
      .phase = options.phase,
      .priority = options.priority,
      .once = once,
    };
  }

} // namespace

auto GetValue(const Asking& now, const InputAction& self)
  -> oxygen::input::ActionValue
{
  const auto snapshot = FindSnapshot(now);
  return snapshot != nullptr && snapshot->HasAction(self.Key())
    ? snapshot->GetActionValue(self.Key())
    : NothingOf(now, self);
}

auto GetIsOngoing(const Asking& now, const InputAction& self) -> bool
{
  const auto snapshot = FindSnapshot(now);
  return snapshot != nullptr && snapshot->IsActionOngoing(self.Key());
}

auto GetElapsedSeconds(const Asking& now, const InputAction& self) -> double
{
  const auto snapshot = FindSnapshot(now);
  return snapshot != nullptr
    ? std::chrono::duration<double> {
        snapshot->GetActionElapsedTime(self.Key()).get(),
      }.count()
    : 0.0;
}

auto GetWasStarted(const Changing& now, const InputAction& self) -> bool
{
  return HasHappened(now, self, ActionEdge::kStarted);
}

auto GetWasTriggered(const Changing& now, const InputAction& self) -> bool
{
  return HasHappened(now, self, ActionEdge::kTriggered);
}

auto GetWasCompleted(const Changing& now, const InputAction& self) -> bool
{
  return HasHappened(now, self, ActionEdge::kCompleted);
}

auto GetWasCanceled(const Changing& now, const InputAction& self) -> bool
{
  return HasHappened(now, self, ActionEdge::kCanceled);
}

auto On(const Asking& now, const InputAction& self, const ActionEdge edge,
  const Callback<oxygen::input::ActionValue>& callback,
  const std::optional<ListenOptions>& options)
  -> Result<events::EventConnection, Mistake>
{
  return Listen(now, self, edge, callback, OptionsOf(options, false));
}

auto Once(const Asking& now, const InputAction& self, const ActionEdge edge,
  const Callback<oxygen::input::ActionValue>& callback,
  const std::optional<ListenOptions>& options)
  -> Result<events::EventConnection, Mistake>
{
  return Listen(now, self, edge, callback, OptionsOf(options, true));
}

} // namespace oxygen::scripting::api::input
