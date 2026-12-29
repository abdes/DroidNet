//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <functional>
#include <string>
#include <string_view>

#include "InputSystem/InputWatch.h"

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/ViewPort.h>

namespace oxygen::examples::input_system {

//! Where in the window the scene and the two parts of the view are.
struct Layout {
  ViewPort scene;
  ViewPort timeline; //!< Below the scene.
  ViewPort sets; //!< To the right of both.
};

//! Divides what the user interface has left of the window.
[[nodiscard]] auto DivideWindow(const ViewPort& free, float line_height)
  -> Layout;

//! Draws what the watch has seen: a track for each action, with the last
//! seconds of it, and the sets of keys as they lie above each other.
class InputView {
public:
  //! Plays the gesture of an action, or its mistake.
  using ShowMe = std::function<void(std::string_view action, bool mistake)>;

  InputView(observer_ptr<const InputWatch> watch, ShowMe show_me);

  auto Draw(const Layout& layout) -> void;

private:
  auto DrawTimeline(const ViewPort& area) const -> void;
  auto DrawTrack(const Track& track) const -> void;
  auto DrawKeys(std::span<const platform::InputSlot> keys) const -> void;
  auto DrawSets(const ViewPort& area) const -> void;

  observer_ptr<const InputWatch> watch_;
  ShowMe show_me_;
};

} // namespace oxygen::examples::input_system
