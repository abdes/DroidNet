//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <bitset>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

#include <Oxygen/Core/Types/AssetKey.h>

namespace oxygen::engine {
class FrameContext;
} // namespace oxygen::engine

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

//! What has become of the actions, as the fixed step sees it.
/*!
 A frame can have no step, or several. So what happens in a frame waits for the
 next step, and only that one sees it. A press is one jump then, at any number
 of frames in a second.
*/
class StepEdges {
public:
  //! Takes in what has happened in a frame, once.
  auto Take(const engine::FrameContext& frame) -> void;

  //! A step begins. It sees what no step has seen yet.
  auto BeginStep() -> void;

  [[nodiscard]] auto Has(
    const data::AssetKey& action, api::input::ActionEdge edge) const -> bool;

private:
  static constexpr auto kEdgeCount = std::size_t { 4 };
  using Edges = std::unordered_map<data::AssetKey, std::bitset<kEdgeCount>>;

  Edges waiting_;
  Edges seen_;
  //! The last frame that was taken in.
  std::shared_ptr<const oxygen::input::InputSnapshot> taken_;
};

} // namespace oxygen::scripting::input
