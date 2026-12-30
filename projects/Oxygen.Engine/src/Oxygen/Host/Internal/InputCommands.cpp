//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Control/CommandDispatcher.h>
#include <Oxygen/Core/Time/Types.h>
#include <Oxygen/Host/Internal/InputCommands.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Awaitables.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Platform/Input.h>
#include <Oxygen/Platform/InputEvent.h>
#include <Oxygen/Platform/Platform.h>
#include <Oxygen/Platform/Types.h>
#include <Oxygen/Platform/Window.h>

namespace oxygen::host {

namespace {

  using commands::CommandArgs;
  using commands::CommandContext;
  using commands::CommandDefinition;
  using commands::CommandParam;
  using commands::CommandResult;
  using commands::ExecutionStatus;
  using commands::ParamType;
  using commands::ParamValue;
  using platform::ButtonState;
  using platform::InputEvent;
  using platform::InputSlots;
  using platform::MouseButton;

  constexpr std::string_view kTap = "tap";
  constexpr std::string_view kPress = "press";
  constexpr std::string_view kRelease = "release";

  //! Farther than any mouse moves or any wheel turns in one go.
  constexpr double kMaxDistance = 100'000.0;

  struct NamedMouseButton {
    std::string_view name;
    MouseButton button;
  };
  constexpr auto kMouseButtons = std::array {
    NamedMouseButton { .name = "left", .button = MouseButton::kLeft },
    NamedMouseButton { .name = "right", .button = MouseButton::kRight },
    NamedMouseButton { .name = "middle", .button = MouseButton::kMiddle },
    NamedMouseButton { .name = "extra1", .button = MouseButton::kExtButton1 },
    NamedMouseButton { .name = "extra2", .button = MouseButton::kExtButton2 },
  };

  //! Posts input events and waits for the frames that see them; outlives the
  //! module that registered the commands.
  class InputPlayer final {
  public:
    using FindWindow = std::function<observer_ptr<platform::Window>()>;

    InputPlayer(std::shared_ptr<Platform> platform, FindWindow find_window,
      const observer_ptr<control::CommandDispatcher> dispatcher)
      : platform_(std::move(platform))
      , find_window_(std::move(find_window))
      , dispatcher_(dispatcher)
    {
    }

    [[nodiscard]] auto WindowId() const -> platform::WindowIdType
    {
      const auto window = find_window_();
      return window ? window->Id() : platform::kInvalidWindowId;
    }

    //! Where the mouse is in the window; none without a window.
    [[nodiscard]] auto MousePosition() const -> std::optional<SubPixelPosition>
    {
      const auto window = find_window_();
      return window ? std::optional { window->MousePosition() } : std::nullopt;
    }

    //! Moves the mouse as a hand does: it is at another place, and the input
    //! gets the distance.
    auto MoveMouse(const SubPixelMotion distance) -> co::Co<>
    {
      if (const auto window = find_window_()) {
        const auto from = window->MousePosition();
        window->PlaceMouse(SubPixelPosition {
          .x = from.x + distance.dx,
          .y = from.y + distance.dy,
        });
      }
      co_await Send(std::make_shared<platform::MouseMotionEvent>(Now(),
        WindowId(), MousePosition().value_or(SubPixelPosition {}), distance));
    }

    [[nodiscard]] auto Now() const -> time::PhysicalTime
    {
      return platform_->GetPhysicalClock().Now();
    }

    //! Sends an event, and waits until a frame has seen it.
    auto Send(std::shared_ptr<InputEvent> event) -> co::Co<>
    {
      co_await Post(std::move(event));
      co_await Seen();
    }

    //! Hands an event to the input system, as soon as there is room for it, and
    //! waits until the frame that reads it is over; false when the input is
    //! closed.
    auto Inject(std::shared_ptr<InputEvent> event) -> co::Co<bool>
    {
      auto& queue = platform_->Input().ForWrite();
      const auto is_late = queue.Full();
      if (!co_await queue.Send(std::move(event))) {
        co_return false;
      }
      co_await dispatcher_->NextFrame();
      if (is_late) {
        // There was room only when this frame had read its input.
        co_await dispatcher_->NextFrame();
      }
      co_return true;
    }

    using MakeEvent = std::function<std::shared_ptr<InputEvent>(ButtonState)>;

    //! Presses, releases, or does both with `frames` frames in between.
    auto Push(MakeEvent make_event, std::string action, const int64_t frames)
      -> co::Co<>
    {
      if (action == kTap) {
        // The key comes up however the hold ends, also when the command is
        // called off.
        co_await co::AnyOf(Hold(make_event, frames),
          co::UntilCancelledAnd([this, &make_event] -> co::Co<> {
            co_await Post(make_event(ButtonState::kReleased));
          }));
        co_await Seen();
        co_return;
      }
      co_await Send(make_event(
        action == kPress ? ButtonState::kPressed : ButtonState::kReleased));
    }

  private:
    //! Puts an event into the input of the platform, and lets the platform
    //! handle it.
    auto Post(std::shared_ptr<InputEvent> event) -> co::Co<>
    {
      auto& events = platform_->Events();
      events.Post(*event);
      while (events.IsRunning() && events.PollOne()) {
        co_await co::kYield;
      }
    }

    //! The input of the frame that runs may have been read already, so it takes
    //! the whole next one.
    auto Seen() -> co::Co<>
    {
      co_await dispatcher_->NextFrame();
      co_await dispatcher_->NextFrame();
    }

    // NOLINTNEXTLINE(*-avoid-reference-coroutine-parameters)
    auto Hold(const MakeEvent& make_event, const int64_t frames) -> co::Co<>
    {
      co_await Post(make_event(ButtonState::kPressed));
      for (int64_t frame = 0; frame < frames; ++frame) {
        co_await dispatcher_->NextFrame();
      }
    }

    std::shared_ptr<Platform> platform_;
    FindWindow find_window_;
    observer_ptr<control::CommandDispatcher> dispatcher_;
  };

  auto ActionParam() -> CommandParam
  {
    return CommandParam {
      .name = "action",
      .type = ParamType::kEnum,
      .help = "tap presses and releases; press holds until a release",
      .default_value = ParamValue { std::string(kTap) },
      .allowed_values = {
        std::string(kTap),
        std::string(kPress),
        std::string(kRelease),
      },
    };
  }

  auto FramesParam() -> CommandParam
  {
    return CommandParam {
      .name = "frames",
      .type = ParamType::kInt,
      .help = "For how many frames a tap holds",
      .default_value = ParamValue { int64_t { 1 } },
      .min_value = 1.0,
      .max_value = 100000.0,
    };
  }

  auto DistanceParam(std::string name, std::string help) -> CommandParam
  {
    return CommandParam {
      .name = std::move(name),
      .type = ParamType::kDouble,
      .help = std::move(help),
      .default_value = ParamValue { 0.0 },
      .min_value = -kMaxDistance,
      .max_value = kMaxDistance,
    };
  }

  auto PositionParam(std::string name, std::string help) -> CommandParam
  {
    return CommandParam {
      .name = std::move(name),
      .type = ParamType::kDouble,
      .help = std::move(help),
      .required = true,
      .min_value = -kMaxDistance,
      .max_value = kMaxDistance,
    };
  }

  auto KeyNames() -> std::vector<std::string>
  {
    InputSlots::Initialize();
    auto slots = std::vector<platform::InputSlot> {};
    InputSlots::GetAllInputSlots(slots);
    auto names = std::vector<std::string> {};
    for (const auto& slot : slots) {
      if (InputSlots::GetKeyForSlot(slot)) {
        names.emplace_back(slot.GetName());
      }
    }
    return names;
  }

  auto MotionOf(const CommandArgs& args) -> SubPixelMotion
  {
    return SubPixelMotion {
      .dx = static_cast<float>(args.GetDouble("dx")),
      .dy = static_cast<float>(args.GetDouble("dy")),
    };
  }

  auto MouseButtonNames() -> std::vector<std::string>
  {
    auto names = std::vector<std::string> {};
    for (const auto& entry : kMouseButtons) {
      names.emplace_back(entry.name);
    }
    return names;
  }

  auto FindMouseButton(const std::string_view name) -> MouseButton
  {
    const auto found
      = std::ranges::find(kMouseButtons, name, &NamedMouseButton::name);
    return found != kMouseButtons.end() ? found->button : MouseButton::kNone;
  }

  auto FindKey(const std::string_view name) -> std::optional<platform::Key>
  {
    const auto slot = InputSlots::FindByName(name);
    return slot ? InputSlots::GetKeyForSlot(*slot) : std::nullopt;
  }

  auto RegisterKeyCommand(commands::CommandRegistry& registry,
    const std::shared_ptr<InputPlayer>& player) -> void
  {
    static_cast<void>(registry.Register(CommandDefinition {
      .name = "input.key",
      .label = "Press Key",
      .help = "Put a key into the input of the platform, by its name in the "
              "input assets; replies when a frame has seen it",
      .params = {
        CommandParam {
          .name = "key",
          .type = ParamType::kEnum,
          .help = "The key",
          .required = true,
          .allowed_values = KeyNames(),
        },
        ActionParam(),
        FramesParam(),
      },
      .async_handler = [player](
                         CommandArgs args, CommandContext) -> co::Co<CommandResult> {
        const auto key = FindKey(args.GetString("key"));
        if (!key) {
          co_return CommandResult::Failure(
            ExecutionStatus::kInvalidArguments, "no such key");
        }
        co_await player->Push(
          [player, key = *key](const ButtonState state) -> std::shared_ptr<InputEvent> {
            return std::make_shared<platform::KeyEvent>(player->Now(),
              player->WindowId(), platform::input::KeyInfo(key), state);
          },
          args.GetString("action"), args.GetInt("frames"));
        co_return CommandResult::Success();
      },
    }));
  }

  auto RegisterMouseButtonCommand(commands::CommandRegistry& registry,
    const std::shared_ptr<InputPlayer>& player) -> void
  {
    static_cast<void>(registry.Register(CommandDefinition {
      .name = "input.mouse.button",
      .label = "Press Mouse Button",
      .help = "Put a mouse button into the input of the platform, where the "
              "mouse is; replies when a frame has seen it",
      .params = {
        CommandParam {
          .name = "button",
          .type = ParamType::kEnum,
          .help = "The button",
          .required = true,
          .allowed_values = MouseButtonNames(),
        },
        ActionParam(),
        FramesParam(),
      },
      .async_handler = [player](
                         CommandArgs args, CommandContext) -> co::Co<CommandResult> {
        const auto button = FindMouseButton(args.GetString("button"));
        co_await player->Push(
          [player, button](const ButtonState state) -> std::shared_ptr<InputEvent> {
            return std::make_shared<platform::MouseButtonEvent>(player->Now(),
              player->WindowId(), player->MousePosition().value_or(SubPixelPosition {}), button, state);
          },
          args.GetString("action"), args.GetInt("frames"));
        co_return CommandResult::Success();
      },
    }));
  }

  auto RegisterMousePositionCommands(commands::CommandRegistry& registry,
    const std::shared_ptr<InputPlayer>& player) -> void
  {
    static constexpr std::string_view kNoWindow = "there is no window";
    static_cast<void>(registry.Register(CommandDefinition {
      .name = "input.mouse.position",
      .label = "Mouse Position",
      .help = "Tell where the mouse is, from the top left corner of the window",
      .handler
      = [player](const CommandArgs&, const CommandContext&) -> CommandResult {
        const auto position = player->MousePosition();
        if (!position) {
          return CommandResult::Failure(
            ExecutionStatus::kError, std::string(kNoWindow));
        }
        return CommandResult::Success(
          fmt::format("{}, {}", position->x, position->y),
          nlohmann::json { { "x", position->x }, { "y", position->y } });
      },
    }));
    static_cast<void>(registry.Register(CommandDefinition {
      .name = "input.mouse.move_to",
      .label = "Move Mouse To",
      .help = "Move the mouse to a position in the window; replies when a frame "
              "has seen it",
      .params = {
        PositionParam("x", "From the left edge of the window, in pixels"),
        PositionParam("y", "From the top edge of the window, in pixels"),
      },
      .async_handler = [player](
                         CommandArgs args, CommandContext) -> co::Co<CommandResult> {
        const auto from = player->MousePosition();
        if (!from) {
          co_return CommandResult::Failure(
            ExecutionStatus::kError, std::string(kNoWindow));
        }
        co_await player->MoveMouse(SubPixelMotion {
          .dx = static_cast<float>(args.GetDouble("x")) - from->x,
          .dy = static_cast<float>(args.GetDouble("y")) - from->y,
        });
        co_return CommandResult::Success();
      },
    }));
    static_cast<void>(registry.Register(CommandDefinition {
      .name = "input.mouse.move_by",
      .label = "Move Mouse By",
      .help = "Move the mouse by a distance; replies when a frame has seen it",
      .params = {
        DistanceParam("dx", "To the right, in pixels"),
        DistanceParam("dy", "Down, in pixels"),
      },
      .async_handler = [player](
                         CommandArgs args, CommandContext) -> co::Co<CommandResult> {
        co_await player->MoveMouse(MotionOf(args));
        co_return CommandResult::Success();
      },
    }));
    static_cast<void>(registry.Register(CommandDefinition {
      .name = "input.mouse.wheel",
      .label = "Turn Mouse Wheel",
      .help = "Put a turn of the mouse wheel into the input of the platform, "
              "where the mouse is; replies when a frame has seen it",
      .params = {
        DistanceParam("dx", "To the right, in notches"),
        DistanceParam("dy", "Away from the user, in notches"),
      },
      .async_handler = [player](
                         CommandArgs args, CommandContext) -> co::Co<CommandResult> {
        co_await player->Send(
          std::make_shared<platform::MouseWheelEvent>(player->Now(),
            player->WindowId(), player->MousePosition().value_or(SubPixelPosition {}), MotionOf(args)));
        co_return CommandResult::Success();
      },
    }));
  }

  // The kinds of events, and what `input.event` can say of them.
  constexpr std::string_view kKeyEvent = "key";
  constexpr std::string_view kMouseButtonEvent = "mouse_button";
  constexpr std::string_view kMouseMotionEvent = "mouse_motion";
  constexpr std::string_view kMouseWheelEvent = "mouse_wheel";
  constexpr std::string_view kPressed = "pressed";
  constexpr std::string_view kReleased = "released";
  constexpr auto kEventFields = std::to_array<std::string_view>(
    { "key", "button", "state", "repeat", "dx", "dy", "x", "y" });

  using Fields = std::initializer_list<std::string_view>;

  //! What is wrong with the fields that are given for an event of this kind;
  //! none when they are right.
  auto CheckFields(const CommandArgs& args, const std::string_view kind,
    const Fields needed, const Fields optional) -> std::optional<std::string>
  {
    for (const auto field : kEventFields) {
      const auto is_needed = std::ranges::contains(needed, field);
      if (is_needed && !args.Has(field)) {
        return fmt::format("a {} event needs '{}'", kind, field);
      }
      if (!is_needed && !std::ranges::contains(optional, field)
        && args.Has(field)) {
        return fmt::format("a {} event has no '{}'", kind, field);
      }
    }
    return std::nullopt;
  }

  using MadeEvent = Result<std::shared_ptr<InputEvent>, std::string>;

  auto MakeInputEvent(const CommandArgs& args, const InputPlayer& player)
    -> MadeEvent
  {
    const auto number = [&args](const std::string_view field) -> float {
      return args.Has(field) ? static_cast<float>(args.GetDouble(field)) : 0.0F;
    };
    const auto state = [&args] -> ButtonState {
      return args.GetString("state") == kPressed ? ButtonState::kPressed
                                                 : ButtonState::kReleased;
    };
    const auto& kind = args.GetString("type");
    if (kind == kKeyEvent) {
      if (auto wrong
        = CheckFields(args, kind, { "key", "state" }, { "repeat" })) {
        return Err(std::move(*wrong));
      }
      const auto key = FindKey(args.GetString("key"));
      if (!key) {
        return Err(std::string { "no such key" });
      }
      const auto repeat = args.Has("repeat") && args.GetBool("repeat");
      return Ok(std::make_shared<platform::KeyEvent>(player.Now(),
        player.WindowId(), platform::input::KeyInfo(*key, repeat), state()));
    }

    const auto here = player.MousePosition().value_or(SubPixelPosition {});
    const auto position = SubPixelPosition {
      .x = args.Has("x") ? number("x") : here.x,
      .y = args.Has("y") ? number("y") : here.y,
    };
    if (kind == kMouseButtonEvent) {
      if (auto wrong
        = CheckFields(args, kind, { "button", "state" }, { "x", "y" })) {
        return Err(std::move(*wrong));
      }
      return Ok(std::make_shared<platform::MouseButtonEvent>(player.Now(),
        player.WindowId(), position, FindMouseButton(args.GetString("button")),
        state()));
    }

    if (auto wrong = CheckFields(args, kind, {}, { "dx", "dy", "x", "y" })) {
      return Err(std::move(*wrong));
    }
    const auto distance
      = SubPixelMotion { .dx = number("dx"), .dy = number("dy") };
    if (kind == kMouseMotionEvent) {
      return Ok(std::make_shared<platform::MouseMotionEvent>(
        player.Now(), player.WindowId(), position, distance));
    }
    return Ok(std::make_shared<platform::MouseWheelEvent>(
      player.Now(), player.WindowId(), position, distance));
  }

  auto RegisterEventCommand(commands::CommandRegistry& registry,
    const std::shared_ptr<InputPlayer>& player) -> void
  {
    const auto number = [](std::string name, std::string help) -> CommandParam {
      return CommandParam {
        .name = std::move(name),
        .type = ParamType::kDouble,
        .help = std::move(help),
        .min_value = -kMaxDistance,
        .max_value = kMaxDistance,
      };
    };
    static_cast<void>(registry.Register(CommandDefinition {
      .name = "input.event",
      .label = "Inject Input Event",
      .help = "Put one event into the queue of the input system, as it is; "
              "replies when the frame that has read it is over",
      .params = {
        CommandParam {
          .name = "type",
          .type = ParamType::kEnum,
          .help = "The kind of event",
          .required = true,
          .allowed_values = {
            std::string(kKeyEvent),
            std::string(kMouseButtonEvent),
            std::string(kMouseMotionEvent),
            std::string(kMouseWheelEvent),
          },
        },
        CommandParam {
          .name = "key",
          .type = ParamType::kEnum,
          .help = "key: which one, by its name in the input assets",
          .allowed_values = KeyNames(),
        },
        CommandParam {
          .name = "button",
          .type = ParamType::kEnum,
          .help = "mouse_button: which one",
          .allowed_values = MouseButtonNames(),
        },
        CommandParam {
          .name = "state",
          .type = ParamType::kEnum,
          .help = "key, mouse_button: what has happened to it",
          .allowed_values = { std::string(kPressed), std::string(kReleased) },
        },
        CommandParam {
          .name = "repeat",
          .type = ParamType::kBool,
          .help = "key: whether it was down already; false when not given",
        },
        number("dx", "mouse_motion: to the right, in pixels; mouse_wheel: to "
                     "the right, in notches; 0 when not given"),
        number("dy", "mouse_motion: down, in pixels; mouse_wheel: away from "
                     "the user, in notches; 0 when not given"),
        number("x", "Mouse events: where the mouse is, from the left edge of "
                    "the window; where it really is when not given"),
        number("y", "Mouse events: where the mouse is, from the top edge of "
                    "the window; where it really is when not given"),
      },
      .async_handler = [player](
                         CommandArgs args, CommandContext) -> co::Co<CommandResult> {
        auto event = MakeInputEvent(args, *player);
        if (!event) {
          co_return CommandResult::Failure(
            ExecutionStatus::kInvalidArguments, event.error());
        }
        if (!co_await player->Inject(std::move(event).value())) {
          co_return CommandResult::Failure(
            ExecutionStatus::kError, "the input system takes no more events");
        }
        co_return CommandResult::Success();
      },
    }));
  }

} // namespace

auto RegisterInputCommands(commands::CommandRegistry& registry,
  std::shared_ptr<Platform> platform,
  std::function<observer_ptr<platform::Window>()> window,
  const observer_ptr<control::CommandDispatcher> dispatcher) -> void
{
  const auto player = std::make_shared<InputPlayer>(
    std::move(platform), std::move(window), dispatcher);
  RegisterKeyCommand(registry, player);
  RegisterMouseButtonCommand(registry, player);
  RegisterMousePositionCommands(registry, player);
  RegisterEventCommand(registry, player);
}

} // namespace oxygen::host
