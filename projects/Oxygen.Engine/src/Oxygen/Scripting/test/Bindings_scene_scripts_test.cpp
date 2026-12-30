//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <string_view>

#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/test/PlayedScene_test_fixture.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scripting::test {

namespace {

  //! A thing is frozen for some frames.
  constexpr auto kFrozen = std::string_view { R"lua(
local Frozen = oxygen.script {
  params = {
    frames = oxygen.param.int { default = 3 },
    color = oxygen.param.vec3 { default = { 0, 0, 1 } },
    strength = oxygen.param.float { default = 0.5 },
    by = oxygen.param.node {},
  },
}
function Frozen:on_start()
  self.left = self.params.frames
  table.insert(_G.log, "start " .. self.left)
  self.heard = 0
  oxygen.events.on("app.shout", function() self.heard += 1 end)
end
function Frozen:on_gameplay()
  self.left -= 1
  table.insert(_G.log, "left " .. self.left .. " heard " .. self.heard)
  if self.left <= 0 then
    assert(self.script:remove() and not self.script:is_alive())
    table.insert(_G.log, "finished")
  end
end
function Frozen:on_destroy()
  table.insert(_G.log, "destroy " .. self.params.frames)
end
return Frozen
)lua" };

  class SceneScriptsTest : public PlayedSceneTest {
  protected:
    auto SetUp() -> void override
    {
      PlayedSceneTest::SetUp();
      AddScript("frozen", kFrozen);
      AddScript("broken", {});
    }
  };

  using ::testing::IsEmpty;

  //! A tower freezes a bot for two frames. The script takes itself off.
  NOLINT_TEST_F(SceneScriptsTest, AddedScriptRunsUntilItIsRemoved)
  {
    Execute(R"lua(
_G.steps = {
  function()
    local added = assert(bot:add_script(frozen, { params = { frames = 2 } }))
    assert(added:is_alive() and #bot:scripts(frozen) == 1)
    table.insert(log, "added")
  end,
}
)lua");
    Play(5);

    EXPECT_THAT(Errors(), IsEmpty());
    Execute(R"lua(
local expected = "added,start 2,left 1 heard 0,left 0 heard 0,finished,destroy 2"
local actual = table.concat(log, ",")
assert(actual == expected, actual)
assert(#bot:scripts() == 0)
)lua");
  }

  //! A second tower asks whether the bot is frozen already.
  NOLINT_TEST_F(SceneScriptsTest, ScriptsOfANodeCanBeFound)
  {
    Execute(R"lua(
_G.steps = { function()
  assert(#bot:scripts() == 0 and #bot:scripts(frozen) == 0)
  local first = assert(bot:add_script(frozen, { execution_order = -4 }))
  local second = assert(bot:add_script(frozen, { enabled = false }))
  local all = bot:scripts()
  assert(#all == 2 and all[1] == first and all[2] == second and first ~= second)
  assert(#bot:scripts(frozen) == 2 and #bot:scripts(broken) == 0)
  assert(({ [first] = "found" })[bot:scripts()[1]] == "found")
  assert(first.node == bot and first.asset == frozen)
  assert(first.execution_order == -4 and second.execution_order == 0)
  assert(first.enabled and not second.enabled)
  assert(#tower:scripts() == 0, "each node has its own")

  assert(first:remove() and not first:remove())
  assert(not first:is_alive() and second:is_alive())
  assert(first.node == nil and first.asset == nil and first.enabled == nil)
  assert(first.params == nil and first.execution_order == nil)
  first.enabled = false -- it is gone, and nothing happens
  assert(bot:scripts()[1] == second)

  refuses("asset", function() bot:scripts("frozen") end)
  refuses("asset", function() bot:scripts(5) end)
  refuses("execution_order", function() first.execution_order = 1 end)
end }
)lua");
    Play(1);

    EXPECT_THAT(Errors(), IsEmpty());
  }

  //! Either everything is right, or nothing is added.
  NOLINT_TEST_F(SceneScriptsTest, MistakeAddsNothing)
  {
    Execute(R"lua(
_G.steps = { function()
  local function adds(settings)
    return function() bot:add_script(frozen, settings) end
  end
  refuses("'params.frame' is not a parameter of the script. Did you mean 'frames'?",
    adds { params = { frame = 2 } })
  refuses("'params.frames' must be a whole number", adds { params = { frames = 2.5 } })
  refuses("'params.frames' must be a whole number", adds { params = { frames = "2" } })
  refuses("'params.color' must be a vector", adds { params = { color = { 1, 2 } } })
  refuses("'params.by' must be a SceneNode", adds { params = { by = "Tower" } })
  refuses("params", adds { params = 5 })
  refuses("order", adds { order = 5 })
  assert(#bot:scripts() == 0)

  local added, why = bot:add_script("01234567-89ab-cdef-0123-456789abcdef")
  assert(added == nil and why == "the script is not loaded", why)
  refuses("must be a script or its reference",
    function() bot:add_script("frozen") end)
  assert(#bot:scripts() == 0)
end }
)lua");
    Play(1);

    EXPECT_THAT(Errors(), IsEmpty());
  }

  //! A potion changes a script that runs, which reads the values later.
  NOLINT_TEST_F(SceneScriptsTest, ParametersAreReadAndSet)
  {
    Execute(R"lua(
_G.steps = { function()
  local script = assert(bot:add_script(frozen, { params = {
    color = { 1, 0.5, 0 }, by = tower,
  } }))
  local params = script.params
  assert(params.frames == 3 and params.strength == 0.5, "the usual values")
  assert(params.color == vector.create(1, 0.5, 0) and params.by == tower)

  params.frames, params.strength = 7, 2
  params.color, params.by = vector.one, bot
  assert(params.frames == 7 and params.strength == 2)
  assert(params.color == vector.one and script.params.by == bot)
  params.frames, params.by = nil, nil
  assert(params.frames == 3 and params.by == nil, "the usual values again")

  local names = 0
  for name, value in params do
    names += 1
    assert(value == params[name])
  end
  assert(names == 3, "one of the four has no value")

  refuses("NodeScript.params: 'frame' is not a parameter of the script. Did you mean 'frames'?",
    function() return params.frame end)
  refuses("'frame' is not a parameter", function() params.frame = 1 end)
  refuses("'frames' must be a whole number", function() params.frames = true end)
  refuses("'strength' must be a number", function() params.strength = "much" end)
  refuses("params", function() script.params = {} end)

  script:remove()
  params.frames = 1 -- it is gone, and nothing happens
end }
)lua");
    Play(1);

    EXPECT_THAT(Errors(), IsEmpty());
  }

  //! A cutscene stops everybody. They go on where they were, and have heard
  //! nothing in between.
  NOLINT_TEST_F(SceneScriptsTest, SwitchedOffHearsNothingAndForgetsNothing)
  {
    Execute(R"lua(
local script
local function shout() oxygen.events.test_emit("app.shout") end
_G.steps = {
  function() script = bot:add_script(frozen, { params = { frames = 9 } }) end,
  shout,
  function() script.enabled = false; shout() end,
  shout,
  function() script.enabled = true; shout() end,
  function() end,
  function() script.enabled = false; script:remove() end,
}
)lua");
    Play(8);

    EXPECT_THAT(Errors(), IsEmpty());
    Execute(R"lua(
local expected = "start 9,left 8 heard 0,left 7 heard 1,left 6 heard 2,destroy 9"
local actual = table.concat(log, ",")
assert(actual == expected, actual)
)lua");
  }

  //! What is off from the beginning starts later, and is told only then.
  NOLINT_TEST_F(SceneScriptsTest, StartsWhenItIsSwitchedOn)
  {
    Execute(R"lua(
local script
_G.steps = {
  function() script = bot:add_script(frozen, { enabled = false }) end,
  function() end,
  function() assert(#log == 0); script.enabled = true end,
}
)lua");
    // It begins with the tick after that.
    Play(4);

    EXPECT_THAT(Errors(), IsEmpty());
    Execute(R"lua(assert(log[1] == "start 3", log[1]))lua");
  }

  //! One script without code is reported, and disturbs nobody.
  NOLINT_TEST_F(SceneScriptsTest, ScriptWithoutCodeIsReported)
  {
    Execute(R"lua(
_G.steps = { function()
  assert(bot:add_script(broken):is_alive())
  assert(bot:add_script(frozen))
end }
)lua");
    Play(2);

    EXPECT_THAT(Errors(), IsEmpty());
    ASSERT_EQ(Diagnostics().size(), 1U);
    const auto& diagnostic = Diagnostics().front();
    EXPECT_EQ(diagnostic.code, DiagnosticCode::kAttachFailed);
    if (!diagnostic.slot) {
      FAIL() << "the diagnostic names no slot";
    }
    EXPECT_EQ(diagnostic.slot->node, "Bot");
    EXPECT_EQ(diagnostic.slot->slot_index, 0U);
    Execute(R"lua(assert(log[1] == "start 3", "the other one runs"))lua");
  }

  //! A script is no node: it can be added while the game decides, and not
  //! before.
  NOLINT_TEST_F(SceneScriptsTest, ChangesNeedTheirPhase)
  {
    Execute(R"lua(
_G.steps = { function() _G.script = bot:add_script(frozen) end }
function on_frame_start()
  if script then
    refuses("not allowed in frame_start", function() script.enabled = false end)
    refuses("not allowed in frame_start", function() script.params.frames = 1 end)
    refuses("not allowed in frame_start", function() script:remove() end)
    refuses("not allowed in frame_start", function() bot:add_script(frozen) end)
    assert(script.enabled and script.params.frames == 3 and #bot:scripts() == 1)
    _G.has_looked = true
  end
end
)lua");
    Play(2);

    EXPECT_THAT(Errors(), IsEmpty());
    Execute("assert(has_looked)");
  }

} // namespace

} // namespace oxygen::scripting::test
