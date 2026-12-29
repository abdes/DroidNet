//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "InputSystem/InputWatch.h"

#include <Oxygen/Input/InputActionMapping.h>
#include <Oxygen/Platform/Input.h>

namespace oxygen::examples::input_system {

//! A key that goes down or up at some time.
struct KeyMove {
  Seconds at {};
  platform::InputSlot key;
  bool is_down { false };
};

//! What somebody has to do to trigger an action.
struct Gesture {
  std::vector<KeyMove> right;
  //! How it does not work. Empty when nothing can go wrong.
  std::vector<KeyMove> mistake;
  std::string mistake_name; //!< Such as "Too early".
};

//! Works out the gesture for a mapping from its triggers.
/*!
 \param watch Where the keys of the other actions are found that a chord, a
 chain or a combo waits for.
 \return Nothing for what is no key and no button.
*/
[[nodiscard]] auto FindGesture(const input::InputActionMapping& mapping,
  const InputWatch& watch) -> std::optional<Gesture>;

//! Plays the moves of a gesture in their time.
class GesturePlayer {
public:
  using Send
    = std::function<void(const platform::InputSlot& key, bool is_down)>;

  explicit GesturePlayer(Send send)
    : send_(std::move(send))
  {
  }

  //! Lets go of what the last one still holds, and begins.
  auto Play(std::vector<KeyMove> moves) -> void;
  auto Advance(Seconds step) -> void;
  [[nodiscard]] auto IsPlaying() const -> bool { return next_ < moves_.size(); }

private:
  auto LetGo() -> void;

  Send send_;
  std::vector<KeyMove> moves_;
  std::size_t next_ { 0U };
  Seconds time_ {};
};

} // namespace oxygen::examples::input_system
