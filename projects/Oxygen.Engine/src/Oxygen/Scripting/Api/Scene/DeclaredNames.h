//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string_view>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Module/DeclaredName.h>

//! \file
//! What the scripts of a node declare, for those who speak to the node.

namespace oxygen::scripting::api::scene {

using oxygen::scene::SceneNode;

//! What a script of the node hears under this name, one for each script that
//! does. Empty when nobody does.
auto FindHeard(const SceneNode& node, std::string_view message)
  -> std::vector<observer_ptr<const data::ScriptMessage>>;

//! Whether a script of the node declares a state of this name.
auto DeclaresState(const SceneNode& node, std::string_view name) -> bool;

//! Tells the author once when no script of the game declares this name. To
//! speak to a thing that does not hear it is no mistake: a tree is not hurt.
auto WarnIfUnknown(
  const EngineAccess& engine, DeclaredName kind, std::string_view name) -> void;

} // namespace oxygen::scripting::api::scene
