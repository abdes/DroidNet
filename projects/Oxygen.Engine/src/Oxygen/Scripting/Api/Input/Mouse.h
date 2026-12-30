//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>

#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scripting/Api/Scene/Rays.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::input {

//! What a script has as `oxygen.input.mouse`: where the mouse is, and who has
//! it.
class Mouse {
public:
  auto operator==(const Mouse&) const -> bool = default;
};

//! Where the mouse is, and who has it.
inline constexpr Mouse kMouse {};

//! Where the mouse is in the picture, in pixels from the top left, also when a
//! user interface lies there. Nil when it is outside the picture.
auto GetPosition(const Asking& now, const Mouse& self) -> std::optional<Vec3>;

//! What lies under the mouse: the line from the camera of the picture through
//! that point. Nil when it is outside the picture. In the tick, it is where the
//! player aimed when they clicked. So the rules of a game ask this, and never
//! the camera, which belongs to whoever looks.
auto GetRay(const Asking& now, const Mouse& self) -> std::optional<scene::Ray>;

//! Whether a user interface over the scene has the mouse. It gets the clicks
//! then, and the actions of the game do not.
auto GetIsOverUi(const Asking& now, const Mouse& self) -> bool;

} // namespace oxygen::scripting::api::input
