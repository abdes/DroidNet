//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_timer.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Composition/TypeQueries.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Platform/Input.h>
#include <Oxygen/Platform/InputEvent.h>
#include <Oxygen/Platform/Platform.h>
#include <Oxygen/Platform/PlatformEvent.h>
#include <Oxygen/Platform/SDL/InputTranslation.h>
#include <Oxygen/Platform/SDL/Wrapper.h>
#include <Oxygen/Platform/Types.h>

using oxygen::platform::ButtonState;
using oxygen::platform::EventPump;
using oxygen::platform::InputEvent;
using oxygen::platform::Key;
using oxygen::platform::KeyEvent;
using oxygen::platform::MouseButtonEvent;
using oxygen::platform::MouseMotionEvent;
using oxygen::platform::MouseWheelEvent;

namespace {

auto ModifierOf(const Key key) -> SDL_Keymod
{
  switch (key) {
  case Key::kLeftShift:
    return SDL_KMOD_LSHIFT;
  case Key::kRightShift:
    return SDL_KMOD_RSHIFT;
  case Key::kLeftControl:
    return SDL_KMOD_LCTRL;
  case Key::kRightControl:
    return SDL_KMOD_RCTRL;
  case Key::kLeftAlt:
    return SDL_KMOD_LALT;
  case Key::kRightAlt:
    return SDL_KMOD_RALT;
  case Key::kLeftMeta:
    return SDL_KMOD_LGUI;
  case Key::kRightMeta:
    return SDL_KMOD_RGUI;
  default:
    return SDL_KMOD_NONE;
  }
}

//! The character that a key types; 0 when it types none.
auto CharacterOf(const Key key, const SDL_KeyboardEvent& native) -> char
{
  const auto code = native.key;
  const auto modifiers = native.mod;
  constexpr auto kNoText = SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI;
  if ((modifiers & kNoText) != 0U) {
    return 0;
  }
  if (key >= Key::kA && key <= Key::kZ) {
    const auto first = (modifiers & SDL_KMOD_SHIFT) != 0U ? 'A' : 'a';
    return static_cast<char>(
      first + (static_cast<int>(key) - static_cast<int>(Key::kA)));
  }
  if (key >= Key::kKeypad0 && key <= Key::kKeypad9) {
    return static_cast<char>(
      '0' + (static_cast<int>(key) - static_cast<int>(Key::kKeypad0)));
  }
  return code >= SDLK_SPACE && code <= SDLK_TILDE ? static_cast<char>(code) : 0;
}

//! The character as a text that lives as long as the program: SDL keeps only
//! the pointer until the event is read.
auto TextOf(const char character) -> const char*
{
  constexpr std::size_t kCharacters = 0x80U;
  static constexpr auto kTexts = [] {
    auto texts = std::array<std::array<char, 2>, kCharacters> {};
    for (std::size_t i = 0U; i < kCharacters; ++i) {
      texts.at(i).at(0) = static_cast<char>(i);
    }
    return texts;
  }();
  return kTexts.at(static_cast<std::size_t>(character)).data();
}

} // namespace

EventPump::EventPump()
  : event_source_([this]() -> co::Co<PlatformEvent> {
    co_await poll_.Park();
    auto event = PlatformEvent::Create<SDL_Event>();

    if (shutdown_requested_.load()) {
      // Don't poll SDL anymore, just return an empty event
      co_return std::move(event);
    }

    auto* sdl_event = event.NativeEventAs<SDL_Event>();
    const auto got_one = sdl::PollEvent(sdl_event);
    if (!got_one) { // There should always be an event
      ABORT_F("Expected a queued SDL event");
    }
    co_return std::move(event);
  })
{
  DLOG_F(INFO, "Platform event pump created");
}

auto EventPump::PollOne() -> bool
{
  if (sdl::PollEvent(nullptr)) {
    poll_.UnParkAll();
    return true;
  }
  return false;
}

auto EventPump::PollAll() -> void
{
  for (auto left = sdl::CountEvents(); left > 0; --left) {
    if (poll_.Empty() || !PollOne()) {
      return;
    }
  }
}

auto EventPump::Post(const InputEvent& event) -> void
{
  const auto timestamp = SDL_GetTicksNS();
  const auto window_id = event.GetWindowId();
  if (Is<KeyEvent>(event)) {
    const auto& key_event = static_cast<const KeyEvent&>(event);
    const auto key = key_event.GetKeyCode();
    const auto is_down = key_event.GetKeyState() == ButtonState::kPressed;
    const std::uint32_t modifier = ModifierOf(key);
    const std::uint32_t others = posted_modifiers_ & ~modifier;
    posted_modifiers_
      = static_cast<std::uint16_t>(is_down ? others | modifier : others);

    SDL_Event native {};
    native.key.type = is_down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
    native.key.timestamp = timestamp;
    native.key.windowID = window_id;
    native.key.key = sdl::KeyCodeOf(key);
    native.key.mod = posted_modifiers_;
    native.key.down = is_down;
    sdl::PushEvent(&native);

    if (const auto character = CharacterOf(key, native.key);
      is_down && character != 0) {
      SDL_Event text {};
      text.text.type = SDL_EVENT_TEXT_INPUT;
      text.text.timestamp = timestamp;
      text.text.windowID = window_id;
      text.text.text = TextOf(character);
      sdl::PushEvent(&text);
    }
  } else if (Is<MouseButtonEvent>(event)) {
    const auto& button = static_cast<const MouseButtonEvent&>(event);
    const auto is_down = button.GetButtonState() == ButtonState::kPressed;
    SDL_Event native {};
    native.button.type
      = is_down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    native.button.timestamp = timestamp;
    native.button.windowID = window_id;
    native.button.button = sdl::MouseButtonCodeOf(button.GetButton());
    native.button.down = is_down;
    native.button.clicks = 1U;
    native.button.x = button.GetPosition().x;
    native.button.y = button.GetPosition().y;
    sdl::PushEvent(&native);
  } else if (Is<MouseMotionEvent>(event)) {
    const auto& motion = static_cast<const MouseMotionEvent&>(event);
    SDL_Event native {};
    native.motion.type = SDL_EVENT_MOUSE_MOTION;
    native.motion.timestamp = timestamp;
    native.motion.windowID = window_id;
    native.motion.x = motion.GetPosition().x;
    native.motion.y = motion.GetPosition().y;
    native.motion.xrel = motion.GetMotion().dx;
    native.motion.yrel = motion.GetMotion().dy;
    sdl::PushEvent(&native);
  } else if (Is<MouseWheelEvent>(event)) {
    const auto& wheel = static_cast<const MouseWheelEvent&>(event);
    SDL_Event native {};
    native.wheel.type = SDL_EVENT_MOUSE_WHEEL;
    native.wheel.timestamp = timestamp;
    native.wheel.windowID = window_id;
    native.wheel.x = wheel.GetScrollAmount().dx;
    native.wheel.y = wheel.GetScrollAmount().dy;
    native.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
    native.wheel.mouse_x = wheel.GetPosition().x;
    native.wheel.mouse_y = wheel.GetPosition().y;
    sdl::PushEvent(&native);
  } else if (Is<MouseLeaveEvent>(event)) {
    SDL_Event native {};
    native.window.type = SDL_EVENT_WINDOW_MOUSE_LEAVE;
    native.window.timestamp = timestamp;
    native.window.windowID = window_id;
    sdl::PushEvent(&native);
  } else {
    LOG_F(WARNING, "an input event of an unknown kind is not posted");
  }
}

auto EventPump::Shutdown() -> void
{
  // Set the shutdown flag to prevent new coroutines from suspending
  shutdown_requested_.store(true);

  // Wake up any coroutines that are currently parked waiting for events
  // They will see the shutdown flag and complete immediately
  poll_.UnParkAll();

  DLOG_F(
    INFO, "EventPump shutdown requested -> no more events will be processed");
}
