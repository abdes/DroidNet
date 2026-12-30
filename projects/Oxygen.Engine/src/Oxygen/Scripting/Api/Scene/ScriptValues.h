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
//! How a script gives a value to another one, or shows it: a parameter, a
//! state, or a part of a message.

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

//! What a value gets that is like \p declared. A value of another kind is
//! a mistake. \p owner is the node that has the script.
auto Fit(const data::ScriptParam& declared, const GivenValue& given,
  const oxygen::scene::SceneNode& owner) -> Result<SlotValue, Mistake>;

//! The values of a message, by name, as those who hear it get them.
using MessageValues = std::vector<std::pair<std::string, SlotValue>>;

//! What a message of this declaration has. A value that is not declared is a
//! mistake, and so is one that is missing and has no default.
auto ToMessageValues(const data::ScriptMessage& declared,
  const GivenParams& given, const oxygen::scene::SceneNode& owner)
  -> Result<MessageValues, Mistake>;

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
