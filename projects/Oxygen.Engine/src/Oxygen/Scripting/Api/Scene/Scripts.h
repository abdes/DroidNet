//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Base/Uuid.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/RuntimeScriptSlotId.h>
#include <Oxygen/Scripting/Api/Scene/AssetChoices.h>
#include <Oxygen/Scripting/Api/Scene/SameNode.h>
#include <Oxygen/Scripting/Api/Scene/ScriptValues.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/MayLeaveOut.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/WhileThere.h>

namespace oxygen::scripting::api::scene {

using oxygen::scene::SceneNode;

//! A script on a node. It is gone when it is taken off, or its node goes.
class NodeScript {
public:
  using Slot = SceneNode::Scripting::Slot;

  //! \p slot is one of the node.
  NodeScript(SceneNode node, const Slot& slot);

  [[nodiscard]] auto Node(this auto& self) -> auto& { return self.node_; }
  [[nodiscard]] auto SlotId() const -> oxygen::scene::RuntimeScriptSlotId
  {
    return slot_id_;
  }

  //! Its slot, or null when it is gone. Valid until the node gets another
  //! script, or loses one.
  [[nodiscard]] auto Find() const -> observer_ptr<const Slot>;

  [[nodiscard]] auto operator==(const NodeScript& other) const -> bool
  {
    return slot_id_ == other.slot_id_ && component_ == other.component_
      && AreSameNode(node_, other.node_);
  }

private:
  SceneNode node_;
  oxygen::scene::RuntimeScriptSlotId slot_id_;
  //! A node can lose its scripts and get others, with the same numbers.
  Uuid component_;
};

//! The parameters of a script, for others to read and to set.
class NodeScriptParams {
public:
  explicit NodeScriptParams(NodeScript script)
    : script_(std::move(script))
  {
  }

  [[nodiscard]] auto Script() const -> const NodeScript& { return script_; }

private:
  NodeScript script_;
};

//! What a script has from the beginning.
struct NodeScriptSettings {
  //! The values of its parameters, by name. One that is not named has its usual
  //! value.
  std::optional<GivenParams> params;
  //! When it runs among all scripts: a lower number is earlier. It is 0 when
  //! nobody says otherwise.
  std::optional<std::int32_t> execution_order;
  //! Whether it runs. One that is off starts when it is switched on.
  std::optional<bool> enabled;
};

//=== On a node ===---------------------------------------------------------//

//! The scripts on the node, in the order in which they were added. What is
//! below the node has its own. With an asset, only those that run this one.
auto Scripts(const Asking& now, const SceneNode& self,
  const MayLeaveOut<ScriptChoice>& asset)
  -> Result<std::vector<NodeScript>, Mistake>;

//! Puts another script on the node. It starts in the next frame, or as soon as
//! its code is there. Refused when the script is not loaded: one that is a
//! parameter is loaded with the scene.
auto AddScript(const Changing& now, SceneNode& self, const ScriptChoice& asset,
  const std::optional<NodeScriptSettings>& settings)
  -> Result<NodeScript, Failure>;

//=== On a script ===-------------------------------------------------------//

//! Takes the script off its node. A hook that runs is finished first, and then
//! `on_destroy` is called. False when it was gone already.
auto Remove(const Changing& now, NodeScript& self) -> bool;

//! Whether the script is still on its node.
auto IsAlive(const Asking& now, const NodeScript& self) -> bool;

//! The node that it is on.
auto GetNode(const Asking& now, const NodeScript& self)
  -> WhileThere<SceneNode>;

//! The reference of the script that it runs, as a parameter has it.
auto GetAsset(const Asking& now, const NodeScript& self)
  -> WhileThere<std::string>;

//! When it runs among all scripts: a lower number is earlier.
auto GetExecutionOrder(const Asking& now, const NodeScript& self)
  -> WhileThere<std::int32_t>;

//! Whether it runs. While it is off, none of its hooks is called and it hears
//! nothing. It forgets nothing, and goes on where it was.
auto GetEnabled(const Asking& now, const NodeScript& self) -> WhileThere<bool>;
//! Switches it on or off.
auto SetEnabled(const Changing& now, NodeScript& self, bool enabled) -> bool;

//! The values of its parameters. `script.params.speed = 4` changes one, and the
//! script reads the new value the next time. With `nil`, the usual value counts
//! again. `for name, value in script.params` goes over all.
auto GetParams(const Asking& now, const NodeScript& self)
  -> WhileThere<NodeScriptParams>;

} // namespace oxygen::scripting::api::scene
