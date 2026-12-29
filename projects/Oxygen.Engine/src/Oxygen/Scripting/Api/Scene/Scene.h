//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <string>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Scene/Queries.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::scripting::api {

using oxygen::scene::SceneNode;

//! What a script has as `oxygen.scene`. It has no scene of its own, so it can
//! be kept: it always means the one that runs.
class Scene {
public:
  auto operator==(const Scene&) const -> bool = default;
};

//! What makes the sky and the air of a scene.
class SceneEnvironment {
public:
  explicit SceneEnvironment(const observer_ptr<oxygen::scene::Scene> scene)
    : scene_(scene)
  {
  }

  //! Null when no scene runs.
  [[nodiscard]] auto Owner() const { return scene_; }

private:
  observer_ptr<oxygen::scene::Scene> scene_;
};

//! The scene that runs.
inline constexpr Scene kScene {};

//! Makes a node with nothing on it, below `parent`, or as a root when there is
//! none. Nil when the parent is gone.
auto Create(const ChangingTree& now, const Scene& self, const std::string& name,
  const std::optional<SceneNode>& parent) -> std::optional<SceneNode>;

//! Removes a node with all below it. To keep something, hang it elsewhere
//! first. False when the node was gone already.
auto Destroy(const ChangingTree& now, const Scene& self, SceneNode& node)
  -> bool;

//! The nodes whose path fits a pattern: `Quay/Lamp`, `Quay/*/Lamp` for one name
//! in between, or `**/Crate` for any depth. Nothing is searched until the query
//! is asked.
auto Query(const Asking& now, const Scene& self, const std::string& pattern)
  -> scene::SceneQuery;

//! The node through which the scene is seen, or nil when there is none.
//! `set_active_camera` changes it.
auto GetActiveCamera(const Asking& now, const Scene& self)
  -> std::optional<SceneNode>;

//! Shows the scene through the camera of a node. Refused when it has none.
auto SetActiveCamera(const Changing& now, const Scene& self, SceneNode& node)
  -> Result<void, Refusal>;

//! What makes the sky and the air, such as the fog.
auto GetEnvironment(const Asking& now, const Scene& self) -> SceneEnvironment;

} // namespace oxygen::scripting::api
