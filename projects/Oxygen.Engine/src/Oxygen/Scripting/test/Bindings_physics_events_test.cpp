//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <utility>

#include "ScriptingModule_test_fixture.h"
#include <gtest/gtest.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Physics/Events/PhysicsEvents.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/PhysicsModule/test/Fakes/FakePhysicsSystem.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>

namespace oxygen::scripting::test {

class PhysicsEventsBindingsTest : public ScriptingModuleTest { };

namespace {

  using oxygen::co::testing::TestEventLoop;

  auto RunFixedSimulationPhase(
    ScriptingModule& module, observer_ptr<engine::FrameContext> context) -> void
  {
    TestEventLoop loop;
    oxygen::co::Run(
      loop, [&]() -> co::Co<> { co_await module.OnFixedSimulation(context); });
  }

  auto RunGameplayPhase(
    ScriptingModule& module, observer_ptr<engine::FrameContext> context) -> void
  {
    TestEventLoop loop;
    oxygen::co::Run(
      loop, [&]() -> co::Co<> { co_await module.OnGameplay(context); });
  }

  auto RunSceneMutationPhase(
    ScriptingModule& module, observer_ptr<engine::FrameContext> context) -> void
  {
    TestEventLoop loop;
    oxygen::co::Run(
      loop, [&]() -> co::Co<> { co_await module.OnSceneMutation(context); });
  }

} // namespace

NOLINT_TEST_F(
  PhysicsEventsBindingsTest, PhysicsEventsDrainWithoutModuleReturnsEmptyTable)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));

  const auto result = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
local drained = oxygen.physics.events.drain()
if type(drained) ~= "table" then
  error("events.drain should return table when module is unavailable")
end
if #drained ~= 0 then
  error("events.drain should be empty when no physics module is present")
end
)lua" },
    .chunk_name
    = ScriptChunkName { "physics_events_drain_without_module_empty_table" },
  });
  EXPECT_TRUE(result.ok) << result.message;
  EXPECT_EQ(result.stage, "ok");
}

NOLINT_TEST_F(
  PhysicsEventsBindingsTest, PhysicsEventsDrainBlockedFrameStartReturnsEmpty)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));

  const auto hook_result = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
function on_frame_start()
  local drained = oxygen.physics.events.drain()
  if type(drained) ~= "table" then
    error("events.drain must return table in blocked phases")
  end
  if #drained ~= 0 then
    error("events.drain must be empty in blocked phases")
  end
end
)lua" },
    .chunk_name
    = ScriptChunkName { "physics_events_drain_blocked_frame_start" },
  });
  ASSERT_TRUE(hook_result.ok) << hook_result.message;

  engine::FrameContext context;
  module.OnFrameStart(observer_ptr<engine::FrameContext> { &context });
  EXPECT_FALSE(context.HasErrors());
}

//! The rules of a tick are told what the step before them has found, in the
//! order in which it happened. Whoever asks first leaves it for the others, and
//! the frame gets nothing.
NOLINT_TEST_F(PhysicsEventsBindingsTest, RulesAreToldAllEventsInOrder)
{
  using physics::events::PhysicsEvent;
  using physics::events::PhysicsEventType;
  auto system = std::make_unique<physics::test::detail::FakePhysicsSystem>();
  auto& state = system->State();
  state.world_created = true;
  state.world_id = physics::WorldId { 1 };
  auto physics = physics::PhysicsModule { engine::kPhysicsModulePriority,
    std::move(system) };
  FakeEngine().AddModule(physics);
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  const auto loaded = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
local drain = oxygen.physics.events.drain

function on_fixed_simulation()
  for _, reader in { "bell", "score" } do
    local told = drain()
    assert(#told == 2, `{reader} is told {#told}`)
    assert(told[1].type == "ContactBegin", told[1].type)
    assert(told[2].type == "ContactEnd", told[2].type)
  end
end

function on_gameplay()
  assert(#drain() == 0, "gameplay is told")
end

function on_scene_mutation()
  assert(#drain() == 0, "scene mutation is told")
end
)lua" },
    .chunk_name = ScriptChunkName { "told" },
  });
  ASSERT_TRUE(loaded.ok) << loaded.message;

  const auto scene = std::make_shared<scene::Scene>("harbour");
  auto context = engine::FrameContext {};
  context.SetScene(observer_ptr { scene.get() });
  context.SetCurrentPhase(PhaseId::kFrameStart, Tag::Get());
  physics.OnFrameStart(observer_ptr { &context });
  state.pending_events = {
    PhysicsEvent { .type = PhysicsEventType::kContactBegin },
    PhysicsEvent { .type = PhysicsEventType::kContactEnd },
  };
  context.SetCurrentPhase(PhaseId::kPhysicsStep, Tag::Get());
  auto loop = TestEventLoop {};
  co::Run(loop, physics.OnPhysicsStep(observer_ptr { &context }));
  context.SetCurrentPhase(PhaseId::kFixedSimulation, Tag::Get());
  RunFixedSimulationPhase(module, observer_ptr { &context });
  context.SetCurrentPhase(PhaseId::kGameplay, Tag::Get());
  RunGameplayPhase(module, observer_ptr { &context });
  context.SetCurrentPhase(PhaseId::kSceneMutation, Tag::Get());
  RunSceneMutationPhase(module, observer_ptr { &context });
  EXPECT_FALSE(context.HasErrors())
    << (context.HasErrors() ? context.GetErrors().front().message : "");
}

} // namespace oxygen::scripting::test
