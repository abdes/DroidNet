//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <string_view>

#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/test/PlayedScene_test_fixture.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scripting::test {

namespace {

  using ::testing::HasSubstr;
  using ::testing::IsEmpty;
  using ::testing::SizeIs;

  //! It can be hit, and falls.
  constexpr auto kHealth = std::string_view { R"lua(
local Health = oxygen.script {
  state = {
    health = oxygen.param.float { default = 5 },
    enemy = oxygen.param.node {},
  },
  hears = { hit = {
    harm = oxygen.param.float {},
    by = oxygen.param.string { default = "a spark" },
    from = oxygen.param.node {},
  } },
  says = { fallen = { worth = oxygen.param.int {} } },
}
function Health:on_start()
  table.insert(log, self.node.name .. " starts")
end
function Health:on_hit(hit, at)
  table.insert(log, self.node.name .. " hit at " .. at.name .. " by " .. hit.by)
  self.state.health -= hit.harm
  self.state.enemy = hit.from
  if self.state.health <= 0 then
    self:say("fallen", { worth = 12 })
  end
end
return Health
)lua" };

  //! It can be hit, too, and fails when the harm is great.
  constexpr auto kArmor = std::string_view { R"lua(
local Armor = oxygen.script {
  hears = { hit = {
    harm = oxygen.param.float {},
    by = oxygen.param.string { default = "a spark" },
    from = oxygen.param.node {},
  } },
}
function Armor:on_hit(hit)
  assert(hit.harm < 100, "too much")
  table.insert(log, "armor")
end
return Armor
)lua" };

  //! It has a health of its own.
  constexpr auto kCrate = std::string_view { R"lua(
local Crate = oxygen.script {
  state = { health = oxygen.param.float { default = 1 } },
}
return Crate
)lua" };

  //! A ship carries a bot, whose head is a node of its own. A tower stands
  //! beside it.
  class MessagesTest : public PlayedSceneTest {
  protected:
    auto SetUp() -> void override
    {
      PlayedSceneTest::SetUp();
      AddScript("health", kHealth);
      AddScript("armor", kArmor);
      AddScript("crate", kCrate);
      auto bot = GetScene().GetRootNodes().front();
      auto ship = GetScene().CreateNode("Ship");
      ASSERT_TRUE(GetScene().ReparentNode(bot, ship));
      ASSERT_TRUE(GetScene().CreateChildNode(bot, "Head").has_value());
      Execute(R"lua(
function on_frame_start()
  _G.ship = _G.ship or oxygen.scene:query("Ship"):first()
  _G.bot = _G.bot or oxygen.scene:query("Ship/Bot"):first()
  _G.head = _G.head or oxygen.scene:query("Ship/Bot/Head"):first()
end
function logged(expected)
  local actual = table.concat(log, ",")
  assert(actual == expected, actual)
  table.clear(log)
end
)lua");
    }

    auto PlayAndExpectNoErrors(const int frames) -> void
    {
      Play(frames);
      EXPECT_THAT(Errors(), IsEmpty());
      EXPECT_THAT(Diagnostics(), IsEmpty());
    }
  };

  //! The nearest node upwards hears it, and all of its scripts do, in their
  //! order. Who carries the bot is not hurt, and neither is the tower.
  NOLINT_TEST_F(MessagesTest, NearestUpwardsHearsWhatItIsTold)
  {
    Execute(R"lua(
_G.steps = { function()
  assert(ship:add_script(health))
  assert(tower:add_script(health))
  assert(bot:add_script(health))
  assert(bot:add_script(armor, { execution_order = -1 }))
end, function() end, function()
  table.clear(log)
  assert(head:tell("hit", { harm = 2, from = tower }))
  logged("")
  assert(bot.state.health == 5, "it is heard after the hooks")
end, function()
  logged("armor,Bot hit at Head by a spark")
  assert(bot.state.health == 3 and bot.state.enemy == tower)
  assert(ship.state.health == 5 and tower.state.health == 5)
  assert(ship:tell("hit", { harm = 1, by = "a wave", from = tower }))
end, function()
  logged("Ship hit at Ship by a wave")
end }
)lua");
    PlayAndExpectNoErrors(5);
  }

  //! A tree has no script, and a bot that is gone hears nothing.
  NOLINT_TEST_F(MessagesTest, NobodyHearsIsNoMistake)
  {
    Execute(R"lua(
_G.steps = { function()
  bot:add_script(health)
end, function()
  assert(tower:tell("hit", { harm = 2, from = bot }) == false)
  assert(tower.state.health == nil)
end }
function on_scene_mutation()
  if frame == 2 then
    oxygen.scene:destroy(bot)
    assert(bot:tell("hit", { harm = 2, from = tower }) == false)
    assert(bot.state.health == nil)
  end
end
)lua");
    PlayAndExpectNoErrors(3);
  }

  //! A message for a script that has just been added waits until it has
  //! started.
  NOLINT_TEST_F(MessagesTest, MessageWaitsForAScriptThatStarts)
  {
    Execute(R"lua(
_G.steps = { function()
  bot:add_script(health)
  assert(bot:tell("hit", { harm = 1, from = tower }))
end, function()
  logged("")
end, function()
  logged("Bot starts,Bot hit at Bot by a spark")
end }
)lua");
    PlayAndExpectNoErrors(3);
  }

  //! What a thing says is heard by those who listen to it, to what contains it,
  //! and to the scene; also when it is destroyed at once.
  NOLINT_TEST_F(MessagesTest, AllUpwardsHearWhatAThingSays)
  {
    Execute(R"lua(
local function hears(who)
  return function(fallen, node)
    table.insert(log, who .. fallen.worth .. tostring(node == bot))
    assert(not pcall(function() fallen.worth = 1 end), "it can only be read")
  end
end
_G.steps = { function()
  bot:add_script(health)
  bot:on("fallen", hears("bot"))
  bot:once("fallen", hears("once"))
  ship:on("fallen", hears("ship"))
  oxygen.scene:on("fallen", hears("scene"))
  tower:on("fallen", hears("tower"))
end, function() end, function()
  table.clear(log)
  bot:tell("hit", { harm = 9, from = tower })
end }
function on_scene_mutation()
  if frame == 3 and bot:is_alive() then
    oxygen.scene:destroy(bot)
  end
end
)lua");
    PlayAndExpectNoErrors(4);
    Execute(R"lua(
assert(log[1] == "Bot hit at Bot by a spark", log[1])
local heard = table.concat(log, ",", 2)
assert(heard == "bot12false,once12false,ship12false,scene12false", heard)
)lua");
  }

  //! A change is told once for each phase, with the last value. The same value
  //! again is no change.
  NOLINT_TEST_F(MessagesTest, ChangeIsToldOnceForEachPhase)
  {
    Execute(R"lua(
_G.steps = { function()
  bot:add_script(health)
  bot:on_change("health", function(value, node)
    table.insert(log, value .. node.name)
  end)
end, function() end, function()
  table.clear(log)
  for _ = 1, 3 do bot:tell("hit", { harm = 1, from = tower }) end
end, function()
  table.remove(log, 1); table.remove(log, 1); table.remove(log, 1)
  bot:tell("hit", { harm = 0, from = tower })
end, function()
  logged("2Bot,Bot hit at Bot by a spark")
end, function()
  logged("")
end }
)lua");
    PlayAndExpectNoErrors(6);
  }

  //! Only the script itself changes its state, and only to what it declares.
  //! The names are computed, or the checker would have found them before.
  NOLINT_TEST_F(MessagesTest, StateIsGuarded)
  {
    AddScript("guarded", R"lua(
local Guarded = oxygen.script {
  state = { health = oxygen.param.int { default = 3 }, name = oxygen.param.string {} },
}
function Guarded:on_start()
  local helth, fallen = "helth", "fallen"
  refuses("self.state: 'helth' is not a state that the script declares. Did you mean 'health'?",
    function() self.state[helth] = 1 end)
  refuses("Did you mean 'health'?", function() return self.state[helth] end)
  refuses("self.state: 'health' must be a whole number", function() self.state.health = 1.5 end)
  refuses("self.state: 'name' must be a string", function() self.state.name = 5 end)
  refuses("self:say: 'fallen' is not in what the script says", function() self:say(fallen) end)
  self.state.health = 4
  local seen = {}
  for name, value in self.state do seen[name] = value end
  assert(seen.health == 4 and seen.name == "")
  _G.has_checked = true
end
return Guarded
)lua");
    Execute(R"lua(
_G.steps = { function()
  bot:add_script(guarded)
  assert(bot.state.health == 3, "it is there before the script starts")
end, function() end, function()
  assert(has_checked and bot.state.health == 4)
  refuses("can only be changed by the script that declares it",
    function() bot.state.health = 9 end)
  for name, value in bot.state do table.insert(log, name .. value) end
  assert(#log == 2)
end }
)lua");
    PlayAndExpectNoErrors(3);
  }

  //! A wrong message is a mistake of the sender, and nobody is told.
  NOLINT_TEST_F(MessagesTest, WrongMessageIsRefused)
  {
    Execute(R"lua(
_G.steps = { function() bot:add_script(health) end, function() end, function()
  table.clear(log)
  refuses("SceneNode:tell: 'values.harm' must be given with 'hit'",
    function() bot:tell("hit", { from = tower }) end)
  refuses("SceneNode:tell: 'values.harm' must be a number",
    function() bot:tell("hit", { harm = "much", from = tower }) end)
  refuses("'values.hram' is not a value of 'hit'. Did you mean 'harm'?",
    function() bot:tell("hit", { hram = 3, from = tower }) end)
  refuses("'phase' is not a phase in which scripts run",
    function() bot:tell("hit", { harm = 3, from = tower }, { phase = "later" }) end)
end, function() logged("") end }
)lua");
    PlayAndExpectNoErrors(4);
  }

  //! What a tower can hit is found by what scripts declare.
  NOLINT_TEST_F(MessagesTest, ThingsAreFoundByWhatTheyDeclare)
  {
    Execute(R"lua(
_G.steps = { function()
  bot:add_script(health)
  tower:add_script(crate)
  local all = oxygen.scene:query("**")
  assert(all:hearing("hit"):count() == 1 and all:hearing("hit"):first() == bot)
  assert(all:with_state("health"):count() == 2)
  assert(all:with_state("health"):hearing("hit"):count() == 1)
  assert(not all:scope(tower):hearing("hit"):any())
  assert(head:nearest_with("health") == bot and tower:nearest_with("enemy") == nil)
end }
)lua");
    PlayAndExpectNoErrors(1);
  }

  //! A name that no script declares is reported once, with the one that may be
  //! meant. One that a script declares is not, whoever is told.
  NOLINT_TEST_F(MessagesTest, NameThatNobodyDeclaresIsReportedOnce)
  {
    Execute(R"lua(
_G.steps = { function()
  bot:add_script(health)
  for _ = 1, 3 do
    bot:tell("hti", { harm = 1 })
    tower:tell("hit", { harm = 1 })
    bot:on("falen", function() end)
    local _ = bot.state.helth
  end
end }
)lua");
    Play(1);

    EXPECT_THAT(Errors(), IsEmpty());
    ASSERT_THAT(Diagnostics(), SizeIs(3));
    for (const auto& diagnostic : Diagnostics()) {
      EXPECT_EQ(diagnostic.code, DiagnosticCode::kUnknownDeclaredName);
      EXPECT_EQ(diagnostic.severity, DiagnosticSeverity::kWarning);
    }
    const auto& first = Diagnostics().front();
    EXPECT_THAT(first.message, HasSubstr("no script of the game hears `hti`"));
    if (!first.help) {
      FAIL() << "it does not say what may be meant";
    }
    EXPECT_THAT(first.help->message, HasSubstr("`hit`"));
  }

  //! A state belongs to one script of a node. The second one does not start,
  //! and the first one goes on.
  NOLINT_TEST_F(MessagesTest, SecondScriptWithTheSameStateDoesNotStart)
  {
    Execute(R"lua(
_G.steps = { function()
  bot:add_script(health)
  bot:add_script(crate)
end, function()
  bot:tell("hit", { harm = 1, from = tower })
end, function()
  assert(bot.state.health == 4)
end }
)lua");
    Play(3);

    ASSERT_THAT(Diagnostics(), SizeIs(1));
    const auto& diagnostic = Diagnostics().front();
    EXPECT_EQ(diagnostic.code, DiagnosticCode::kStateDeclaredTwice);
    EXPECT_THAT(diagnostic.message, HasSubstr("health"));
    if (!diagnostic.slot) {
      FAIL() << "the diagnostic names no slot";
    }
    EXPECT_EQ(diagnostic.slot->slot_index, 1U);
  }

  //! A bot that is switched off is not hit, also not later. It still shows how
  //! it is, and still stands between the hit and the ship.
  NOLINT_TEST_F(MessagesTest, SwitchedOffIsNotTold)
  {
    Execute(R"lua(
local script
_G.steps = { function()
  script = bot:add_script(health)
  ship:add_script(health)
end, function() end, function()
  table.clear(log)
  script.enabled = false
  assert(bot:tell("hit", { harm = 1, from = tower }))
end, function()
  assert(bot.state.health == 5 and ship.state.health == 5)
  script.enabled = true
end, function()
  logged("")
end }
)lua");
    PlayAndExpectNoErrors(5);
  }

  //! A function that fails stops its script, and the others go on. Its state is
  //! gone with it.
  NOLINT_TEST_F(MessagesTest, FailureStopsOnlyWhoWasTold)
  {
    AddScript("fragile", R"lua(
local Fragile = oxygen.script {
  state = { glass = oxygen.param.bool { default = true } },
  hears = { hit = { harm = oxygen.param.float {}, by = oxygen.param.string {},
    from = oxygen.param.node {} } },
}
function Fragile:on_hit(hit) error("it breaks") end
return Fragile
)lua");
    Execute(R"lua(
_G.steps = { function()
  bot:add_script(fragile, { execution_order = -5 })
  bot:add_script(health)
end, function()
  assert(bot.state.glass)
  bot:tell("hit", { harm = 1, by = "a stone", from = tower })
end, function()
  assert(bot.state.glass == nil and bot.state.health == 4)
  _G.has_looked = true
end }
)lua");
    Play(3);

    ASSERT_THAT(Diagnostics(), SizeIs(1));
    EXPECT_THAT(Diagnostics().front().message, HasSubstr("it breaks"));
    if (!Diagnostics().front().slot) {
      FAIL() << "the diagnostic names no slot";
    }
    EXPECT_EQ(Diagnostics().front().slot->hook, "on_hit");
    Execute("assert(has_looked)");
  }

  //! When the program ends, scripts can still say goodbye. Nobody hears it.
  NOLINT_TEST_F(MessagesTest, GoodbyeAtTheEndIsHeardByNobody)
  {
    AddScript("polite", R"lua(
local Polite = oxygen.script {
  state = { is_there = oxygen.param.bool { default = true } },
  hears = { bye = {} },
  says = { gone = {} },
}
function Polite:on_bye() end
function Polite:on_destroy()
  self.node:tell("bye")
  self.node:tell("bey")
  self:say("gone")
  self.state.is_there = false
  self.node:on("gone", function() end)
  local _ = self.node.state.is_here
  refuses("not allowed", function() self.node:add_script(armor) end)
end
return Polite
)lua");
    Execute("_G.steps = { function() bot:add_script(polite) end }");
    PlayAndExpectNoErrors(3);

    End();

    for (const auto& diagnostic : Diagnostics()) {
      ADD_FAILURE() << FormatSummary(diagnostic);
    }
  }

  //! Bots that come and go leave nothing behind.
  NOLINT_TEST_F(MessagesTest, NothingStaysOfThingsThatAreGone)
  {
    Execute(R"lua(
_G.steps = { function() bot:add_script(health) end }
function on_scene_mutation()
  if frame > 1 then
    for _ = 1, 20 do
      local one = oxygen.scene:create("One")
      _G.last = one:on("fallen", function() end)
      _G.count = (_G.count or 0) + 1
      oxygen.scene:destroy(one)
    end
  end
end
)lua");
    PlayAndExpectNoErrors(12);
    // They are swept when there are many, so the last ones can remain.
    Execute(R"lua(
assert(count == 220)
local left = oxygen.events.test_listeners("fallen")
assert(left < 70, left)
)lua");
  }

} // namespace

} // namespace oxygen::scripting::test
