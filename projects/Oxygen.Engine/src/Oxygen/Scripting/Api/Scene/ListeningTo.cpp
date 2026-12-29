//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Core/Events.h>
#include <Oxygen/Scripting/Api/Scene/DeclaredNames.h>
#include <Oxygen/Scripting/Api/Scene/ListeningTo.h>
#include <Oxygen/Scripting/Api/Scene/MessageBindings.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/ListenOptions.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Module/DeclaredName.h>

namespace oxygen::scripting::api::scene {

auto Listen(const Asking& now, const Listened& to, const int callback,
  const std::optional<ListenOptions>& options, const bool once)
  -> Result<events::EventConnection, Mistake>
{
  const auto wanted = options.value_or(ListenOptions {});
  auto listening = bindings::EventListenerOptions {
    .kind = to.kind,
    .phase = wanted.phase,
    .priority = wanted.priority,
    .once = once,
  };
  if (to.node) {
    listening.thing = bindings::NumberOf(*to.node);
    listening.is_there = [node = *to.node] -> bool { return node.IsAlive(); };
  }
  const auto listener = now.Listeners().Add(to.name, callback, listening);
  if (!listener) {
    return Err(listener.error());
  }
  WarnIfUnknown(now,
    to.kind == bindings::EventKind::kChanged ? DeclaredName::kState
                                             : DeclaredName::kSaid,
    to.name);
  return Ok(events::EventConnection { *listener });
}

} // namespace oxygen::scripting::api::scene
