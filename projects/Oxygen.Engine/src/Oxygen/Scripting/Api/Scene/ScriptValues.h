//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Input/Actions.h>
#include <Oxygen/Scripting/Api/Input/Contexts.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>

//! \file
//! How a script gives a value to a parameter of another one.

namespace oxygen::scripting::api::scene {

//! A value as a script writes it. What it means depends on the parameter: a
//! number can be whole or not, and a text can name an asset.
using GivenValue
  = std::variant<bool, double, std::string, Vec3, std::vector<float>,
    oxygen::scene::SceneNode, input::InputAction, input::InputContext>;

//! Values for several parameters, by name.
class GivenParams {
public:
  using Entry = std::pair<std::string, GivenValue>;

  auto Add(std::string name, GivenValue value) -> void
  {
    entries_.emplace_back(std::move(name), std::move(value));
  }

  [[nodiscard]] auto Entries() const -> const std::vector<Entry>&
  {
    return entries_;
  }

private:
  std::vector<Entry> entries_;
};

//! The same as a slot keeps it.
struct SlotValue {
  data::ScriptParam value;
  //! For a parameter that is a node.
  std::optional<oxygen::scene::SceneNode> node;
};

//! What the parameter of this name gets. A name that the script does not
//! declare is a mistake, and so is a value of another kind. \p owner is the
//! node that has the script.
auto ToSlotValue(const data::ScriptAsset& script, std::string_view name,
  const GivenValue& given, const oxygen::scene::SceneNode& owner)
  -> Result<SlotValue, Mistake>;

//! Sets a parameter of one of the slots of the node.
auto Assign(oxygen::scene::SceneNode& node,
  const oxygen::scene::SceneNode::Scripting::Slot& slot, std::string_view name,
  const SlotValue& value) -> void;

} // namespace oxygen::scripting::api::scene
