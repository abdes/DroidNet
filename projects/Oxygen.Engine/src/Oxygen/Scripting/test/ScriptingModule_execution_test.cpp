//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "ScriptingModule_test_fixture.h"
#include <gtest/gtest.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Scripting/Analysis/ScriptGlobals.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>

namespace oxygen::scripting::test {

NOLINT_TEST_F(ScriptingModuleTest, ExecuteScriptSucceedsForValidScript)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));

  const auto result = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
value = 41
value = value + 1
)lua" },
    .chunk_name = ScriptChunkName { "valid_script" },
  });
  EXPECT_TRUE(result.ok);
  EXPECT_EQ(result.stage, "ok");
  EXPECT_TRUE(result.message.empty());
}

NOLINT_TEST_F(ScriptingModuleTest, ExecuteScriptFailsForSyntaxError)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));

  const auto result = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
function bad_syntax(
)lua" },
    .chunk_name = ScriptChunkName { "syntax_error_script" },
  });
  EXPECT_FALSE(result.ok);
  EXPECT_EQ(result.stage, "compile_or_load");
  EXPECT_FALSE(result.message.empty());
}

NOLINT_TEST_F(
  ScriptingModuleTest, ExecuteScriptRuntimeErrorReturnsStructuredFailure)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));

  const auto result = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
error("boom from script")
)lua" },
    .chunk_name = ScriptChunkName { "runtime_error_script" },
  });
  EXPECT_FALSE(result.ok);
  EXPECT_EQ(result.stage, "runtime");
  EXPECT_NE(result.message.find("boom from script"), std::string::npos);
}

//! All scripts share the tables of the API, so none can change what another
//! one calls.
NOLINT_TEST_F(ScriptingModuleTest, NoScriptCanChangeTheApi)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));

  const auto result = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
local function refuses(expected, call)
  local ok, message = pcall(call)
  assert(not ok and string.find(message, expected, 1, true),
    "should say '" .. expected .. "', and says '" .. tostring(message) .. "'")
end
refuses("readonly", function() oxygen.math.normalize_angle_deg = print end)
refuses("readonly", function() oxygen.events.on = nil end)
refuses("readonly", function() oxygen.physics.body = nil end)
refuses("readonly", function() oxygen.conventions.world = 0 end)
refuses("readonly", function() oxygen.scene = nil end)
)lua" },
    .chunk_name = ScriptChunkName { "api_is_closed" },
  });

  EXPECT_TRUE(result.ok) << result.message;
}

//! What the type checker knows is there when a script runs.
NOLINT_TEST_F(ScriptingModuleTest, OffersEveryGlobalOfTheList)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));

  for (const auto name : kScriptGlobals) {
    const auto result = module.ExecuteScript(ScriptExecutionRequest {
      .source_text
      = ScriptSourceText { "assert(" + std::string(name) + " ~= nil)" },
      .chunk_name = ScriptChunkName { "global" },
    });
    EXPECT_TRUE(result.ok) << name;
  }
}

//! A script can make classes of its own, and cannot reach what it shares with
//! others through a metatable.
NOLINT_TEST_F(ScriptingModuleTest, MetatablesAreForTheTablesOfAScript)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));

  const auto result = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
local Crane = {}
Crane.__index = Crane
function Crane.reach(self) return self.length * 2 end
local crane = setmetatable({ length = 4 }, Crane)
assert(crane:reach() == 8 and getmetatable(crane) == Crane)
assert(typeof(oxygen.uuid.new()) == "Uuid" and typeof(1) == "number")

assert(getmetatable(oxygen.uuid.new()) == nil, "a handle shares its metatable")
assert(not getmetatable(oxygen.math) and not getmetatable(_G))
assert(not pcall(setmetatable, oxygen.math, Crane))
assert(not pcall(rawset, oxygen.math, "quat", 1))
)lua" },
    .chunk_name = ScriptChunkName { "metatables" },
  });

  EXPECT_TRUE(result.ok) << result.message;
}

NOLINT_TEST_F(ScriptingModuleTest, UnknownNameInTheApiIsAMistake)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));

  const auto result = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
local function refuses(expected, call)
  local ok, message = pcall(call)
  assert(not ok and string.find(message, expected, 1, true),
    "should say '" .. expected .. "', and says '" .. tostring(message) .. "'")
end
refuses("oxygen.math: 'mat4_tsr' is not a member of it. Did you mean 'mat4_trs'?",
  function() return oxygen.math.mat4_tsr() end)
refuses("oxygen: 'maths' is not a member of it. Did you mean 'math'?",
  function() return oxygen.maths end)
)lua" },
    .chunk_name = ScriptChunkName { "unknown_api_name" },
  });

  EXPECT_TRUE(result.ok) << result.message;
}

NOLINT_TEST_F(ScriptingModuleTest, SandboxBlocksUnsafeGlobals)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));

  const auto result = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
for _, name in { "io", "loadstring", "getfenv", "setfenv", "newproxy", "debug", "require" } do
  assert(_G[name] == nil, name .. " is out of reach")
end
assert(os.execute == nil and os.exit == nil and os.remove == nil)
)lua" },
    .chunk_name = ScriptChunkName { "sandbox_check" },
  });
  EXPECT_TRUE(result.ok);
}

NOLINT_TEST_F(
  ScriptingModuleTest, OnFrameStartHookErrorIsReportedToFrameContext)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));

  const auto hook_result = module.ExecuteScript(ScriptExecutionRequest {
    .source_text = ScriptSourceText { R"lua(
function on_frame_start()
  error("frame start failure")
end
)lua" },
    .chunk_name = ScriptChunkName { "hook_script" },
  });
  ASSERT_TRUE(hook_result.ok);

  engine::FrameContext context;
  module.OnFrameStart(observer_ptr<engine::FrameContext> { &context });
  EXPECT_TRUE(context.HasErrors());

  const auto errors = context.GetErrors();
  ASSERT_FALSE(errors.empty());
  EXPECT_NE(errors.front().message.find("on_frame_start"), std::string::npos);
  EXPECT_NE(
    errors.front().message.find("frame start failure"), std::string::npos);
}

} // namespace oxygen::scripting::test
