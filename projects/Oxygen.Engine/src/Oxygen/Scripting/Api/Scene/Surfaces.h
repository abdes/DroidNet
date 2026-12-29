//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/SurfaceId.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Scene/AssetChoices.h>
#include <Oxygen/Scripting/Api/Scene/SameNode.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/MayLeaveOut.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/WhileThere.h>

namespace oxygen::scripting::api::scene {

using oxygen::scene::SceneNode;

//! Surfaces of a thing, however many nodes it has. It holds no surface: each
//! use looks at the thing as it is then.
class SurfaceSelection {
public:
  SurfaceSelection(SceneNode thing, std::optional<data::AssetKey> worn)
    : thing_(std::move(thing))
    , worn_(worn)
  {
  }

  //! The node with which the thing begins.
  [[nodiscard]] auto Thing() const -> const SceneNode& { return thing_; }

  //! Only the surfaces that wear this material, if there is one.
  [[nodiscard]] auto Worn() const -> const std::optional<data::AssetKey>&
  {
    return worn_;
  }

  [[nodiscard]] auto operator==(const SurfaceSelection& other) const -> bool
  {
    return worn_ == other.worn_ && AreSameNode(thing_, other.thing_);
  }

private:
  SceneNode thing_;
  std::optional<data::AssetKey> worn_;
};

//! One surface of a node. It is gone when the node shows a geometry without it.
class Surface {
public:
  Surface(SceneNode node, const data::SurfaceId id)
    : node_(std::move(node))
    , id_(id)
  {
  }

  [[nodiscard]] auto Node(this auto& self) -> auto& { return self.node_; }
  [[nodiscard]] auto Id() const -> const data::SurfaceId& { return id_; }

  //! Whether the node shows it.
  [[nodiscard]] auto IsThere() const -> bool;

  [[nodiscard]] auto operator==(const Surface& other) const -> bool
  {
    return id_ == other.id_ && AreSameNode(node_, other.node_);
  }

private:
  SceneNode node_;
  data::SurfaceId id_;
};

//=== Surfaces of a thing ===----------------------------------------------//

//! The surfaces of the node and of all below it. With a material, only those
//! that wear it now. What is set on them holds for all.
auto Surfaces(const Asking& now, const SceneNode& self,
  const MayLeaveOut<MaterialChoice>& material)
  -> Result<SurfaceSelection, Mistake>;

//! Each surface, to look at it or to treat it differently from the others.
auto All(const Asking& now, const SurfaceSelection& self)
  -> std::vector<Surface>;

//! Puts a material on the surfaces. It cannot be `nil`: a surface always wears
//! one. To put back what they wear now, read it from each of `all()` first.
//! \write_only
auto SetMaterial(const Changing& now, SurfaceSelection& self,
  const MaterialChoice& material) -> Result<bool, Mistake>;

//! Shows or hides the surfaces, with `true` or `false`.
//! \write_only
auto SetVisible(const Changing& now, SurfaceSelection& self, bool visible)
  -> bool;

//! Lets the surfaces throw shadows, or not, with `true` or `false`.
//! \write_only
auto SetCastsShadows(
  const Changing& now, SurfaceSelection& self, bool casts_shadows) -> bool;

//! Colors the surfaces: what their materials show is multiplied with this. Each
//! part is from 0 to 1. White, `vector.one`, changes nothing, and nothing gets
//! brighter than it was: for that there is `glow`. It lies on top of the
//! material, and stays when this is another one.
//! \write_only
auto SetTint(const Changing& now, SurfaceSelection& self, const Vec3& tint)
  -> Result<bool, Mistake>;

//! Lets the surfaces give off light in addition to their materials. Each part
//! is 0 or more, in the unit of the emission of a material: 1 is bright, and 5
//! dazzles. Black, `vector.zero`, changes nothing. It lights nothing else.
//! \write_only
auto SetGlow(const Changing& now, SurfaceSelection& self, const Vec3& glow)
  -> Result<bool, Mistake>;

//! How much of the surfaces is there, from 0 to 1. At 1 nothing changes. Below,
//! they dissolve in a fine pattern, and their shadow with them. What is
//! transparent already gets clearer. At 0 nothing is seen, and all of it still
//! moves, collides and runs its scripts.
//! \write_only
auto SetOpacity(const Changing& now, SurfaceSelection& self, float opacity)
  -> Result<bool, Mistake>;

//=== One surface ===------------------------------------------------------//

//! The node that shows it.
auto GetNode(const Asking& now, const Surface& self) -> WhileThere<SceneNode>;

//! What tells it apart from the others of its geometry. It stays when the model
//! is imported again.
auto GetId(const Asking& now, const Surface& self) -> WhileThere<std::string>;

//! What it is called, for people to read. It comes from the file of the model:
//! it can be empty, and several can have the same.
auto GetName(const Asking& now, const Surface& self) -> WhileThere<std::string>;

//! The material that it wears. It begins with the one that the scene has put on
//! it, or else that of the model. To paint it for a while, read this first, and
//! set it again later. It cannot be set to `nil`.
auto GetMaterial(const Asking& now, const Surface& self)
  -> WhileThere<MaterialPtr>;
//! Puts another material on it.
auto SetMaterial(const Changing& now, Surface& self,
  const MaterialChoice& material) -> Result<bool, Mistake>;

//! Whether it is drawn when its node is: `true` or `false`.
auto GetVisible(const Asking& now, const Surface& self) -> WhileThere<bool>;
//! Shows or hides it.
auto SetVisible(const Changing& now, Surface& self, bool visible) -> bool;

//! Whether it throws shadows when its node does: `true` or `false`. One that is
//! hidden throws none.
auto GetCastsShadows(const Asking& now, const Surface& self)
  -> WhileThere<bool>;
//! Lets it throw shadows, or not.
auto SetCastsShadows(const Changing& now, Surface& self, bool casts_shadows)
  -> bool;

//! What the color of its material is multiplied with. It begins white, which
//! changes nothing.
auto GetTint(const Asking& now, const Surface& self) -> WhileThere<Vec3>;
//! Colors it. Each part is from 0 to 1.
auto SetTint(const Changing& now, Surface& self, const Vec3& tint)
  -> Result<bool, Mistake>;

//! The light that it gives off in addition to its material. It begins black,
//! which changes nothing.
auto GetGlow(const Asking& now, const Surface& self) -> WhileThere<Vec3>;
//! Lets it glow. Each part is 0 or more.
auto SetGlow(const Changing& now, Surface& self, const Vec3& glow)
  -> Result<bool, Mistake>;

//! How much of it is there. It begins at 1, which is all of it.
auto GetOpacity(const Asking& now, const Surface& self) -> WhileThere<float>;
//! Dissolves it, or brings it back, from 0 to 1.
auto SetOpacity(const Changing& now, Surface& self, float opacity)
  -> Result<bool, Mistake>;

} // namespace oxygen::scripting::api::scene
