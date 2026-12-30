//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <string_view>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Core/Events.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/ListenOptions.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

//! \file
//! How a script listens to a node, or to all of them.

namespace oxygen::scripting::api::scene {

//! What somebody listens to.
struct Listened {
  bindings::EventKind kind { bindings::EventKind::kSaid };
  std::string_view name;
  //! Empty for the whole scene.
  std::optional<oxygen::scene::SceneNode> node;
};

//! Has the function at \p callback on the stack called for it.
auto Listen(const Asking& now, const Listened& to, int callback,
  const std::optional<ListenOptions>& options, bool once)
  -> Result<events::EventConnection, Mistake>;

} // namespace oxygen::scripting::api::scene
