//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Scene/AssetChoices.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/WhileThere.h>

namespace oxygen::scripting::api::scene {

using oxygen::scene::SceneNode;

//! The room that a thing takes in the world, as a box along the axes.
struct WorldBounds {
  //! The corner with the least coordinates.
  Vec3 min { 0.0F, 0.0F, 0.0F };
  //! The corner with the largest coordinates.
  Vec3 max { 0.0F, 0.0F, 0.0F };
  //! The middle of the box.
  Vec3 center { 0.0F, 0.0F, 0.0F };
};

//! What decides how fine a geometry is drawn.
enum class LodPolicyKind : std::uint8_t {
  kFixed,
  kDistance,
  kScreenSpaceError,
};

//! How the level of detail of a node is chosen. The levels count from 1, the
//! finest.
struct LodPolicy {
  //! `fixed` always draws one level. `distance` goes by the distance to the
  //! camera, and `screen_space_error` by the size in the picture.
  LodPolicyKind kind { LodPolicyKind::kFixed };
  //! For `fixed`: the level. It is 1 when it is left out.
  std::optional<std::uint32_t> index;
  //! For `distance`: where each level ends, in radii of the geometry. The
  //! numbers rise.
  std::optional<std::vector<float>> thresholds;
  //! For `distance`: how far around a border both levels are right, as a part
  //! of the distance. It keeps a node at a border from changing in each frame.
  std::optional<float> hysteresis_ratio;
  //! For `screen_space_error`: from which radius on, in pixels, the finer level
  //! comes back. The numbers fall.
  std::optional<std::vector<float>> enter_finer_sse;
  //! For `screen_space_error`: down to which radius, in pixels, a level stays.
  //! The numbers fall.
  std::optional<std::vector<float>> exit_coarser_sse;
};

//=== What it shows ===----------------------------------------------------//

//! What the node shows, or nil when it shows nothing.
auto GetGeometry(const Asking& now, const SceneNode& self)
  -> std::optional<GeometryPtr>;
//! Shows a simple form such as "sphere", or a geometry that is loaded. Nil
//! shows nothing any more.
auto SetGeometry(const Changing& now, SceneNode& self,
  const std::optional<GeometryChoice>& geometry) -> Result<bool, Mistake>;

//! The room that the node takes in the world with all below it, as of the last
//! update. Nil when nothing of it shows a geometry, or no update has seen it
//! yet.
auto GetWorldBounds(const Asking& now, const SceneNode& self)
  -> std::optional<WorldBounds>;

//=== Whether it is seen ===-----------------------------------------------//

//! Whether the node is drawn. `true` or `false` is for the node, and for all
//! below it that has nothing set itself. `nil` sets nothing: the node follows
//! its parent. What is hidden still moves, collides and runs its scripts.
auto GetVisible(const Asking& now, const SceneNode& self) -> WhileThere<bool>;
//! Shows or hides the node, or has it follow its parent.
auto SetVisible(const Changing& now, SceneNode& self,
  const std::optional<bool>& visible) -> bool;

//! Whether the node throws shadows. `true` or `false` is for the node, and for
//! all below it that has nothing set itself. `nil` sets nothing: the node
//! follows its parent.
auto GetCastsShadows(const Asking& now, const SceneNode& self)
  -> WhileThere<bool>;
//! Lets the node throw shadows, or not, or has it follow its parent.
auto SetCastsShadows(const Changing& now, SceneNode& self,
  const std::optional<bool>& casts_shadows) -> bool;

//! Whether shadows fall on the node. `true` or `false` is for the node, and for
//! all below it that has nothing set itself. `nil` sets nothing: the node
//! follows its parent.
auto GetReceivesShadows(const Asking& now, const SceneNode& self)
  -> WhileThere<bool>;
//! Lets shadows fall on the node, or not, or has it follow its parent.
auto SetReceivesShadows(const Changing& now, SceneNode& self,
  const std::optional<bool>& receives_shadows) -> bool;

//=== What is drawn over the picture ===----------------------------------//

//! The color of a line around the node and all below it, or `nil` for none.
//! Each part is from 0 to 1. The line is dimmed where something else is in
//! front. One that has nothing set itself belongs to the line of the node above
//! it, so one line goes around the whole thing.
auto GetOutline(const Asking& now, const SceneNode& self)
  -> std::optional<Vec3>;
//! Draws a line around the node, or takes it away with `nil`.
auto SetOutline(const Changing& now, SceneNode& self,
  const std::optional<Vec3>& color) -> Result<bool, Mistake>;

//! The color in which the node and all below it are seen through what hides
//! them, or `nil` for not at all. Each part is from 0 to 1. In the open,
//! nothing is seen of it. One that has nothing set itself belongs to the
//! silhouette of the node above it.
auto GetSilhouette(const Asking& now, const SceneNode& self)
  -> std::optional<Vec3>;
//! Shows the node through what hides it, or no longer with `nil`.
auto SetSilhouette(const Changing& now, SceneNode& self,
  const std::optional<Vec3>& color) -> Result<bool, Mistake>;

//=== How fine it is drawn ===---------------------------------------------//

//! How many levels of detail the geometry has. Zero when there is none.
auto GetLodCount(const Asking& now, const SceneNode& self)
  -> WhileThere<std::uint32_t>;

//! How the level of detail is chosen. It begins as the scene has set it, or as
//! the geometry says. It is `nil` when the node shows nothing, and cannot be
//! set to `nil`.
auto GetLodPolicy(const Asking& now, const SceneNode& self)
  -> std::optional<LodPolicy>;
//! Chooses the level of detail in another way.
auto SetLodPolicy(const Changing& now, SceneNode& self, const LodPolicy& policy)
  -> Result<bool, Mistake>;

} // namespace oxygen::scripting::api::scene
