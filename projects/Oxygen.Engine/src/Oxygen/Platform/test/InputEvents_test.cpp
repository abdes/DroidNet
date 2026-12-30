//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <chrono>
#include <cstddef>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "../../OxCo/test/Utils/OxCoTestFixture.h"
#include <fmt/format.h>

#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Composition/TypeQueries.h>
#include <Oxygen/Config/PlatformConfig.h>
#include <Oxygen/Core/Time/Types.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/EventLoop.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/Platform/Input.h>
#include <Oxygen/Platform/InputEvent.h>
#include <Oxygen/Platform/Platform.h>
#include <Oxygen/Platform/Types.h>
#include <Oxygen/Platform/UiEvent.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::Platform;
using oxygen::PlatformConfig;

using namespace std::chrono_literals;

namespace co = oxygen::co;
using co::testing::OxCoTestFixture;

namespace {

//! The loop of a program with windows, as the host has it.
struct WindowLoop {
  Platform* platform { nullptr };
  bool is_running { false };
};

} // namespace

template <> struct oxygen::co::EventLoopTraits<WindowLoop> {
  static auto Run(WindowLoop& loop) -> void
  {
    loop.is_running = true;
    while (loop.is_running) {
      loop.platform->Async().PollOne();
      loop.platform->Events().PollAll();
    }
  }
  static auto Stop(WindowLoop& loop) -> void { loop.is_running = false; }
  static auto IsRunning(const WindowLoop& loop) -> bool
  {
    return loop.is_running;
  }
  static auto EventLoopId(WindowLoop& loop) -> EventLoopID
  {
    return EventLoopID(&loop);
  }
};

class InputEventsTest : public OxCoTestFixture {
protected:
  PlatformConfig config_ { .headless = true };
};

// NOLINTNEXTLINE
NOLINT_TEST_F(InputEventsTest, HeadlessModeExposesWriterAndAllowsInjectedEvents)
{
  using oxygen::SubPixelMotion;
  using oxygen::SubPixelPosition;
  using oxygen::platform::MouseMotionEvent;
  using oxygen::time::PhysicalTime;

  Platform platform(config_);
  auto& input_events = platform.Input();

  co::Run(*el_, [&]() -> co::Co<> {
    auto reader = input_events.ForRead();
    auto& writer = input_events.ForWrite();

    constexpr auto motion_x = 10.0F;
    constexpr auto motion_y = 20.0F;
    auto event = std::make_shared<MouseMotionEvent>(PhysicalTime {}, 0,
      SubPixelPosition { .x = 0.0F, .y = 0.0F },
      SubPixelMotion { .dx = motion_x, .dy = motion_y });

    co_await writer.Send(event);

    auto received = co_await reader.Receive();
    EXPECT_NE(received, nullptr);
    EXPECT_TRUE(oxygen::Is<MouseMotionEvent>(*received));

    auto mouse_event = oxygen::As<MouseMotionEvent>(received);
    EXPECT_EQ(mouse_event->GetMotion().dx, motion_x);
    EXPECT_EQ(mouse_event->GetMotion().dy, motion_y);
  });
}

// NOLINTNEXTLINE
NOLINT_TEST_F(InputEventsTest, PlatformComposesCorrectlyInHeadlessMode)
{
  using oxygen::platform::EventPump;
  using oxygen::platform::InputEvents;

  Platform platform(config_);
  EXPECT_TRUE(platform.HasComponent<InputEvents>());
  EXPECT_TRUE(platform.HasComponent<EventPump>());
}

// NOLINTNEXTLINE
NOLINT_TEST_F(InputEventsTest, PlatformShutdownClosesInputEndpoints)
{
  using oxygen::SubPixelMotion;
  using oxygen::SubPixelPosition;
  using oxygen::platform::InputEvents;
  using oxygen::platform::MouseMotionEvent;
  using oxygen::time::PhysicalTime;

  // Create platform and attach a reader/writer
  Platform platform(config_);
  auto& input_events = platform.Input();

  co::Run(*el_, [&]() -> co::Co<> {
    // Reader will be blocked waiting for events
    auto reader = input_events.ForRead();
    auto& writer = input_events.ForWrite();

    // Start a coroutine waiting on Receive(); it should be woken with nullptr
    bool reader_unblocked = false;
    OXCO_WITH_NURSERY(n)
    {
      n.Start([&]() -> co::Co<> {
        if (const auto received = co_await reader.Receive();
          received == nullptr) {
          reader_unblocked = true;
        }
        co_return;
      });

      // Close the input endpoints to simulate platform shutdown: the input
      // writer should be closed and any blocked readers unblocked.
      // Close the writer explicitly then destroy the platform scope.
      writer.Close();

      // Give the event loop a moment to process the wake-ups
      constexpr auto sleep_duration = 5ms;
      co_await el_->Sleep(sleep_duration);

      EXPECT_TRUE(reader_unblocked);
      co_return oxygen::co::kJoin;
    };
  });
}

//! What reaches the input of the engine, in short, when these events happen in
//! a window.
auto Deliver(Platform& platform,
  const std::vector<std::shared_ptr<oxygen::platform::InputEvent>>& events)
  -> std::vector<std::string>
{
  using oxygen::Is;
  auto reader = platform.Input().ForRead();
  auto seen = std::vector<std::string> {};
  co::Run(platform.Async().IoContext(), [&]() -> co::Co<> {
    OXCO_WITH_NURSERY(n)
    {
      co_await n.Start(&Platform::ActivateAsync, &platform);
      platform.Run();
      for (const auto& event : events) {
        platform.Events().Post(*event);
      }
      while (platform.Events().PollOne()) {
        co_await platform.Async().SleepFor(1ms);
      }
      while (const auto event = reader.TryReceive()) {
        if (Is<oxygen::platform::MouseOverUiEvent>(*event)) {
          const auto position
            = static_cast<const oxygen::platform::MouseOverUiEvent&>(*event)
                .GetPosition();
          seen.push_back(fmt::format("over UI {} {}", position.x, position.y));
        } else if (Is<oxygen::platform::MouseLeaveEvent>(*event)) {
          seen.emplace_back("left");
        } else if (Is<oxygen::platform::MouseMotionEvent>(*event)) {
          seen.emplace_back("moved");
        } else if (Is<oxygen::platform::MouseButtonEvent>(*event)) {
          seen.emplace_back("clicked");
        }
      }
      co_return co::kCancel;
    };
  });
  return seen;
}

auto MouseMovesTo(const float x, const float y)
  -> std::shared_ptr<oxygen::platform::InputEvent>
{
  return std::make_shared<oxygen::platform::MouseMotionEvent>(
    oxygen::time::PhysicalTime {}, oxygen::platform::kInvalidWindowId,
    oxygen::SubPixelPosition { .x = x, .y = y },
    oxygen::SubPixelMotion { .dx = 1.0F, .dy = 0.0F });
}

auto MouseClicksAt(const float x, const float y)
  -> std::shared_ptr<oxygen::platform::InputEvent>
{
  return std::make_shared<oxygen::platform::MouseButtonEvent>(
    oxygen::time::PhysicalTime {}, oxygen::platform::kInvalidWindowId,
    oxygen::SubPixelPosition { .x = x, .y = y },
    oxygen::platform::MouseButton::kLeft,
    oxygen::platform::ButtonState::kPressed);
}

//! How many events have reached the input after each turn of the loop, when
//! `count` of them happen at once.
auto CountInEachTurn(Platform& platform, const std::size_t count,
  const std::size_t turns) -> std::vector<std::size_t>
{
  auto reader = platform.Input().ForRead();
  auto arrived = std::vector<std::size_t> {};
  auto loop = WindowLoop { .platform = &platform };
  co::Run(loop, [&]() -> co::Co<> {
    OXCO_WITH_NURSERY(n)
    {
      co_await n.Start(&Platform::ActivateAsync, &platform);
      platform.Run();
      // From here on, this runs in a turn of the loop, as a frame does.
      co_await platform.Async().NextTurn();
      for (std::size_t i = 0U; i < count; ++i) {
        platform.Events().Post(*MouseMovesTo(static_cast<float>(i), 0.0F));
      }
      for (std::size_t turn = 0U; turn < turns; ++turn) {
        co_await platform.Async().NextTurn();
        auto in_this_turn = std::size_t { 0U };
        while (reader.TryReceive() != nullptr) {
          ++in_this_turn;
        }
        arrived.push_back(in_this_turn);
      }
      co_return co::kCancel;
    };
  });
  return arrived;
}

//! A frame waits for one turn only, and has all that has happened before it.
NOLINT_TEST_F(InputEventsTest, OneTurnBringsAllEvents)
{
  Platform platform(config_);

  EXPECT_EQ(
    CountInEachTurn(platform, 20U, 2U), (std::vector<std::size_t> { 20U, 0U }));
}

//! A click on a button of a panel is for the button. The game only learns
//! where the mouse is.
NOLINT_TEST_F(InputEventsTest, WhatAUiLayerTakesOnlySaysWhereTheMouseIs)
{
  Platform platform(config_);
  auto clicks_on_the_panel = 0;
  platform.RegisterUiEventFilter(
    [&](const oxygen::platform::UiEvent& event) -> bool {
      if (const auto* const click
        = std::get_if<oxygen::platform::UiMouseButtonEvent>(&event)) {
        const auto is_on_panel = click->position.x < 100.0F;
        clicks_on_the_panel += is_on_panel ? 1 : 0;
        return is_on_panel;
      }
      const auto* const motion
        = std::get_if<oxygen::platform::UiMouseMotionEvent>(&event);
      return motion != nullptr && motion->position.x < 100.0F;
    });

  const auto seen = Deliver(platform,
    {
      MouseMovesTo(30.0F, 40.0F),
      MouseClicksAt(30.0F, 40.0F),
      MouseMovesTo(200.0F, 40.0F),
      MouseClicksAt(200.0F, 40.0F),
    });

  EXPECT_EQ(seen,
    (std::vector<std::string> {
      "over UI 30 40", "over UI 30 40", "moved", "clicked" }));
  EXPECT_EQ(clicks_on_the_panel, 1);
}

//! The windows and the input both need to know it, whoever comes first.
NOLINT_TEST_F(InputEventsTest, TheInputLearnsThatTheMouseHasLeft)
{
  Platform platform(config_);

  const auto seen = Deliver(platform,
    {
      MouseMovesTo(30.0F, 40.0F),
      std::make_shared<oxygen::platform::MouseLeaveEvent>(
        oxygen::time::PhysicalTime {}, oxygen::platform::kInvalidWindowId),
    });

  EXPECT_EQ(seen, (std::vector<std::string> { "moved", "left" }));
}

// NOLINTNEXTLINE
NOLINT_TEST_F(InputEventsTest, BoundedQueueBackpressureBehavior)
{
  using oxygen::SubPixelMotion;
  using oxygen::SubPixelPosition;
  using oxygen::platform::InputEvents;
  using oxygen::platform::MouseMotionEvent;
  using oxygen::time::PhysicalTime;

  Platform platform(config_);
  auto& input_events = platform.Input();

  ::co::Run(*el_, [&]() -> co::Co<> {
    auto reader = input_events.ForRead();
    auto& writer = input_events.ForWrite();
    // Fill up the channel to its capacity using non-blocking TrySend to avoid
    // deadlocking the test harness. Verify the writer reports full afterward.
    for (size_t i = 0; i < InputEvents::kMaxBufferedEvents; ++i) {
      auto sent = writer.TrySend(std::make_shared<MouseMotionEvent>(
        PhysicalTime {}, 0, SubPixelPosition { .x = 0.0F, .y = 0.0F },
        SubPixelMotion { .dx = static_cast<float>(i), .dy = 0.0F }));
      EXPECT_TRUE(sent);
    }

    // Channel should now be full; TrySend should fail for an extra message.
    EXPECT_TRUE(writer.Full());
    EXPECT_FALSE(writer.TrySend(std::make_shared<MouseMotionEvent>(
      PhysicalTime {}, 0, SubPixelPosition { .x = 0.0F, .y = 0.0F },
      SubPixelMotion { .dx = 999.0F, .dy = 0.0F })));

    // Consume a single event to free space; subsequent TrySend should succeed.
    const auto consumed = co_await reader.Receive();
    EXPECT_NE(consumed, nullptr);

    EXPECT_TRUE(writer.TrySend(std::make_shared<MouseMotionEvent>(
      PhysicalTime {}, 0, SubPixelPosition { .x = 0.0F, .y = 0.0F },
      SubPixelMotion { .dx = 999.0F, .dy = 0.0F })));
  });
}
