//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <string>

#include <Oxygen/Core/Types/AssetKey.h>

namespace oxygen::input {
class InputSnapshot;
} // namespace oxygen::input

namespace oxygen::scripting::api::input {
enum class ActionEdge : std::uint8_t;
} // namespace oxygen::scripting::api::input

namespace oxygen::scripting::input {

//! Whether this has become of the action in the frame of the snapshot.
[[nodiscard]] auto HasHappened(const oxygen::input::InputSnapshot& snapshot,
  const data::AssetKey& action, api::input::ActionEdge edge) -> bool;

//! The event that tells scripts of it: `input.action.<key>.<edge>`.
[[nodiscard]] auto NameOfEvent(
  const data::AssetKey& action, api::input::ActionEdge edge) -> std::string;

} // namespace oxygen::scripting::input
