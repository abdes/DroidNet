//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <string>

#include <Oxygen/Base/NamedType.h>

namespace oxygen::scene {

//! Names one script slot of a live `ScriptingComponent`.
/*!
 It stays the same as long as the slot exists, also when other slots of the
 component come or go, and no later slot of the component gets it again. It is
 made at runtime, and has nothing to do with the slot ids of cooked scenes.
*/
using RuntimeScriptSlotId
  = oxygen::NamedType<uint64_t, struct RuntimeScriptSlotIdTag,
    oxygen::Comparable, oxygen::Hashable, oxygen::DefaultInitialized>;

[[nodiscard]] inline auto to_string(const RuntimeScriptSlotId id) -> std::string
{
  return "RuntimeScriptSlotId{" + std::to_string(id.get()) + "}";
}

} // namespace oxygen::scene
