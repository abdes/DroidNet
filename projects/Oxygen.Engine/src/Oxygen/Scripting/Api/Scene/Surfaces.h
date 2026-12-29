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

  //! Only the surfaces that came with this material, if there is one.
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
//! that came with it, whatever they wear now. What is set on them holds for
//! all.
auto Surfaces(const Asking& now, const SceneNode& self,
  const MayLeaveOut<MaterialChoice>& material)
  -> Result<SurfaceSelection, Mistake>;

//! Each surface, to look at it or to treat it differently from the others.
auto All(const Asking& now, const SurfaceSelection& self)
  -> std::vector<Surface>;

//! Puts a material on the surfaces. Nil gives each back what it came with.
//! \write_only
auto SetMaterial(const Changing& now, SurfaceSelection& self,
  const std::optional<MaterialChoice>& material) -> Result<bool, Mistake>;

//! Shows or hides the surfaces. Nil gives each back what it came with.
//! \write_only
auto SetVisible(const Changing& now, SurfaceSelection& self,
  const std::optional<bool>& visible) -> bool;

//! Lets the surfaces throw shadows, or not. Nil gives each back what it came
//! with.
//! \write_only
auto SetCastsShadows(const Changing& now, SurfaceSelection& self,
  const std::optional<bool>& casts_shadows) -> bool;

//=== One surface ===------------------------------------------------------//

//! The node that shows it.
auto GetNode(const Asking& now, const Surface& self) -> WhileThere<SceneNode>;

//! What tells it apart from the others of its geometry. It stays when the model
//! is imported again.
auto GetId(const Asking& now, const Surface& self) -> WhileThere<std::string>;

//! What it is called, for people to read. It comes from the file of the model:
//! it can be empty, and several can have the same.
auto GetName(const Asking& now, const Surface& self) -> WhileThere<std::string>;

//! The material that it wears. Set it to nil for the one that it came with.
auto GetMaterial(const Asking& now, const Surface& self)
  -> WhileThere<MaterialPtr>;
//! Puts another material on it.
auto SetMaterial(const Changing& now, Surface& self,
  const std::optional<MaterialChoice>& material) -> Result<bool, Mistake>;

//! Whether it is drawn when its node is. Set it to nil for what it came with.
auto GetVisible(const Asking& now, const Surface& self) -> WhileThere<bool>;
//! Shows or hides it.
auto SetVisible(const Changing& now, Surface& self,
  const std::optional<bool>& visible) -> bool;

//! Whether it throws shadows when its node does. One that is hidden throws
//! none. Set it to nil for what it came with.
auto GetCastsShadows(const Asking& now, const Surface& self)
  -> WhileThere<bool>;
//! Lets it throw shadows, or not.
auto SetCastsShadows(const Changing& now, Surface& self,
  const std::optional<bool>& casts_shadows) -> bool;

} // namespace oxygen::scripting::api::scene
