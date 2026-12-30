//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include <asio/steady_timer.hpp>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Composition/TypeQueries.h>
#include <Oxygen/Config/PlatformConfig.h>
#include <Oxygen/Control/CommandDispatcher.h>
#include <Oxygen/Control/test/TestEngine.h>
#include <Oxygen/Core/Time/Types.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Host/Internal/InputCommands.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/asio.h>
#include <Oxygen/Platform/Input.h>
#include <Oxygen/Platform/InputEvent.h>
#include <Oxygen/Platform/Platform.h>
#include <Oxygen/Platform/Types.h>
#include <Oxygen/Platform/UiEvent.h>
#include <Oxygen/Platform/Window.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TestPathFinder.h>

namespace {

using namespace std::chrono_literals;
using nlohmann::json;
using oxygen::observer_ptr;
using oxygen::Platform;
using oxygen::PlatformConfig;
using oxygen::co::Co;
using oxygen::commands::CommandResult;
using oxygen::commands::ExecutionStatus;
using oxygen::control::CommandDispatcher;
using oxygen::platform::ButtonState;
using oxygen::platform::Key;
using oxygen::platform::KeyEvent;
using oxygen::platform::MouseMotionEvent;
using oxygen::platform::UiEvent;
using oxygen::platform::UiKeyEvent;
using oxygen::platform::UiTextInputEvent;

//! A key event and the frame whose input phase read it.
struct SeenKey {
  std::uint64_t frame;
  Key key;
  ButtonState state;

  auto operator==(const SeenKey&) const -> bool = default;
};

//! Runs input commands over frames that only start and read the input.
class InputCommandsTest : public testing::Test {
protected:
  InputCommandsTest()
  {
    oxygen::host::RegisterInputCommands(
      engine_.GetCommands(), platform_,
      [] -> observer_ptr<oxygen::platform::Window> { return nullptr; },
      observer_ptr { &dispatcher_ });
  }

  //! Runs the command for `frames` frames, cancelling it at the start of
  //! `cancel_at` when given.
  auto Play(const std::string& command, const json& arguments,
    const std::uint64_t frames,
    const std::optional<std::uint64_t> cancel_at = std::nullopt) -> void
  {
    auto invocation = engine_.GetCommands().BindJson(command, arguments);
    ASSERT_TRUE(invocation.has_value()) << invocation.error().error;
    auto& io = platform_->Async().IoContext();
    oxygen::co::Run(io, [&] -> Co<> {
      OXCO_WITH_NURSERY(n)
      {
        co_await n.Start(&Platform::ActivateAsync, platform_.get());
        platform_->Run();
        co_await n.Start(&CommandDispatcher::ActivateAsync, &dispatcher_);
        n.Start(
          [&] -> Co<> { result_ = co_await dispatcher_.Run(*invocation, {}); });
        // The command is queued before the first frame starts.
        co_await LoopTurn();
        for (std::uint64_t frame = 1U; frame <= frames; ++frame) {
          if (crowded_frame_ == frame) {
            CrowdInput();
          }
          if (cancel_at == frame) {
            dispatcher_.Cancel(oxygen::commands::JobId { 1U });
          }
          dispatcher_.OnFrameStart(
            oxygen::frame::SequenceNumber { frame }, true);
          // The commands advance before the input is read, as they do between
          // the phases of a frame.
          co_await LoopTurn();
          ReadInput(frame);
          if (result_ && !finished_) {
            finished_ = frame;
          }
        }
        co_return oxygen::co::kCancel;
      };
    });
  }

  //! How the command ended; none while it runs.
  [[nodiscard]] auto Outcome() const -> std::optional<ExecutionStatus>
  {
    return result_.transform(
      [](const CommandResult& result) -> ExecutionStatus {
        return result.status;
      });
  }

  //! Lets everything that is ready to run do so.
  auto LoopTurn() -> Co<>
  {
    auto timer = asio::steady_timer(platform_->Async().IoContext(), 1ms);
    co_await timer.async_wait(oxygen::co::asio_awaitable);
  }

  //! Moves the mouse many times, as a fast one does in a long frame.
  auto CrowdInput() -> void
  {
    constexpr auto kManyEvents = 100;
    auto& writer = platform_->Input().ForWrite();
    for (auto i = 0; i < kManyEvents; ++i) {
      ASSERT_TRUE(writer.TrySend(std::make_shared<MouseMotionEvent>(
        oxygen::time::PhysicalTime {}, oxygen::platform::kInvalidWindowId,
        oxygen::SubPixelPosition {}, oxygen::SubPixelMotion {})));
    }
  }

  auto ReadInput(const std::uint64_t frame) -> void
  {
    while (const auto event = reader_.TryReceive()) {
      if (const auto key = oxygen::As<KeyEvent>(event)) {
        keys_.push_back({
          .frame = frame,
          .key = key->GetKeyCode(),
          .state = key->GetKeyState(),
        });
      } else if (const auto motion = oxygen::As<MouseMotionEvent>(event)) {
        motions_.push_back(motion->GetMotion());
      }
    }
  }

  std::shared_ptr<Platform> platform_
    = std::make_shared<Platform>(PlatformConfig { .headless = true });
  oxygen::control::testing::TestEngine engine_ {
    oxygen::testing::MakeTestPathFinder(),
  };
  CommandDispatcher dispatcher_ {
    observer_ptr<oxygen::IAsyncEngine> { &engine_ }, {}
  };
  decltype(platform_->Input().ForRead()) reader_ = platform_->Input().ForRead();
  //! The frame that starts with many other input events.
  std::optional<std::uint64_t> crowded_frame_;
  std::vector<SeenKey> keys_;
  std::vector<oxygen::SubPixelMotion> motions_;
  std::optional<CommandResult> result_;
  std::optional<std::uint64_t> finished_;
};

//! A tap of three frames is down in frames 1 to 3, and up in frame 4.
NOLINT_TEST_F(InputCommandsTest, TapHoldsTheKeyForItsFrames)
{
  Play("input.key", { { "key", "Space" }, { "frames", 3 } }, 8U);

  EXPECT_EQ(keys_,
    (std::vector<SeenKey> {
      { 1U, Key::kSpace, ButtonState::kPressed },
      { 4U, Key::kSpace, ButtonState::kReleased },
    }));
  EXPECT_EQ(Outcome(), ExecutionStatus::kOk);
  // The reply comes after the frame that saw the release.
  EXPECT_GT(finished_.value_or(0U), 4U);
}

//! A press stays down until somebody releases the key.
NOLINT_TEST_F(InputCommandsTest, PressLeavesTheKeyDown)
{
  Play("input.key", { { "key", "W" }, { "action", "press" } }, 4U);

  EXPECT_EQ(
    keys_, (std::vector<SeenKey> { { 1U, Key::kW, ButtonState::kPressed } }));
}

//! Calling off a long tap releases the key.
NOLINT_TEST_F(InputCommandsTest, CancelledTapReleasesTheKey)
{
  Play("input.key", { { "key", "W" }, { "frames", 100 } }, 6U, 3U);

  ASSERT_EQ(keys_.size(), 2U);
  EXPECT_EQ(keys_.back().state, ButtonState::kReleased);
  EXPECT_EQ(Outcome(), ExecutionStatus::kCancelled);
}

//! The key comes up although much else happens in the frame in which the tap
//! ends.
NOLINT_TEST_F(InputCommandsTest, TapReleasesTheKeyInACrowdedFrame)
{
  crowded_frame_ = 4U;

  Play("input.key", { { "key", "W" }, { "frames", 3 } }, 8U);

  ASSERT_EQ(keys_.size(), 2U);
  EXPECT_EQ(keys_.back().state, ButtonState::kReleased);
  EXPECT_EQ(Outcome(), ExecutionStatus::kOk);
}

//! The same for a tap that is called off.
NOLINT_TEST_F(InputCommandsTest, CancelledTapReleasesTheKeyInACrowdedFrame)
{
  crowded_frame_ = 3U;

  Play("input.key", { { "key", "W" }, { "frames", 100 } }, 6U, 3U);

  ASSERT_EQ(keys_.size(), 2U);
  EXPECT_EQ(keys_.back().state, ButtonState::kReleased);
}

//! A command that finds no room for its event waits, and then goes on.
NOLINT_TEST_F(InputCommandsTest, MouseMoveWaitsForRoom)
{
  crowded_frame_ = 1U;

  Play("input.mouse.move_by", { { "dx", 12.0 } }, 6U);

  EXPECT_FLOAT_EQ(motions_.back().dx, 12.0F);
  EXPECT_TRUE(result_.has_value());
}

//! A distance that no mouse travels is refused: as a number of the game it
//! would be infinite.
NOLINT_TEST_F(InputCommandsTest, EndlessDistancesAreRefused)
{
  for (const auto* const command :
    { "input.mouse.move_by", "input.mouse.wheel" }) {
    for (const auto distance : { 1.0e300, -1.0e300 }) {
      const auto invocation
        = engine_.GetCommands().BindJson(command, { { "dy", distance } });

      ASSERT_FALSE(invocation.has_value()) << command << ' ' << distance;
      EXPECT_EQ(invocation.error().status, ExecutionStatus::kInvalidArguments);
    }
  }
}

//! A key enters the input of the platform, with the character that it types.
NOLINT_TEST_F(InputCommandsTest, AKeyEntersTheInputOfThePlatform)
{
  auto keys = std::vector<Key> {};
  auto typed = std::string {};
  platform_->RegisterUiEventFilter([&](const UiEvent& event) -> bool {
    if (const auto* const key = std::get_if<UiKeyEvent>(&event)) {
      keys.push_back(key->key);
    } else if (const auto* const text = std::get_if<UiTextInputEvent>(&event)) {
      typed += text->text;
    }
    return false;
  });

  Play("input.key", { { "key", "W" } }, 6U);

  EXPECT_EQ(keys, (std::vector<Key> { Key::kW, Key::kW }));
  EXPECT_EQ(typed, "w");
}

//! The mouse moves by the distance asked for.
NOLINT_TEST_F(InputCommandsTest, MouseMovesByTheDistance)
{
  Play("input.mouse.move_by", { { "dx", 12.0 }, { "dy", -3.0 } }, 4U);

  ASSERT_EQ(motions_.size(), 1U);
  EXPECT_FLOAT_EQ(motions_.front().dx, 12.0F);
  EXPECT_FLOAT_EQ(motions_.front().dy, -3.0F);
}

//! An event is in the queue of the input system as it is: in the frame that
//! runs, and without a way through the platform.
NOLINT_TEST_F(InputCommandsTest, AnEventGoesStraightToTheInputSystem)
{
  auto platform_events = 0;
  platform_->RegisterUiEventFilter([&](const UiEvent&) -> bool {
    ++platform_events;
    return true;
  });

  Play("input.event",
    { { "type", "key" }, { "key", "W" }, { "state", "pressed" } }, 4U);

  EXPECT_EQ(
    keys_, (std::vector<SeenKey> { { 1U, Key::kW, ButtonState::kPressed } }));
  EXPECT_EQ(platform_events, 0);
  EXPECT_EQ(finished_, 2U);
}

//! The same for the mouse. What is not said is zero.
NOLINT_TEST_F(InputCommandsTest, AMouseEventHasTheDistanceThatIsGiven)
{
  Play("input.event", { { "type", "mouse_motion" }, { "dx", 12.5 } }, 4U);

  ASSERT_EQ(motions_.size(), 1U);
  EXPECT_FLOAT_EQ(motions_.front().dx, 12.5F);
  EXPECT_FLOAT_EQ(motions_.front().dy, 0.0F);
}

//! An event waits until the queue has room for it.
NOLINT_TEST_F(InputCommandsTest, AnEventWaitsForRoom)
{
  crowded_frame_ = 1U;

  Play("input.event",
    { { "type", "key" }, { "key", "W" }, { "state", "pressed" } }, 6U);

  EXPECT_EQ(keys_.size(), 1U);
  EXPECT_EQ(Outcome(), ExecutionStatus::kOk);
}

//! An event that lacks something is refused, and nothing is guessed.
NOLINT_TEST_F(InputCommandsTest, AnIncompleteEventIsRefused)
{
  Play("input.event", { { "type", "key" }, { "key", "W" } }, 4U);

  EXPECT_EQ(Outcome(), ExecutionStatus::kInvalidArguments);
  EXPECT_TRUE(keys_.empty());
}

//! So is one with something that its kind does not have.
NOLINT_TEST_F(InputCommandsTest, AnEventWithAFieldOfAnotherKindIsRefused)
{
  Play("input.event", { { "type", "mouse_wheel" }, { "key", "W" } }, 4U);

  EXPECT_EQ(Outcome(), ExecutionStatus::kInvalidArguments);
}

//! A position is one in the window.
NOLINT_TEST_F(InputCommandsTest, PositionsNeedAWindow)
{
  Play("input.mouse.move_to", { { "x", 10.0 }, { "y", 20.0 } }, 4U);

  EXPECT_EQ(Outcome(), ExecutionStatus::kError);
  EXPECT_TRUE(motions_.empty());
}

//! A key that no input asset could name is refused before anything runs.
NOLINT_TEST_F(InputCommandsTest, UnknownKeyIsRefused)
{
  const auto invocation
    = engine_.GetCommands().BindJson("input.key", { { "key", "Banana" } });

  ASSERT_FALSE(invocation.has_value());
  EXPECT_EQ(invocation.error().status, ExecutionStatus::kInvalidArguments);
}

} // namespace
