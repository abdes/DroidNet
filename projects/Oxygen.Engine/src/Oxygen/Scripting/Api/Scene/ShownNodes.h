//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <vector>

#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Scene/AssetChoices.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::scene {

//! A thing as a script means it: \p thing and all nodes below it that show a
//! geometry. None when it is gone.
auto NodesThatShow(
  const EngineAccess& engine, const oxygen::scene::SceneNode& thing)
  -> std::vector<oxygen::scene::SceneNode>;

//! Puts \p material on every surface of \p thing.
auto Dress(const EngineAccess& engine, const oxygen::scene::SceneNode& thing,
  const MaterialPtr& material) -> void;

} // namespace oxygen::scripting::api::scene
