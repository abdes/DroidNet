//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

// What a game is told about each kind of trigger, read from the snapshot as
// scripts and other modules read it.

#include <chrono>
#include <functional>
#include <memory>
#include <ostream>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include <Oxygen/Input/Action.h>
#include <Oxygen/Input/ActionState.h>
#include <Oxygen/Input/ActionTriggers.h>
#include <Oxygen/Input/ActionValue.h>
#include <Oxygen/Input/InputActionMapping.h>
#include <Oxygen/Input/InputMappingContext.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/Input/test/Scenarios/ScenarioTest.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/Platform/Input.h>
#include <Oxygen/Platform/InputEvent.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::input::Action;
using oxygen::input::ActionState;
using oxygen::input::ActionTrigger;
using oxygen::input::ActionTriggerChain;
using oxygen::input::ActionTriggerChord;
using oxygen::input::ActionTriggerCombo;
using oxygen::input::ActionTriggerDown;
using oxygen::input::ActionTriggerHold;
using oxygen::input::ActionTriggerHoldAndRelease;
using oxygen::input::ActionTriggerPressed;
using oxygen::input::ActionTriggerPulse;
using oxygen::input::ActionTriggerReleased;
using oxygen::input::ActionTriggerTap;
using oxygen::input::ActionValueType;
using oxygen::input::testing::ScenarioTest;
using oxygen::platform::ButtonState;
using oxygen::platform::InputSlots;
using oxygen::platform::Key;
using std::chrono::milliseconds;
using ::testing::ElementsAre;
using ::testing::IsEmpty;

namespace {

constexpr milliseconds kTick { 50 };

class TriggerScenario : public ScenarioTest {
protected:
  auto Press(const Key key) -> void
  {
    SendKeyEvent(key, ButtonState::kPressed);
  }
  auto LetGo(const Key key) -> void
  {
    SendKeyEvent(key, ButtonState::kReleased);
  }

  //! Lets frames pass, and writes down what the snapshots tell of an action.
  auto Watch(const Action& action, const int frames) -> oxygen::co::Co<>
  {
    for (int frame = 0; frame < frames; ++frame) {
      co_await Frame(kTick);
      const auto& key = action.GetAssetKey();
      const auto snapshot = System().GetCurrentSnapshot();
      auto told = std::string {};
      const auto tell = [&told](const bool happened, const char* what) -> void {
        if (happened) {
          told += told.empty() ? "" : "+";
          told += what;
        }
      };
      tell(snapshot->DidActionStart(key), "started");
      tell(snapshot->DidActionTrigger(key), "triggered");
      tell(snapshot->DidActionComplete(key), "completed");
      tell(snapshot->DidActionCancel(key), "canceled");
      if (!told.empty() && (told_.empty() || told_.back() != told)) {
        told_.push_back(std::move(told));
      }
    }
  }

  //! What has been told so far, frame by frame. Frames with nothing to tell
  //! are left out, and so are those that tell the same as the one before.
  [[nodiscard]] auto Told() const -> const std::vector<std::string>&
  {
    return told_;
  }
  auto Forget() -> void { told_.clear(); }

  //! Shift, as the action that a chord or a chain waits for.
  auto MakeShift() -> std::shared_ptr<Action>
  {
    auto shift = MakeAction("Shift", ActionValueType::kBool);
    Map(*MakeContext("modifiers", kOverlayPriority), shift,
      InputSlots::LeftShift, Explicit<ActionTriggerDown>());
    return shift;
  }

private:
  std::vector<std::string> told_;
};

//=== Each kind of trigger ===-----------------------------------------------//

struct TriggerStory {
  std::string_view name;
  std::function<std::shared_ptr<ActionTrigger>()> make;
  int frames_held { 0 };
  std::vector<std::string> told;
};

auto operator<<(std::ostream& out, const TriggerStory& story) -> std::ostream&
{
  return out << story.name;
}

template <typename T> auto Make() -> std::shared_ptr<ActionTrigger>
{
  return std::make_shared<T>();
}

constexpr float kHalfWay = 0.2F;
constexpr int kShort = 2; //!< Frames; 0.1 s.
constexpr int kLong = 8; //!< Frames; 0.4 s.

auto MakeHold() -> std::shared_ptr<ActionTrigger>
{
  auto trigger = std::make_shared<ActionTriggerHold>();
  trigger->SetHoldDurationThreshold(kHalfWay);
  return trigger;
}

auto MakeHoldAndRelease() -> std::shared_ptr<ActionTrigger>
{
  auto trigger = std::make_shared<ActionTriggerHoldAndRelease>();
  trigger->SetHoldDurationThreshold(kHalfWay);
  return trigger;
}

auto MakeTap() -> std::shared_ptr<ActionTrigger>
{
  auto trigger = std::make_shared<ActionTriggerTap>();
  trigger->SetTapTimeThreshold(kHalfWay);
  return trigger;
}

auto MakePulse() -> std::shared_ptr<ActionTrigger>
{
  auto trigger = std::make_shared<ActionTriggerPulse>();
  trigger->SetInterval(kHalfWay);
  return trigger;
}

auto TriggerStories() -> std::vector<TriggerStory>
{
  const auto fires_and_ends
    = std::vector<std::string> { "started", "triggered", "completed" };
  const auto gives_up = std::vector<std::string> { "started", "canceled" };
  return {
    {
      .name = "Pressed",
      .make = Make<ActionTriggerPressed>,
      .frames_held = kLong,
      .told = { "started+triggered", "completed" },
    },
    {
      .name = "Released",
      .make = Make<ActionTriggerReleased>,
      .frames_held = kLong,
      .told = fires_and_ends,
    },
    {
      .name = "Down",
      .make = Make<ActionTriggerDown>,
      .frames_held = kLong,
      .told = { "started+triggered", "triggered", "triggered+completed" },
    },
    {
      .name = "HoldLongEnough",
      .make = MakeHold,
      .frames_held = kLong,
      .told = fires_and_ends,
    },
    {
      .name = "HoldTooShort",
      .make = MakeHold,
      .frames_held = kShort,
      .told = gives_up,
    },
    {
      .name = "HoldAndReleaseLongEnough",
      .make = MakeHoldAndRelease,
      .frames_held = kLong,
      .told = fires_and_ends,
    },
    {
      .name = "HoldAndReleaseTooShort",
      .make = MakeHoldAndRelease,
      .frames_held = kShort,
      .told = gives_up,
    },
    {
      .name = "Pulse",
      .make = MakePulse,
      .frames_held = kLong - 1,
      .told = fires_and_ends,
    },
    {
      .name = "PulseTooShort",
      .make = MakePulse,
      .frames_held = kShort,
      .told = gives_up,
    },
    {
      .name = "Tap",
      .make = MakeTap,
      .frames_held = kShort,
      .told = fires_and_ends,
    },
    {
      .name = "TapTooLong",
      .make = MakeTap,
      .frames_held = kLong,
      .told = gives_up,
    },
  };
}

class TriggerTells
  : public TriggerScenario,
    public ::testing::WithParamInterface<std::tuple<TriggerStory, bool>> { };

//! Every activation begins with one edge and ends with one. A trigger that
//! stands alone tells the same whether it was made explicit or not.
NOLINT_TEST_P(TriggerTells, HowAnActivationGoes)
{
  const auto& [story, is_explicit] = GetParam();
  oxygen::co::Run(Loop(), [&]() -> oxygen::co::Co<> {
    const auto action = MakeAction("Action", ActionValueType::kBool);
    const auto trigger = story.make();
    is_explicit ? trigger->MakeExplicit() : trigger->MakeImplicit();
    Map(*MakeContext("gameplay", 0), action, InputSlots::E, trigger);

    for (int turn = 0; turn < 2; ++turn) {
      Press(Key::kE);
      co_await Watch(*action, story.frames_held);
      LetGo(Key::kE);
      co_await Watch(*action, 3);
      EXPECT_EQ(Told(), story.told) << "turn " << turn;
      EXPECT_FALSE(action->GetValue().GetAs<bool>());
      Forget();
    }
  });
}

INSTANTIATE_TEST_SUITE_P(EachKind, TriggerTells,
  ::testing::Combine(::testing::ValuesIn(TriggerStories()), ::testing::Bool()),
  [](const ::testing::TestParamInfo<TriggerTells::ParamType>& param)
    -> std::string {
    return std::string { std::get<0>(param.param).name }
    + (std::get<1>(param.param) ? "_Explicit" : "_Implicit");
  });

//=== Value and time ===-----------------------------------------------------//

//! A press is over in the frame after it, and its value with it, also while the
//! key stays down.
NOLINT_TEST_F(TriggerScenario, ValueOfAPressEndsWithIt)
{
  oxygen::co::Run(Loop(), [&]() -> oxygen::co::Co<> {
    const auto jump = MakeAction("Jump", ActionValueType::kBool);
    Map(*MakeContext("gameplay", 0), jump, InputSlots::Space,
      Explicit<ActionTriggerPressed>());

    Press(Key::kSpace);
    co_await Frame();
    EXPECT_TRUE(jump->GetValue().GetAs<bool>());
    co_await Frame();
    EXPECT_FALSE(jump->GetValue().GetAs<bool>());
  });
}

//! A bow is drawn, and let go after 0.4 s. In the frame of the shot the game
//! can still read how far it was drawn, and afterwards it cannot.
NOLINT_TEST_F(TriggerScenario, ElapsedTimeTellsHowFarABowWasDrawn)
{
  oxygen::co::Run(Loop(), [&]() -> oxygen::co::Co<> {
    const auto shoot = MakeAction("Shoot", ActionValueType::kBool);
    const auto trigger = Explicit<ActionTriggerHoldAndRelease>();
    trigger->SetHoldDurationThreshold(kHalfWay);
    Map(*MakeContext("gameplay", 0), shoot, InputSlots::Space, trigger);
    const auto elapsed = [&] -> std::chrono::nanoseconds {
      return System()
        .GetCurrentSnapshot()
        ->GetActionElapsedTime(shoot->GetAssetKey())
        .get();
    };

    Press(Key::kSpace);
    co_await Frame(kTick);
    EXPECT_EQ(elapsed(), milliseconds { 0 });
    for (int frame = 0; frame < kLong; ++frame) {
      co_await Frame(kTick);
    }
    EXPECT_EQ(elapsed(), kTick * kLong);
    LetGo(Key::kSpace);
    co_await Frame(kTick);
    EXPECT_TRUE(shoot->WasTriggeredThisFrame());
    EXPECT_EQ(elapsed(), kTick * (kLong + 1));
    co_await Frame(kTick);
    co_await Frame(kTick);
    EXPECT_EQ(elapsed(), milliseconds { 0 });
  });
}

//=== Triggers that look at other actions ===--------------------------------//

//! Shift, then T: the chain fires once, as a press does. That Shift is let go
//! later cancels nothing.
NOLINT_TEST_F(TriggerScenario, ChainFiresOnceAndIsDone)
{
  for (const bool is_explicit : { true, false }) {
    SCOPED_TRACE(is_explicit ? "explicit" : "implicit");
    TearDown();
    SetUp();
    Forget();
    oxygen::co::Run(Loop(), [&]() -> oxygen::co::Co<> {
      const auto dash = MakeAction("Dash", ActionValueType::kBool);
      const auto chain = std::make_shared<ActionTriggerChain>();
      chain->SetLinkedAction(MakeShift());
      is_explicit ? chain->MakeExplicit() : chain->MakeImplicit();
      Map(*MakeContext("gameplay", 0), dash, InputSlots::T, chain);

      Press(Key::kLeftShift);
      co_await Watch(*dash, kShort);
      EXPECT_THAT(Told(), IsEmpty());
      Press(Key::kT);
      co_await Watch(*dash, kLong);
      LetGo(Key::kT);
      co_await Watch(*dash, kShort);
      LetGo(Key::kLeftShift);
      co_await Watch(*dash, kShort);
      EXPECT_THAT(Told(), ElementsAre("started+triggered", "completed"));
    });
  }
}

//! A bow. It is drawn by holding one key long enough, and another one shoots.
//! Who shoots too early does nothing, also by keeping the key down. Each arrow
//! needs its own draw.
NOLINT_TEST_F(TriggerScenario, ChainShootsOnceForEachDraw)
{
  oxygen::co::Run(Loop(), [&]() -> oxygen::co::Co<> {
    const auto draw = MakeAction("Draw", ActionValueType::kBool);
    const auto shoot = MakeAction("Shoot", ActionValueType::kBool);
    const auto context = MakeContext("gameplay", 0);
    Map(*context, draw, InputSlots::Q, MakeHold());
    const auto chain = Explicit<ActionTriggerChain>();
    chain->SetLinkedAction(draw);
    Map(*context, shoot, InputSlots::T, chain);

    Press(Key::kT);
    co_await Watch(*shoot, kShort);
    LetGo(Key::kT);
    Press(Key::kQ);
    co_await Watch(*shoot, kShort);
    Press(Key::kT);
    co_await Watch(*shoot, kLong);
    EXPECT_THAT(Told(), IsEmpty()) << "not drawn, or pressed before it was";

    for (int arrow = 0; arrow < 2; ++arrow) {
      LetGo(Key::kT);
      co_await Watch(*shoot, kShort);
      Press(Key::kT);
      co_await Watch(*shoot, kShort);
      EXPECT_THAT(Told(), ElementsAre("started+triggered", "completed"));
      Forget();

      LetGo(Key::kT);
      co_await Watch(*shoot, kShort);
      Press(Key::kT);
      co_await Watch(*shoot, kShort);
      EXPECT_THAT(Told(), IsEmpty()) << "that arrow is gone";

      LetGo(Key::kQ);
      co_await Watch(*shoot, kShort);
      Press(Key::kQ);
      co_await Watch(*shoot, kLong);
    }
  });
}

//! Shift and Q held together. Letting Q go ends it, also when Shift stays down;
//! letting Shift go too early gives it up.
NOLINT_TEST_F(TriggerScenario, HoldWithAChordEndsWithEitherKey)
{
  oxygen::co::Run(Loop(), [&]() -> oxygen::co::Co<> {
    const auto lift = MakeAction("Lift", ActionValueType::kBool);
    const auto chord = std::make_shared<ActionTriggerChord>();
    chord->SetChordAction(MakeShift());
    // Neither is explicit, as when an author says nothing.
    Map(*MakeContext("gameplay", 0), lift, InputSlots::Q, MakeHold())
      ->AddTrigger(chord);

    Press(Key::kLeftShift);
    Press(Key::kQ);
    co_await Watch(*lift, kLong);
    LetGo(Key::kQ);
    co_await Watch(*lift, kLong);
    EXPECT_THAT(Told(), ElementsAre("started", "triggered", "completed"));

    Forget();
    Press(Key::kQ);
    co_await Watch(*lift, kShort);
    LetGo(Key::kLeftShift);
    co_await Watch(*lift, kLong);
    EXPECT_THAT(Told(), ElementsAre("started", "canceled"));
  });
}

class ComboScenario : public TriggerScenario {
protected:
  //! A, S, D one after the other, on the key of the last step.
  auto MakeCombo() -> std::shared_ptr<Action>
  {
    const auto context = MakeContext("gameplay", 0);
    const auto combo = Explicit<ActionTriggerCombo>();
    for (const auto& [name, slot] : {
           std::pair { "A", InputSlots::A },
           std::pair { "S", InputSlots::S },
           std::pair { "D", InputSlots::D },
         }) {
      const auto step = MakeAction(name, ActionValueType::kBool);
      Map(*context, step, slot, Explicit<ActionTriggerPressed>());
      combo->AddComboStep(step, ActionState::kTriggered, kHalfWay);
    }
    auto uppercut = MakeAction("Uppercut", ActionValueType::kBool);
    Map(*context, uppercut, InputSlots::D, combo);
    return uppercut;
  }

  auto Tap(const Action& watched, const Key key) -> oxygen::co::Co<>
  {
    Press(key);
    LetGo(key);
    co_await Watch(watched, kShort);
  }
};

//! It works the first time, although its own key is the last one of all.
NOLINT_TEST_F(ComboScenario, FiresEachTimeItIsDoneInOrder)
{
  oxygen::co::Run(Loop(), [&]() -> oxygen::co::Co<> {
    const auto uppercut = MakeCombo();
    for (int turn = 0; turn < 2; ++turn) {
      co_await Tap(*uppercut, Key::kA);
      EXPECT_TRUE(uppercut->IsOngoing()) << "one of three is done";
      co_await Tap(*uppercut, Key::kS);
      co_await Tap(*uppercut, Key::kD);
      // The last key goes down and up within one frame.
      EXPECT_THAT(Told(), ElementsAre("started", "triggered+completed"))
        << "turn " << turn;
      Forget();
    }
  });
}

//! Who does not go on in time has given up, and is told so.
NOLINT_TEST_F(ComboScenario, IsCanceledWhenNobodyGoesOn)
{
  oxygen::co::Run(Loop(), [&]() -> oxygen::co::Co<> {
    const auto uppercut = MakeCombo();
    co_await Watch(*uppercut, kShort);
    co_await Tap(*uppercut, Key::kA);
    co_await Watch(*uppercut, kLong);
    EXPECT_THAT(Told(), ElementsAre("started", "canceled"));
    EXPECT_FALSE(uppercut->IsOngoing());

    Forget();
    co_await Tap(*uppercut, Key::kS);
    co_await Tap(*uppercut, Key::kD);
    EXPECT_THAT(Told(), IsEmpty());
  });
}

//=== Several triggers on one key ===----------------------------------------//

//! Auto-fire whose first shot comes at once: a press and a pulse. Who lets go
//! before the second shot has still fired.
NOLINT_TEST_F(TriggerScenario, OneShotOfAnAutoFireIsASuccess)
{
  oxygen::co::Run(Loop(), [&]() -> oxygen::co::Co<> {
    const auto fire = MakeAction("Fire", ActionValueType::kBool);
    const auto pulse = Explicit<ActionTriggerPulse>();
    pulse->SetInterval(kHalfWay);
    Map(*MakeContext("gameplay", 0), fire, InputSlots::Space,
      Explicit<ActionTriggerPressed>())
      ->AddTrigger(pulse);

    Press(Key::kSpace);
    co_await Watch(*fire, kShort);
    LetGo(Key::kSpace);
    co_await Watch(*fire, kShort);
    EXPECT_THAT(Told(), ElementsAre("started+triggered", "completed"));
  });
}

//=== The repeats of the keyboard ===----------------------------------------//

//! How often an action fires while a key is held is said by its triggers. What
//! the keyboard repeats changes nothing.
NOLINT_TEST_F(TriggerScenario, RepeatsOfTheKeyboardAreNoPresses)
{
  oxygen::co::Run(Loop(), [&]() -> oxygen::co::Co<> {
    const auto any = MakeAction("Any", ActionValueType::kBool);
    Map(*MakeContext("gameplay", 0), any, InputSlots::AnyKey,
      Explicit<ActionTriggerPressed>());

    for (int repeat = 0; repeat < 3; ++repeat) {
      SendKeyEvent(Key::kE, ButtonState::kPressed, true);
      co_await Watch(*any, 1);
    }
    EXPECT_THAT(Told(), IsEmpty());
  });
}

} // namespace
