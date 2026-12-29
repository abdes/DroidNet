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
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Core/Events.h>
#include <Oxygen/Scripting/Api/Scene/AssetChoices.h>
#include <Oxygen/Scripting/Api/Scene/Queries.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Callback.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/ListenOptions.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Names.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::scripting::api::scene {

//! What a node has from the beginning. The names are those of its fields.
struct NodeSettings {
  //! The node that it hangs on.
  std::optional<oxygen::scene::SceneNode> parent;
  //! The position, seen from the parent.
  std::optional<Vec3> local_position;
  //! The rotation, seen from the parent.
  std::optional<Quat> local_rotation;
  //! The scale, seen from the parent.
  std::optional<Vec3> local_scale;
  //! What it shows: a simple form such as "sphere", or a geometry that is
  //! loaded.
  std::optional<GeometryChoice> geometry;
  //! What all its surfaces wear.
  std::optional<MaterialChoice> material;
  //! Whether it is drawn.
  std::optional<bool> visible;
};

//! What a copy has instead of what the original has.
struct CopySettings {
  //! The name of the copy.
  std::optional<std::string> name;
  NodeSettings node;
};

} // namespace oxygen::scripting::api::scene

namespace oxygen::scripting::api {

using oxygen::scene::SceneNode;

// A script sees one flat list.
template <> struct ScriptView<scene::CopySettings> {
  static constexpr auto kBeside = &scene::CopySettings::node;
};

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

//! Makes a node, with all that `settings` names. Without a parent it is a root
//! of the scene. Nil when the parent is gone, and then nothing is made.
auto Create(const ChangingTree& now, const Scene& self, const std::string& name,
  const std::optional<scene::NodeSettings>& settings)
  -> Result<std::optional<SceneNode>, Mistake>;

//! Makes another one of a node, with all below it: what they show, their
//! lights, cameras and scripts, which start anew. It hangs beside the original,
//! at the same place, unless `settings` says otherwise. A material is for all
//! its surfaces. Nil when the node or the parent is gone.
auto Copy(const ChangingTree& now, const Scene& self, const SceneNode& node,
  const std::optional<scene::CopySettings>& settings)
  -> Result<std::optional<SceneNode>, Mistake>;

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

//! Calls `callback` when anything in the scene says this. It gets the values of
//! the message, and the node that has said it.
auto On(const Asking& now, const Scene& self, const std::string& message,
  const MessageCallback& callback, const std::optional<ListenOptions>& options)
  -> Result<events::EventConnection, Mistake>;

//! Calls `callback` the next time that anything in the scene says this, and
//! never again.
auto Once(const Asking& now, const Scene& self, const std::string& message,
  const MessageCallback& callback, const std::optional<ListenOptions>& options)
  -> Result<events::EventConnection, Mistake>;

//! What makes the sky and the air, such as the fog.
auto GetEnvironment(const Asking& now, const Scene& self) -> SceneEnvironment;

} // namespace oxygen::scripting::api
