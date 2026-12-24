//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Control/CommandDispatcher.h>
#include <Oxygen/Core/Time/Types.h>
#include <Oxygen/Host/InputCommands.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Platform/Input.h>
#include <Oxygen/Platform/InputEvent.h>
#include <Oxygen/Platform/Platform.h>
#include <Oxygen/Platform/Types.h>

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

  //! Writes input events and waits for the frames that see them; outlives the
  //! module that registered the commands.
  class InputPlayer final {
  public:
    InputPlayer(std::shared_ptr<Platform> platform,
      const observer_ptr<control::CommandDispatcher> dispatcher)
      : platform_(std::move(platform))
      , dispatcher_(dispatcher)
    {
    }

    [[nodiscard]] auto Now() const -> time::PhysicalTime
    {
      return platform_->GetPhysicalClock().Now();
    }

    //! Sends an event that the input phase of this frame sees, and waits until
    //! the frame is over.
    auto Send(std::shared_ptr<InputEvent> event) -> co::Co<>
    {
      co_await Write(std::move(event));
      co_await dispatcher_->NextFrame();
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
            co_await Write(make_event(ButtonState::kReleased));
          }));
        co_await dispatcher_->NextFrame();
        co_return;
      }
      co_await Send(make_event(
        action == kPress ? ButtonState::kPressed : ButtonState::kReleased));
    }

  private:
    //! Hands an event to the platform, as soon as there is room for it.
    auto Write(std::shared_ptr<InputEvent> event) -> co::Co<>
    {
      if (!co_await platform_->Input().ForWrite().Send(std::move(event))) {
        LOG_F(WARNING, "an input event is lost: the platform takes no more");
      }
    }

    // NOLINTNEXTLINE(*-avoid-reference-coroutine-parameters)
    auto Hold(const MakeEvent& make_event, const int64_t frames) -> co::Co<>
    {
      co_await Write(make_event(ButtonState::kPressed));
      for (int64_t frame = 0; frame < frames; ++frame) {
        co_await dispatcher_->NextFrame();
      }
    }

    std::shared_ptr<Platform> platform_;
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

  auto RegisterKeyCommand(commands::CommandRegistry& registry,
    const std::shared_ptr<InputPlayer>& player) -> void
  {
    static_cast<void>(registry.Register(CommandDefinition {
      .name = std::string(kInputKeyCommand),
      .label = "Press Key",
      .help = "Press a key of the game, by its name in the input assets; "
              "replies when the game has seen it",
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
        const auto slot = InputSlots::FindByName(args.GetString("key"));
        const auto key = slot ? InputSlots::GetKeyForSlot(*slot) : std::nullopt;
        if (!key) {
          co_return CommandResult::Failure(
            ExecutionStatus::kInvalidArguments, "no such key");
        }
        co_await player->Push(
          [player, key = *key](const ButtonState state) -> std::shared_ptr<InputEvent> {
            return std::make_shared<platform::KeyEvent>(player->Now(),
              platform::kInvalidWindowId, platform::input::KeyInfo(key), state);
          },
          args.GetString("action"), args.GetInt("frames"));
        co_return CommandResult::Success();
      },
    }));
  }

  auto RegisterMouseButtonCommand(commands::CommandRegistry& registry,
    const std::shared_ptr<InputPlayer>& player) -> void
  {
    auto names = std::vector<std::string> {};
    for (const auto& entry : kMouseButtons) {
      names.emplace_back(entry.name);
    }
    static_cast<void>(registry.Register(CommandDefinition {
      .name = std::string(kInputMouseButtonCommand),
      .label = "Press Mouse Button",
      .help = "Press a mouse button in the game; replies when the game has "
              "seen it",
      .params = {
        CommandParam {
          .name = "button",
          .type = ParamType::kEnum,
          .help = "The button",
          .required = true,
          .allowed_values = std::move(names),
        },
        ActionParam(),
        FramesParam(),
      },
      .async_handler = [player](
                         CommandArgs args, CommandContext) -> co::Co<CommandResult> {
        auto button = MouseButton::kNone;
        for (const auto& entry : kMouseButtons) {
          if (entry.name == args.GetString("button")) {
            button = entry.button;
          }
        }
        co_await player->Push(
          [player, button](const ButtonState state) -> std::shared_ptr<InputEvent> {
            return std::make_shared<platform::MouseButtonEvent>(
              player->Now(), platform::kInvalidWindowId, SubPixelPosition {},
              button, state);
          },
          args.GetString("action"), args.GetInt("frames"));
        co_return CommandResult::Success();
      },
    }));
  }

  auto RegisterMouseMotionCommands(commands::CommandRegistry& registry,
    const std::shared_ptr<InputPlayer>& player) -> void
  {
    static_cast<void>(registry.Register(CommandDefinition {
      .name = std::string(kInputMouseMoveCommand),
      .label = "Move Mouse",
      .help = "Move the mouse in the game by a distance; replies when the game "
              "has seen it",
      .params = {
        DistanceParam("dx", "To the right, in pixels"),
        DistanceParam("dy", "Down, in pixels"),
      },
      .async_handler = [player](
                         CommandArgs args, CommandContext) -> co::Co<CommandResult> {
        co_await player->Send(std::make_shared<platform::MouseMotionEvent>(
          player->Now(), platform::kInvalidWindowId, SubPixelPosition {},
          MotionOf(args)));
        co_return CommandResult::Success();
      },
    }));
    static_cast<void>(registry.Register(CommandDefinition {
      .name = std::string(kInputMouseWheelCommand),
      .label = "Turn Mouse Wheel",
      .help = "Turn the mouse wheel in the game; replies when the game has "
              "seen it",
      .params = {
        DistanceParam("dx", "To the right, in notches"),
        DistanceParam("dy", "Away from the user, in notches"),
      },
      .async_handler = [player](
                         CommandArgs args, CommandContext) -> co::Co<CommandResult> {
        co_await player->Send(std::make_shared<platform::MouseWheelEvent>(
          player->Now(), platform::kInvalidWindowId, SubPixelPosition {},
          MotionOf(args)));
        co_return CommandResult::Success();
      },
    }));
  }

} // namespace

auto RegisterInputCommands(commands::CommandRegistry& registry,
  std::shared_ptr<Platform> platform,
  const observer_ptr<control::CommandDispatcher> dispatcher) -> void
{
  const auto player
    = std::make_shared<InputPlayer>(std::move(platform), dispatcher);
  RegisterKeyCommand(registry, player);
  RegisterMouseButtonCommand(registry, player);
  RegisterMouseMotionCommands(registry, player);
}

} // namespace oxygen::host
