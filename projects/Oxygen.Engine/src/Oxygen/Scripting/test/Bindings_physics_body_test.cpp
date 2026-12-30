//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <string>
#include <utility>

#include "ScriptingModule_test_fixture.h"
#include <gtest/gtest.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Phase.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/PhysicsModule/test/Fakes/FakePhysicsSystem.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>

namespace oxygen::scripting::test {

using oxygen::co::testing::TestEventLoop;

namespace {
  auto RunGameplayPhase(ScriptingModule& module,
    oxygen::physics::PhysicsModule& phys_module,
    observer_ptr<engine::FrameContext> context) -> void
  {
    context->SetCurrentPhase(oxygen::core::PhaseId::kFrameStart,
      engine::internal::EngineTagFactory::Get());
    phys_module.OnFrameStart(context);
    context->SetCurrentPhase(oxygen::core::PhaseId::kGameplay,
      engine::internal::EngineTagFactory::Get());
    TestEventLoop loop;
    oxygen::co::Run(loop, [&module, context]() -> co::Co<> {
      co_await module.OnGameplay(context);
    });
  }

  auto RunSceneMutationPhase(ScriptingModule& module,
    oxygen::physics::PhysicsModule& phys_module,
    observer_ptr<engine::FrameContext> context) -> void
  {
    context->SetCurrentPhase(
      core::PhaseId::kPhysicsStep, engine::internal::EngineTagFactory::Get());
    TestEventLoop loop;
    oxygen::co::Run(loop, phys_module.OnPhysicsStep(context));
    context->SetCurrentPhase(
      core::PhaseId::kSceneMutation, engine::internal::EngineTagFactory::Get());
    oxygen::co::Run(loop, module.OnSceneMutation(context));
  }
} // namespace

class PhysicsBodyBindingsTest : public ScriptingModuleTest {
protected:
  void SetUp() override
  {
    ScriptingModuleTest::SetUp();

    auto fake_system
      = std::make_unique<oxygen::physics::test::detail::FakePhysicsSystem>();
    fake_system_ = fake_system.get();
    fake_system_->State().world_created = true;
    fake_system_->State().world_id = oxygen::physics::WorldId { 1 };

    physics_module_ = std::make_unique<oxygen::physics::PhysicsModule>(
      oxygen::engine::kPhysicsModulePriority, std::move(fake_system));

    FakeEngine().AddModule(*physics_module_);
  }

  void TearDown() override
  {
    physics_module_.reset();
    fake_system_ = nullptr;
    ScriptingModuleTest::TearDown();
  }

  auto SetupTestContext() -> void
  {
    scene_ = std::make_shared<scene::Scene>("physics_test");
    context_.SetFrameSequenceNumber(frame::SequenceNumber { 1 }, Tag::Get());
    context_.SetScene(observer_ptr<scene::Scene> { scene_.get() });
  }

  std::shared_ptr<scene::Scene> scene_;
  engine::FrameContext context_;
  oxygen::physics::test::detail::FakePhysicsSystem* fake_system_ { nullptr };
  std::unique_ptr<oxygen::physics::PhysicsModule> physics_module_;
};

//! Wind blows in each tick: the rules of a script put a body on a crate, push
//! it, and look what is in the way.
NOLINT_TEST_F(PhysicsBodyBindingsTest, RulesOfAScriptWorkWithBodies)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  SetupTestContext();
  ASSERT_TRUE(scene_->CreateNode("Crate").IsAlive());
  scene_->Update();
  const auto context = observer_ptr { &context_ };
  context_.SetCurrentPhase(core::PhaseId::kFrameStart, Tag::Get());
  physics_module_->OnFrameStart(context);

  const auto loaded = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
function on_fixed_simulation()
  local physics = oxygen.physics
  local crate = oxygen.scene:query("Crate"):first()
  if physics.body.get(crate) == nil then
    assert(physics.body.attach(crate, { body_type = "dynamic" }))
  end
  local body = physics.body.get(crate)
  assert(body:add_force(vector.create(8, 0, 0)))
  assert(body:get_linear_velocity() ~= nil)
end
)lua" },
    .chunk_name = ScriptChunkName { "wind" },
  });
  ASSERT_TRUE(loaded.ok) << loaded.message;

  context_.SetCurrentPhase(core::PhaseId::kFixedSimulation, Tag::Get());
  TestEventLoop loop;
  oxygen::co::Run(loop, module.OnFixedSimulation(context));
  oxygen::co::Run(loop, module.OnFixedSimulation(context));

  EXPECT_FALSE(context_.HasErrors())
    << (context_.HasErrors() ? context_.GetErrors().front().message : "");
  EXPECT_EQ(fake_system_->State().bodies.size(), 1U);
}

NOLINT_TEST_F(
  PhysicsBodyBindingsTest, PhysicsBodyBindingsNoEngineFallbackContracts)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));

  const auto result = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
local body = oxygen.physics.body
if type(body.attach) ~= "function" then error("missing body.attach") end
if type(body.get) ~= "function" then error("missing body.get") end

if body.get(nil) ~= nil then
  error("body.get should return nil for non-node input")
end
)lua" },
    .chunk_name = ScriptChunkName { "physics_body_no_engine_fallbacks" },
  });
  EXPECT_TRUE(result.ok) << result.message;
  EXPECT_EQ(result.stage, "ok");
}

NOLINT_TEST_F(
  PhysicsBodyBindingsTest, PhysicsBodyBindingsRejectInvalidNodeAndHandleShapes)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));

  const auto result = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
local body = oxygen.physics.body

if body.attach(nil, {}) ~= nil then
  error("body.attach must return nil for invalid scene node shape")
end

if body.get(nil) ~= nil then
  error("body.get must return nil for invalid scene node shape")
end
)lua" },
    .chunk_name
    = ScriptChunkName { "physics_body_invalid_node_handle_contracts" },
  });
  EXPECT_TRUE(result.ok) << result.message;
  EXPECT_EQ(result.stage, "ok");
}

NOLINT_TEST_F(
  PhysicsBodyBindingsTest, PhysicsBodyAttachRejectsInvalidProperties)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  SetupTestContext();

  const auto hook_result = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
function on_scene_mutation()
  _G.test_node = oxygen.scene:create("PhysNode")
end

function on_gameplay()
  local body = oxygen.physics.body

  local ok, err = pcall(function()
    body.attach(_G.test_node, { body_type = "invalid_type" })
  end)
  if ok then error("body.attach should reject invalid body_type string") end

  local ok2, err2 = pcall(function()
    body.attach(_G.test_node, { mass_kg = "not_a_number" })
  end)
  if ok2 then error("body.attach should reject string for mass_kg") end

  local ok3, err3 = pcall(function()
    body.attach(_G.test_node, { linear_damping = {} })
  end)
  if ok3 then error("body.attach should reject table for linear_damping") end

  local ok4, err4 = pcall(function()
    body.attach(_G.test_node, { shape_id = "invalid_userdata" })
  end)
  if ok4 then error("body.attach should reject string for shape_id") end
end
)lua" },
    .chunk_name = ScriptChunkName { "physics_body_attach_properties" },
  });
  ASSERT_TRUE(hook_result.ok) << hook_result.message;

  RunSceneMutationPhase(
    module, *physics_module_, observer_ptr<engine::FrameContext> { &context_ });
  RunGameplayPhase(
    module, *physics_module_, observer_ptr<engine::FrameContext> { &context_ });
  if (context_.HasErrors()) {
    const auto errors = context_.GetErrors();
    FAIL() << (errors.empty() ? std::string("unknown scripting error")
                              : errors.front().message);
  }
}

NOLINT_TEST_F(
  PhysicsBodyBindingsTest, PhysicsBodyHandleMethodsRejectInvalidArguments)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  SetupTestContext();

  const auto hook_result = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
function on_scene_mutation()
  _G.test_node = oxygen.scene:create("KineNode")
end

function on_gameplay()
  local handle = oxygen.physics.body.attach(_G.test_node, {
    body_type = "kinematic"
  })
  if handle == nil then error("body.attach failed") end

  -- set_linear_velocity argument boundaries
  local ok4, err4 = pcall(function()
    handle:set_linear_velocity()
  end)
  if ok4 then error("set_linear_velocity should reject missing vector") end

  local ok5, err5 = pcall(function()
    handle:set_linear_velocity("scalar_not_vector")
  end)
  if ok5 then error("set_linear_velocity should reject string") end
end
)lua" },
    .chunk_name = ScriptChunkName { "physics_body_method_boundaries" },
  });
  ASSERT_TRUE(hook_result.ok) << hook_result.message;

  RunSceneMutationPhase(
    module, *physics_module_, observer_ptr<engine::FrameContext> { &context_ });
  RunGameplayPhase(
    module, *physics_module_, observer_ptr<engine::FrameContext> { &context_ });
  if (context_.HasErrors()) {
    const auto errors = context_.GetErrors();
    FAIL() << (errors.empty() ? std::string("unknown scripting error")
                              : errors.front().message);
  }
}

//! A number that makes no sense is an error that names the function, and
//! nothing has changed.
NOLINT_TEST_F(PhysicsBodyBindingsTest, NumbersThatMakeNoSenseAreErrors)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  SetupTestContext();

  const auto hook_result = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
local crate
function on_scene_mutation()
  crate = oxygen.scene:create("Crate")
end

local function refuses(name, call, ...)
  local ok, message = pcall(call, ...)
  assert(not ok, name .. " accepts it")
  assert(string.find(message, name, 1, true), message)
end

function on_gameplay()
  local nan, inf = 0 / 0, 1 / 0
  local body = oxygen.physics.body
  local bad = { vector.create(nan, 0, 0), vector.create(0, inf, 0),
    vector.create(0, 0, 1e38) }

  for _, settings in ipairs({
    { mass_kg = -5 }, { mass_kg = nan }, { linear_damping = -1 },
    { gravity_factor = inf },
    { shape = { type = "sphere", radius = nan } },
    { shape = { type = "capsule", half_height = -1 } },
    { shape = { type = "box", extents = bad[1] } },
    { shape = { type = "box", half_extents = vector.create(1, -1, 1) } },
    { shape = { type = "plane", normal = bad[2] } },
  }) do
    refuses("attach", body.attach, crate, settings)
  end
  assert(body.get(crate) == nil)

  local handle = body.attach(crate, { body_type = "dynamic", mass_kg = 5 })
  assert(handle ~= nil)
  for _, value in ipairs(bad) do
    for _, name in ipairs({ "set_linear_velocity", "set_angular_velocity",
      "add_force", "add_impulse", "add_torque" }) do
      refuses(name, handle[name], handle, value)
    end
  end
  assert(handle:get_linear_velocity() == vector.create(0, 0, 0))
end
)lua" },
    .chunk_name = ScriptChunkName { "physics_body_numbers" },
  });
  ASSERT_TRUE(hook_result.ok) << hook_result.message;

  RunSceneMutationPhase(module, *physics_module_, observer_ptr { &context_ });
  RunGameplayPhase(module, *physics_module_, observer_ptr { &context_ });
  for (const auto& error : context_.GetErrors()) {
    ADD_FAILURE() << error.message;
  }
}

} // namespace oxygen::scripting::test
