//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Input/ActionValue.h>
#include <Oxygen/Scripting/Api/Core/Events.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Callback.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/ListenOptions.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::input {

//! What a player can do, such as to steer or to sound a horn. A script has it
//! as a parameter. Which key it is, stands in the input file.
class InputAction {
public:
  explicit InputAction(const data::AssetKey& key)
    : key_(key)
  {
  }

  [[nodiscard]] auto Key() const -> const data::AssetKey& { return key_; }

  auto operator==(const InputAction&) const -> bool = default;

private:
  data::AssetKey key_;
};

//! What can become of an action. It starts, and ends with one of the last two.
enum class ActionEdge : std::uint8_t {
  kStarted,
  kTriggered,
  kCompleted,
  kCanceled,
};

//=== What it is now ===---------------------------------------------------//

//! What the action gives now: `true` or `false`, a number, or a vector with two
//! parts, as the action says. It is `false` or zero when nothing is going on.
auto GetValue(const Asking& now, const InputAction& self)
  -> oxygen::input::ActionValue;

//! Whether something is held, or has begun. It stays true after a trigger,
//! until the player lets go.
auto GetIsOngoing(const Asking& now, const InputAction& self) -> bool;

//! For how many seconds it has been going on. It is still there in the frame in
//! which it ends. Slow motion does not make it longer.
auto GetElapsedSeconds(const Asking& now, const InputAction& self) -> double;

//=== What has just happened ===-------------------------------------------//

//! Whether it began in this frame. In the fixed step, exactly one step sees it.
auto GetWasStarted(const Changing& now, const InputAction& self) -> bool;

//! Whether it happened in this frame, as the input file says: at the press,
//! after a long one, or at the end of one. In the fixed step, exactly one step
//! sees it.
auto GetWasTriggered(const Changing& now, const InputAction& self) -> bool;

//! Whether it ended in this frame, and had triggered before. In the fixed step,
//! exactly one step sees it.
auto GetWasCompleted(const Changing& now, const InputAction& self) -> bool;

//! Whether it ended in this frame, and had not triggered, or was interrupted.
//! In the fixed step, exactly one step sees it.
auto GetWasCanceled(const Changing& now, const InputAction& self) -> bool;

//=== Being told ===-------------------------------------------------------//

//! Calls `callback` each time that this becomes of the action, with its value.
//! It is called after all hooks of the gameplay phase. To do something in each
//! frame, look at the action instead.
auto On(const Asking& now, const InputAction& self, ActionEdge edge,
  const Callback<oxygen::input::ActionValue>& callback,
  const std::optional<ListenOptions>& options)
  -> Result<events::EventConnection, Mistake>;

//! Calls `callback` the next time that this becomes of the action, and never
//! again.
auto Once(const Asking& now, const InputAction& self, ActionEdge edge,
  const Callback<oxygen::input::ActionValue>& callback,
  const std::optional<ListenOptions>& options)
  -> Result<events::EventConnection, Mistake>;

} // namespace oxygen::scripting::api::input
