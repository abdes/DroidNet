//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ScriptingModule_slot_helpers.h"
#include "ScriptingModule_test_fixture.h"

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Types/Geometry.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/test/Fakes/StubAssetLoader.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Phase.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/InputActionAsset.h>
#include <Oxygen/Data/InputMappingContextAsset.h>
#include <Oxygen/Data/PakFormat_input.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Input/Action.h>
#include <Oxygen/Input/ActionValue.h>
#include <Oxygen/Input/InputSnapshot.h>
#include <Oxygen/Input/InputSystem.h>
#include <Oxygen/Input/test/ActionTestAccess.h>
#include <Oxygen/OxCo/BroadcastChannel.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Platform/InputEvent.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scripting::test {

namespace {

  using oxygen::input::Action;
  using oxygen::input::ActionValue;
  using oxygen::input::ActionValueType;
  using oxygen::input::testing::ActionTestAccess;
  using Tag = engine::internal::EngineTagFactory;

  auto KeyOf(const std::string_view path) -> data::AssetKey
  {
    return data::AssetKey::FromVirtualPath(path);
  }

  //! Has what the parameters of the scripts name, as a loaded scene does.
  class InputAssets final : public content::testing::StubAssetLoader {
  public:
    auto AddAction(const data::AssetKey& key,
      const data::pak::input::InputActionValueType type) -> void
    {
      auto desc = data::pak::input::InputActionAssetDesc {};
      desc.value_type = type;
      actions_.push_back(std::make_shared<data::InputActionAsset>(key, desc));
    }
    auto AddContext(const data::AssetKey& key) -> void
    {
      auto context = std::make_shared<data::InputMappingContextAsset>(
        key, data::pak::input::InputMappingContextAssetDesc {});
      context->SetAssetName("Menu");
      contexts_.push_back(std::move(context));
    }

    [[nodiscard]] auto GetInputActionAsset(const data::AssetKey& key)
      -> std::shared_ptr<data::InputActionAsset> override
    {
      return Find(actions_, key);
    }
    [[nodiscard]] auto GetInputMappingContextAsset(const data::AssetKey& key)
      -> std::shared_ptr<data::InputMappingContextAsset> override
    {
      return Find(contexts_, key);
    }

  private:
    template <typename T>
    static auto Find(const std::vector<std::shared_ptr<T>>& assets,
      const data::AssetKey& key) -> std::shared_ptr<T>
    {
      const auto found
        = std::ranges::find_if(assets, [&key](const auto& asset) -> bool {
            return asset->GetAssetKey() == key;
          });
      return found != assets.end() ? *found : nullptr;
    }

    std::vector<std::shared_ptr<data::InputActionAsset>> actions_;
    std::vector<std::shared_ptr<data::InputMappingContextAsset>> contexts_;
  };

} // namespace

//! Runs a script whose parameters are the actions `jump` (true or false),
//! `throttle` (a number) and `steer` (a vector), and the set of keys `menu`.
class InputBindingsTest : public ScriptingModuleTest {
protected:
  using Type = data::pak::input::InputActionValueType;

  InputBindingsTest()
  {
    assets_.AddAction(kJump, Type::kBool);
    assets_.AddAction(kThrottle, Type::kAxis1D);
    assets_.AddAction(kSteer, Type::kAxis2D);
    assets_.AddContext(kMenu);
    FakeEngine().AddModule(input_);
    FakeEngine().SetAssetLoader(
      observer_ptr<content::IAssetLoader> { &assets_ });
  }

  //! The script returns the table `script`, which `source` fills.
  auto Start(const std::string_view source) -> void
  {
    ASSERT_TRUE(AttachModule(module_));
    scene_ = MakeSceneWithExecutableSlot("harbour",
      CompileSlotExecutable("local script = oxygen.script {}\n"
          + std::string { source } + "\nreturn script\n",
        SlotTestHash(1)));
    ASSERT_NE(scene_, nullptr);
    Give("jump", kJump, data::AssetType::kInputAction);
    Give("throttle", kThrottle, data::AssetType::kInputAction);
    Give("steer", kSteer, data::AssetType::kInputAction);
    Give("menu", kMenu, data::AssetType::kInputMappingContext);
  }

  auto Give(const std::string_view name, const data::AssetKey& key,
    const data::AssetType type) -> void
  {
    auto scripting = scene_->GetRootNodes().front().GetScripting();
    ASSERT_TRUE(scripting.SetParameter(scripting.Slots().front(), name,
      data::ScriptParam { data::ScriptAssetParam {
        .key = key,
        .asset_type = type,
      } }));
  }

  //! What the input system has made of an action before the next frame.
  static auto Set(Action& action, const Action::State& state,
    const ActionValue& value) -> void
  {
    ActionTestAccess::UpdateState(action, state, value);
  }

  //! A frame begins: what has happened in the one before is over.
  auto NextFrame(std::vector<std::shared_ptr<Action>> actions) -> void
  {
    actions_ = std::move(actions);
    for (const auto& action : actions_) {
      ActionTestAccess::BeginFrame(*action);
    }
  }

  //! Runs the hooks of the frame, with this many fixed steps.
  auto RunFrame(const int steps = 1) -> void
  {
    auto frame = engine::FrameContext {};
    frame.SetScene(observer_ptr { scene_.get() });
    frame.SetCurrentPhase(core::PhaseId::kInput, Tag::Get());
    const auto seen
      = std::make_shared<const oxygen::input::InputSnapshot>(actions_);
    frame.SetInputSnapshot(seen, Tag::Get());
    for_tick_ = for_tick_ != nullptr
      ? oxygen::input::InputSnapshot::Join(*for_tick_, *seen)
      : seen;
    auto loop = co::testing::TestEventLoop {};
    for (int step = 0; step < steps; ++step) {
      frame.SetCurrentPhase(core::PhaseId::kFixedSimulation, Tag::Get());
      frame.SetTickInputSnapshot(for_tick_);
      for_tick_ = for_tick_->WithoutEdges();
      co::Run(loop, module_.OnFixedSimulation(observer_ptr { &frame }));
      frame.SetCurrentPhase(core::PhaseId::kFixedSceneMutation, Tag::Get());
      co::Run(loop, module_.OnFixedSceneMutation(observer_ptr { &frame }));
    }
    frame.SetCurrentPhase(core::PhaseId::kGameplay, Tag::Get());
    co::Run(loop, module_.OnGameplay(observer_ptr { &frame }));
    frame.SetCurrentPhase(core::PhaseId::kSceneMutation, Tag::Get());
    co::Run(loop, module_.OnSceneMutation(observer_ptr { &frame }));
    frame.SetCurrentPhase(core::PhaseId::kFrameEnd, Tag::Get());
    module_.OnFrameEnd(observer_ptr { &frame });
    EXPECT_FALSE(frame.HasErrors())
      << (frame.HasErrors() ? frame.GetErrors().front().message : "");
  }

  auto Check(const std::string_view source) -> void
  {
    const auto result = module_.ExecuteScript(ScriptExecutionRequest {
      .source_text = ScriptSourceText { source },
      .chunk_name = ScriptChunkName { "check" },
    });
    EXPECT_TRUE(result.ok) << result.message;
  }

  [[nodiscard]] auto Input() -> engine::InputSystem& { return input_; }
  [[nodiscard]] auto Module() -> ScriptingModule& { return module_; }
  [[nodiscard]] auto Scene() -> scene::Scene& { return *scene_; }

  static constexpr auto kPressed = Action::State { .triggered = true };
  static constexpr auto kHeld
    = Action::State { .triggered = true, .ongoing = true };

  // The names of the parameters.
  const data::AssetKey kJump { KeyOf("/Game/Jump.oiact") };
  const data::AssetKey kThrottle { KeyOf("/Game/Throttle.oiact") };
  const data::AssetKey kSteer { KeyOf("/Game/Steer.oiact") };
  const data::AssetKey kMenu { KeyOf("/Game/Menu.oimap") };

private:
  InputAssets assets_;
  co::BroadcastChannel<platform::InputEvent> channel_;
  engine::InputSystem input_ { channel_.ForRead() };
  ScriptingModule module_ { MakeModule() };
  std::shared_ptr<scene::Scene> scene_;
  std::vector<std::shared_ptr<Action>> actions_;
  std::shared_ptr<const oxygen::input::InputSnapshot> for_tick_;
};

//! The ship turns by what the rudder says now. An action that no set of keys
//! uses gives nothing, but of its kind, so the script calculates with it all
//! the same.
NOLINT_TEST_F(InputBindingsTest, ActionHasItsValueAndZeroOfItsKind)
{
  Start(R"lua(
function script.on_gameplay(self)
  local params = self.params
  _G.jump, _G.throttle, _G.steer = params.jump.value, params.throttle.value, params.steer.value
  _G.sum = 1 + params.throttle.value + params.steer.value.x
end
)lua");

  RunFrame();
  Check("assert(jump == false and throttle == 0 and steer == vector.zero and "
        "sum == 1)");

  const auto throttle
    = std::make_shared<Action>("Throttle", ActionValueType::kAxis1D, kThrottle);
  const auto steer
    = std::make_shared<Action>("Steer", ActionValueType::kAxis2D, kSteer);
  NextFrame({ throttle, steer });
  Set(*throttle, kHeld, ActionValue { Axis1D { .x = 0.5F } });
  Set(*steer, kHeld, ActionValue { Axis2D { .x = -1.0F, .y = 0.25F } });
  RunFrame();
  Check("assert(jump == false and throttle == 0.5)\n"
        "assert(steer == vector.create(-1, 0.25, 0) and sum == 0.5)");
}

//! Somebody plays for an hour and moves the mouse all the time.
NOLINT_TEST_F(InputBindingsTest, InputNeverFillsTheStack)
{
  Start(R"lua(
function script.on_gameplay(self)
  _G.frames = (_G.frames or 0) + 1
end
)lua");
  const auto steer
    = std::make_shared<Action>("Steer", ActionValueType::kAxis2D, kSteer);
  constexpr auto kFrames = 9000; // more than the stack has room for
  for (auto i = 0; i < kFrames; ++i) {
    NextFrame({ steer });
    Set(*steer, kHeld, ActionValue { Axis2D { .x = 1.0F, .y = 0.0F } });
    RunFrame();
  }
  Check("assert(frames == 9000)");
}

//! A mooring line is thrown further, the longer the key was held. In the frame
//! in which it is let go, the time is still there.
NOLINT_TEST_F(InputBindingsTest, ActionTellsWhatBecomesOfIt)
{
  Start(R"lua(
function script.on_gameplay(self)
  local jump = self.params.jump
  _G.edges = {}
  for _, edge in { "started", "triggered", "completed", "canceled" } do
    if jump["was_" .. edge] then
      table.insert(_G.edges, edge)
    end
  end
  _G.told = table.concat(_G.edges, "+")
  _G.ongoing, _G.seconds = jump.is_ongoing, jump.elapsed_seconds
end
)lua");
  const auto jump
    = std::make_shared<Action>("Jump", ActionValueType::kBool, kJump);

  NextFrame({ jump });
  Set(*jump, { .ongoing = true }, ActionValue { true });
  RunFrame();
  Check("assert(told == 'started' and ongoing and seconds == 0)");

  NextFrame({ jump });
  RunFrame();
  Check("assert(told == '' and ongoing)");

  NextFrame({ jump });
  Set(*jump, kPressed, ActionValue { true });
  RunFrame();
  Check("assert(told == 'triggered' and not ongoing)");

  NextFrame({ jump });
  RunFrame();
  Check("assert(told == 'completed')");

  NextFrame({ jump });
  RunFrame();
  Check("assert(told == '')");
}

//! A press is one jump, in whichever step the physics makes next: a frame can
//! have none, or several. All scripts see it in the same one.
NOLINT_TEST_F(InputBindingsTest, FixedStepSeesAnEdgeOnce)
{
  Start(R"lua(
_G.steps, _G.jumps, _G.frames = 0, 0, 0
function script.on_fixed_simulation(self)
  _G.steps += 1
  if self.params.jump.was_triggered and self.params.jump.was_started then
    _G.jumps += 1
    _G.step_of_jump = _G.steps
  end
end
_G.towers = 0
function script.on_fixed_scene_mutation(self)
  if self.params.jump.was_triggered then
    _G.towers += 1
    assert(_G.step_of_jump == _G.steps, "both parts of a tick see the same")
  end
end
function script.on_gameplay(self)
  if self.params.jump.was_triggered then
    _G.frames += 1
  end
end
)lua");
  const auto jump
    = std::make_shared<Action>("Jump", ActionValueType::kBool, kJump);

  // The first frame starts the script.
  NextFrame({ jump });
  RunFrame(1);

  // Pressed in a frame without a step. The next one has three.
  NextFrame({ jump });
  Set(*jump, kPressed, ActionValue { true });
  RunFrame(0);
  Check("assert(jumps == 0 and frames == 1)");
  NextFrame({ jump });
  RunFrame(3);
  Check("assert(jumps == 1 and frames == 1 and step_of_jump == steps - 2)");
  Check("assert(towers == 1)");

  // Pressed in a frame that has two steps itself.
  NextFrame({ jump });
  Set(*jump, kPressed, ActionValue { true });
  RunFrame(2);
  NextFrame({ jump });
  RunFrame(1);
  Check("assert(jumps == 2 and frames == 2)");
}

//! A lamp has nothing to do until the horn sounds. It listens, and gets the
//! value of the action.
NOLINT_TEST_F(InputBindingsTest, ListenerHearsItsOwnActionAndEdge)
{
  Start(R"lua(
_G.heard, _G.once = {}, 0
function script.on_start(self)
  self.params.throttle:on("triggered", function(value)
    table.insert(_G.heard, value)
  end, { priority = 2 })
  _G.connection = self.params.jump:on("completed", function(value)
    table.insert(_G.heard, value)
  end)
  self.params.throttle:once("triggered", function() _G.once += 1 end)
end
)lua");
  const auto throttle
    = std::make_shared<Action>("Throttle", ActionValueType::kAxis1D, kThrottle);
  RunFrame();

  for (int frame = 0; frame < 2; ++frame) {
    NextFrame({ throttle });
    Set(*throttle, kHeld, ActionValue { Axis1D { .x = 0.25F } });
    RunFrame();
  }

  Check(R"lua(
assert(#heard == 2 and heard[1] == 0.25 and heard[2] == 0.25)
assert(once == 1 and connection.connected)
connection:disconnect()
assert(not connection.connected)
)lua");
}

//! An error in a listener names the line, the slot and the action as its author
//! does. The script stops, and does not hear the action again.
NOLINT_TEST_F(InputBindingsTest, FailingListenerIsADiagnosticOfItsSlot)
{
  auto diagnostics = std::vector<ScriptDiagnostic> {};
  Start(R"lua(
function script.on_start(self)
  self.params.jump:on("triggered", function()
    error("no legs")
  end)
end
)lua");
  static_cast<void>(Module().AddDiagnosticHandler(
    [&diagnostics](const ScriptDiagnostic& diagnostic) -> void {
      diagnostics.push_back(diagnostic);
    }));
  const auto jump
    = std::make_shared<Action>("Jump", ActionValueType::kBool, kJump);

  auto frame = engine::FrameContext {};
  frame.SetScene(observer_ptr { &Scene() });
  ActionTestAccess::BeginFrame(*jump);
  Set(*jump, kPressed, ActionValue { true });
  frame.SetCurrentPhase(core::PhaseId::kInput, Tag::Get());
  frame.SetInputSnapshot(
    std::make_shared<const oxygen::input::InputSnapshot>(std::vector { jump }),
    Tag::Get());
  frame.SetCurrentPhase(core::PhaseId::kGameplay, Tag::Get());
  RunSlotHooks(Module(), frame);
  RunSlotHooks(Module(), frame);

  ASSERT_EQ(diagnostics.size(), 1U);
  const auto& diagnostic = diagnostics.front();
  EXPECT_EQ(diagnostic.code, DiagnosticCode::kRuntimeError);
  EXPECT_EQ(diagnostic.message, "no legs");
  if (!diagnostic.slot) {
    FAIL() << "the diagnostic names no slot";
  }
  EXPECT_EQ(diagnostic.slot->node, "script-node");
  EXPECT_EQ(diagnostic.slot->hook, "listener of input action Jump (triggered)");
  const auto errors = frame.GetErrors();
  ASSERT_EQ(errors.size(), 1U);
  EXPECT_THAT(errors.front().message,
    ::testing::EndsWith("(in listener of input action Jump (triggered), node "
                        "\"script-node\", slot 1)"));
}

//! The player opens the menu, and other keys count. The set is loaded with the
//! scene, since it is a parameter.
NOLINT_TEST_F(InputBindingsTest, SetOfKeysIsSwitched)
{
  Start(R"lua(
function script.on_gameplay(self)
  local menu = self.params.menu
  if not _G.is_open then
    assert(not menu.is_active)
    assert(menu:deactivate(), "it is off already")
    assert(menu:activate())
    assert(menu:activate(), "it is on already")
    _G.is_open = true
  else
    _G.was_active = menu.is_active
    assert(menu:deactivate())
  end
end
)lua");

  RunFrame();
  EXPECT_TRUE(Input().IsMappingContextActive(kMenu));
  RunFrame();
  EXPECT_FALSE(Input().IsMappingContextActive(kMenu));
  Check("assert(was_active)");
}

//! A set that is not loaded cannot be switched on, and the script is told why.
NOLINT_TEST_F(InputBindingsTest, SetThatIsNotLoadedIsRefused)
{
  Start(R"lua(
function script.on_gameplay(self)
  _G.ok, _G.why = self.params.menu:activate()
end
)lua");
  Give("menu", KeyOf("/Game/Nowhere.oimap"),
    data::AssetType::kInputMappingContext);

  RunFrame();
  Check("assert(ok == false and string.find(why, 'not loaded'), why)");
}

//! One action is one thing, whichever parameter it comes from. A parameter that
//! the scene leaves empty is nil.
NOLINT_TEST_F(InputBindingsTest, ActionIsTheSameThingEverywhere)
{
  Start(R"lua(
function script.on_gameplay(self)
  local params = self.params
  local names = { [params.jump] = "jump", [params.steer] = "steer", [params.menu] = "menu" }
  assert(names[params.jump] == "jump" and names[params.leap] == "jump")
  assert(params.jump == params.leap and params.jump ~= params.steer)
  assert(typeof(params.jump) == "InputAction" and typeof(params.menu) == "InputContext")
  assert(params.nothing == nil)
  _G.done = true
end
)lua");
  Give("leap", kJump, data::AssetType::kInputAction);
  Give("nothing", {}, data::AssetType::kInputAction);

  RunFrame();
  Check("assert(done)");
}

//! Who misspells an edge, forgets the function or looks for an edge at the
//! wrong time, is told so.
NOLINT_TEST_F(InputBindingsTest, MistakesSayWhatIsWrong)
{
  Start(R"lua(
local function refuses(expected, call)
  local ok, message = pcall(call)
  assert(not ok, "accepted, but should say: " .. expected)
  assert(string.find(message, expected, 1, true),
    "should say '" .. expected .. "', and says '" .. message .. "'")
end
function script.on_gameplay(self)
  local jump, menu = self.params.jump, self.params.menu
  local function nothing() end
  refuses("InputAction:on: 'edge' must be one of \"started\", \"triggered\", \"completed\", "
    .. "\"canceled\", and not \"pressed\"", function() jump:on("pressed", nothing) end)
  refuses("InputAction:on: 'callback' must be a function",
    function() jump:on("triggered") end)
  refuses("InputAction:on: 'options' must be a table",
    function() jump:on("triggered", nothing, 7) end)
  refuses("InputAction:on: 'urgency' is not an option",
    function() jump:on("triggered", nothing, { urgency = 1 }) end)
  refuses("InputAction:once: 'phase' is not a phase in which scripts run",
    function() jump:once("triggered", nothing, { phase = "lunch" }) end)
  refuses("was_triggered", function() return jump.was_trigered end)
  refuses("InputAction: 'value' can only be read", function() jump.value = true end)
  refuses("needs a colon", function() menu.activate() end)
  _G.done = true
end
)lua");

  RunFrame();
  Check("assert(done)");
}

//! Before the frame has its input, nothing has happened in it yet.
NOLINT_TEST_F(InputBindingsTest, EdgesHaveTheirPhases)
{
  Start(R"lua(
function script.on_start(self)
  local jump = self.params.jump
  oxygen.events.on("frame.start", function()
    _G.ok, _G.why = pcall(function() return jump.was_triggered end)
    _G.value = jump.value
  end)
end
)lua");
  RunFrame();

  auto frame = engine::FrameContext {};
  frame.SetScene(observer_ptr { &Scene() });
  Module().OnFrameStart(observer_ptr { &frame });

  Check(R"lua(
assert(ok == false and string.find(why, "InputAction.was_triggered", 1, true), why)
assert(value == false, "its value can always be asked for")
)lua");
}

} // namespace oxygen::scripting::test
