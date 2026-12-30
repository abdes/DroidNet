//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "ScriptingModule_slot_helpers.h"
#include <fmt/format.h>
#include <lua.h>
#include <lualib.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/test/Fakes/StubAssetLoader.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Scripting/ScriptExecutable.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/Bindings/Contracts/IScriptBindingPack.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Scripting/test/ScriptingModule_test_fixture.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scripting::test {

namespace {

  //! Records `oxygen.events.test_probe(text)` calls in C++, so hooks that run
  //! after the Lua state closes are still observable.
  class ProbeBindingPack final
    : public bindings::contracts::IScriptBindingPack {
  public:
    explicit ProbeBindingPack(std::shared_ptr<std::vector<std::string>> log)
      : log_(std::move(log))
    {
    }

    [[nodiscard]] auto Name() const noexcept -> std::string_view override
    {
      return "test.instance-probe";
    }

    [[nodiscard]] auto Register(
      const bindings::contracts::ScriptBindingPackContext& context) const
      -> bool override
    {
      auto* state = context.lua_state;
      lua_getref(state, context.runtime_env_ref);
      lua_getfield(state, -1, "oxygen");
      lua_getfield(state, -1, "events");
      lua_pushlightuserdata(state, log_.get());
      lua_pushcclosure(state, Probe, "test.probe", 1);
      lua_setfield(state, -2, "test_probe");
      lua_pop(state, 3);
      return true;
    }

  private:
    static auto Probe(lua_State* state) -> int
    {
      auto* log = static_cast<std::vector<std::string>*>(
        lua_touserdata(state, lua_upvalueindex(1)));
      log->emplace_back(luaL_checkstring(state, 1));
      return 0;
    }

    std::shared_ptr<std::vector<std::string>> log_;
  };

  auto FloatDeclaration(const std::string_view key, const float value)
    -> data::ScriptParameters::value_type
  {
    return { std::string { key }, value };
  }

  // Distinct content hashes keep each test's executables apart.
  const auto kShutdownHash = SlotTestHash(5);
  const auto kFailedStartHash = SlotTestHash(6);
  const auto kPlainTableHash = SlotTestHash(7);
  const auto kSessionEndHash = SlotTestHash(8);
  const auto kSessionDiagnosticHash = SlotTestHash(9);
  const auto kLoadCallbackHash = SlotTestHash(10);
  const auto kLoadListenerHash = SlotTestHash(11);
  const auto kLoadErrorHash = SlotTestHash(12);
  const auto kLoadEndedHash = SlotTestHash(13);

  //! A script that probes its lifecycle and listener ownership.
  constexpr std::string_view kLifecycleScript = R"lua(
local script = oxygen.script {}
function script.on_start(self)
  oxygen.events.test_probe("start")
  oxygen.events.on("frame.start", function() end, { phase = "frame_start" })
end
function script.on_gameplay(self, _dt)
  oxygen.events.test_probe("gameplay")
end
function script.on_destroy(self)
  oxygen.events.test_probe("destroy")
end
return script
)lua";

  class ScriptInstanceTest : public ScriptingModuleTest {
  protected:
    auto AttachWithProbe(ScriptingModule& module) -> void
    {
      ASSERT_TRUE(
        AttachModuleWith(module, std::make_shared<ProbeBindingPack>(log_),
          std::make_shared<EmitForTestsPack>()));
    }

    [[nodiscard]] auto Log() const -> const std::vector<std::string>&
    {
      return *log_;
    }

    auto ClearLog() -> void { log_->clear(); }

    static auto ExpectLua(ScriptingModule& module, const std::string& source)
      -> void
    {
      const auto result = module.ExecuteScript(ScriptExecutionRequest {
        .source_text = ScriptSourceText { source },
        .chunk_name = ScriptChunkName { "verify" },
      });
      EXPECT_TRUE(result.ok) << result.message;
    }

  private:
    std::shared_ptr<std::vector<std::string>> log_
      = std::make_shared<std::vector<std::string>>();
  };

  //! Holds the material loads that scripts ask for until the test ends them.
  class PendingLoader final : public content::testing::StubAssetLoader {
  public:
    using StubAssetLoader::StartLoadMaterialAsset;

    void StartLoadMaterialAsset(
      const data::AssetKey& /*key*/, MaterialCallback on_complete) override
    {
      pending_.push_back(std::move(on_complete));
    }

    auto FinishLoads() -> void
    {
      for (auto& on_complete : std::exchange(pending_, {})) {
        on_complete(nullptr);
      }
    }

  private:
    std::vector<MaterialCallback> pending_;
  };

  //! Runs the frame start, the rules of one tick and the gameplay of a frame.
  auto RunGameplayFrame(ScriptingModule& module, engine::FrameContext& frame)
    -> void
  {
    co::testing::TestEventLoop loop;
    module.OnFrameStart(observer_ptr { &frame });
    co::Run(loop, module.OnFixedSimulation(observer_ptr { &frame }));
    co::Run(loop, module.OnGameplay(observer_ptr { &frame }));
  }

  //! Adds a ready slot with the given order and `tag` override to `node`.
  auto AddTaggedSlot(scene::SceneNode& node, const int32_t execution_order,
    const std::string& tag,
    const std::shared_ptr<const ScriptExecutable>& executable) -> bool
  {
    if (!node.HasScripting() && !node.AttachScripting()) {
      return false;
    }
    auto scripting = node.GetScripting();
    if (!scripting.AddSlot(MakeScriptAsset(), execution_order)) {
      return false;
    }
    const auto& slot = scripting.Slots().back();
    return scripting.SetParameter(slot, "tag", data::ScriptParam { tag })
      && scripting.MarkSlotReady(scripting.Slots().back(), executable);
  }

} // namespace

//! Instances start before the rules of any of them, and every hook runs by
//! execution order, then the older node, then slot position.
NOLINT_TEST_F(ScriptInstanceTest, HooksRunInExecutionNodeAndSlotOrder)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  const auto executable = CompileSlotExecutable(R"lua(
local script = oxygen.script {
  params = { tag = oxygen.param.string {} },
}
local function log(what, self)
  table.insert(_G.__log, what .. ":" .. self.params.tag)
end
function script.on_start(self) log("start", self) end
function script.on_fixed_simulation(self, _dt) log("fixed", self) end
function script.on_fixed_scene_mutation(self, _dt) log("nodes", self) end
function script.on_gameplay(self, _dt) log("gameplay", self) end
function script.on_scene_mutation(self, _dt) log("mutation", self) end
return script
)lua",
    SlotTestHash(1));
  ASSERT_NE(executable, nullptr);
  auto scene = std::make_shared<scene::Scene>("order");
  auto first = scene->CreateNode("first");
  auto second = scene->CreateNode("second");
  ASSERT_TRUE(AddTaggedSlot(first, 5, "late", executable));
  ASSERT_TRUE(AddTaggedSlot(second, 0, "second", executable));
  ASSERT_TRUE(AddTaggedSlot(first, 0, "first", executable));
  ExpectLua(module, "_G.__log = {}");

  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  for (int i = 0; i < 2; ++i) {
    RunSlotHooks(module, frame);
  }

  EXPECT_FALSE(frame.HasErrors());
  ExpectLua(module, R"lua(
local expected = table.concat({
  "start:first", "start:second", "start:late",
  "fixed:first", "fixed:second", "fixed:late",
  "nodes:first", "nodes:second", "nodes:late",
  "gameplay:first", "gameplay:second", "gameplay:late",
  "mutation:first", "mutation:second", "mutation:late",
  "fixed:first", "fixed:second", "fixed:late",
  "nodes:first", "nodes:second", "nodes:late",
  "gameplay:first", "gameplay:second", "gameplay:late",
  "mutation:first", "mutation:second", "mutation:late",
}, ",")
local actual = table.concat(_G.__log, ",")
assert(actual == expected, actual)
)lua");
}

//! A new node can take the place of an old one in memory. Its script still
//! runs after those of the nodes that were there before.
NOLINT_TEST_F(ScriptInstanceTest, OlderNodesComeFirst)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  const auto executable = CompileSlotExecutable(R"lua(
local script = oxygen.script {
  params = { tag = oxygen.param.string {} },
}
function script.on_fixed_simulation(self, _dt)
  table.insert(_G.__log, self.params.tag)
end
return script
)lua",
    SlotTestHash(7));
  ASSERT_NE(executable, nullptr);
  auto scene = std::make_shared<scene::Scene>("age");
  auto spark = scene->CreateNode("spark");
  auto old = scene->CreateNode("old");
  ASSERT_TRUE(scene->DestroyNode(spark));
  auto young = scene->CreateNode("young");
  ASSERT_LT(young.GetHandle().Index(), old.GetHandle().Index());
  ASSERT_TRUE(AddTaggedSlot(young, 0, "young", executable));
  ASSERT_TRUE(AddTaggedSlot(old, 0, "old", executable));
  ExpectLua(module, "_G.__log = {}");

  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  RunSlotHooks(module, frame);

  EXPECT_FALSE(frame.HasErrors());
  ExpectLua(module, R"lua(
local actual = table.concat(_G.__log, ",")
assert(actual == "old,young", actual)
)lua");
}

//! The show seeds its dice once, and draws over many frames, to make the same
//! wood each time. The ticks in between do not change what it draws.
NOLINT_TEST_F(ScriptInstanceTest, SeedOfTheShowLasts)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  const auto executable = CompileSlotExecutable(R"lua(
local script = oxygen.script {
  params = { tag = oxygen.param.string {} },
}
function script.on_fixed_simulation(_self, _dt)
  math.random()
end
function script.on_gameplay(_self, _dt)
  if #_G.__trees == 0 then
    math.randomseed(7)
  end
  table.insert(_G.__trees, math.random(1000000))
end
return script
)lua",
    SlotTestHash(9));
  ASSERT_NE(executable, nullptr);
  auto scene = std::make_shared<scene::Scene>("wood");
  auto node = scene->CreateNode("node");
  ASSERT_TRUE(AddTaggedSlot(node, 0, "a", executable));

  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  co::testing::TestEventLoop loop;
  const auto make_wood = [&](const int ticks_in_a_frame) -> void {
    ExpectLua(module, "_G.__other, _G.__trees = _G.__trees, {}");
    for (auto i = 0; i < 4; ++i) {
      for (auto tick = 0; tick < ticks_in_a_frame; ++tick) {
        co::Run(loop, module.OnFixedSimulation(observer_ptr { &frame }));
        co::Run(loop, module.OnFixedSceneMutation(observer_ptr { &frame }));
      }
      co::Run(loop, module.OnGameplay(observer_ptr { &frame }));
    }
  };
  make_wood(1);
  make_wood(3);

  EXPECT_FALSE(frame.HasErrors());
  ExpectLua(module, R"lua(
assert(#_G.__trees == 4 and #_G.__other == 4)
for i = 1, 4 do assert(_G.__trees[i] == _G.__other[i], "tree " .. i) end
assert(_G.__trees[1] ~= _G.__trees[2])
)lua");
}

//! What a script can throw, and what it cannot, is as in every Luau program.
NOLINT_TEST_F(ScriptInstanceTest, DiceTakeAndGiveWhatLuauDoes)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  ExpectLua(module, R"lua(
local seen = {}
for _ = 1, 1000 do
  local part, three, below = math.random(), math.random(3), math.random(-2, 0)
  assert(part >= 0 and part < 1)
  assert(three >= 1 and three <= 3 and three % 1 == 0)
  assert(below >= -2 and below <= 0 and below % 1 == 0)
  seen[three], seen[below] = true, true
end
for each = -2, 3 do assert(seen[each], each) end
assert(math.random(-2147483648, 2147483647) % 1 == 0)
assert(not pcall(math.random, 0) and not pcall(math.random, 2, 1))
assert(not pcall(math.random, 1, 2, 3))
)lua");
}

//! The rules throw the same dice in the same tick, however many the show has
//! thrown before.
NOLINT_TEST_F(ScriptInstanceTest, ShowDoesNotChangeTheDiceOfTheRules)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  const auto executable = CompileSlotExecutable(R"lua(
local script = oxygen.script {
  params = { tag = oxygen.param.string {} },
}
function script.on_fixed_simulation(_self, _dt)
  table.insert(_G.__rules, math.random())
end
function script.on_fixed_scene_mutation(_self, _dt)
  table.insert(_G.__rules, math.random(1000000))
end
function script.on_gameplay(_self, _dt)
  for _ = 1, _G.__sparks do
    table.insert(_G.__show, math.random())
  end
end
return script
)lua",
    SlotTestHash(8));
  ASSERT_NE(executable, nullptr);
  auto scene = std::make_shared<scene::Scene>("dice");
  auto node = scene->CreateNode("node");
  ASSERT_TRUE(AddTaggedSlot(node, 0, "a", executable));
  ExpectLua(module, "_G.__rules, _G.__show = {}, {}");

  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  const auto play = [&](const std::uint64_t seed, const int sparks) -> void {
    ExpectLua(module, fmt::format("_G.__sparks = {}", sparks));
    frame.SetTick({ .number = 1U, .random_seed = seed }, Tag::Get());
    RunSlotHooks(module, frame);
  };
  play(7U, 1);
  play(7U, 20);
  play(7U, 0);
  play(8U, 1);

  EXPECT_FALSE(frame.HasErrors());
  ExpectLua(module, R"lua(
local rules, show = _G.__rules, _G.__show
assert(#rules == 8 and #show == 22)
assert(rules[1] == rules[3] and rules[1] == rules[5], "the same tick")
assert(rules[2] == rules[4] and rules[2] == rules[6], "the same tick")
assert(rules[1] ~= rules[7] and rules[2] ~= rules[8], "another tick")
assert(show[1] ~= show[2], "the show goes on")
)lua");
}

//! A script begins with a tick, however many pictures come before it, and has
//! no other hook until then.
NOLINT_TEST_F(ScriptInstanceTest, ScriptBeginsInTheRulesOfATick)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  const auto executable = CompileSlotExecutable(R"lua(
local script = oxygen.script {
  params = { tag = oxygen.param.string {} },
}
function script.on_start(_self) table.insert(_G.__log, "start") end
function script.on_fixed_simulation(_self, _dt) table.insert(_G.__log, "rules") end
function script.on_gameplay(_self, _dt) table.insert(_G.__log, "show") end
return script
)lua",
    SlotTestHash(3));
  ASSERT_NE(executable, nullptr);
  auto scene = std::make_shared<scene::Scene>("begin");
  auto node = scene->CreateNode("node");
  ASSERT_TRUE(AddTaggedSlot(node, 0, "a", executable));
  ExpectLua(module, "_G.__log = {}");

  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  co::testing::TestEventLoop loop;
  co::Run(loop, module.OnGameplay(observer_ptr { &frame }));
  co::Run(loop, module.OnGameplay(observer_ptr { &frame }));
  RunSlotHooks(module, frame);

  EXPECT_FALSE(frame.HasErrors());
  ExpectLua(module, R"lua(
local actual = table.concat(_G.__log, ",")
assert(actual == "start,rules,show", actual)
)lua");
}

//! A tower decides in the rules to fire, and the bullet is there in the same
//! tick. In the rules themselves, no node can be made.
NOLINT_TEST_F(ScriptInstanceTest, NodeIsMadeInTheTickInWhichItWasDecided)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  const auto executable = CompileSlotExecutable(R"lua(
local script = oxygen.script {
  params = { tag = oxygen.param.string {} },
}
function script.on_fixed_simulation(self, _dt)
  self.is_firing = true
  assert(not pcall(function() oxygen.scene:create("too early") end))
end
function script.on_fixed_scene_mutation(self, dt)
  assert(self.is_firing and dt > 0)
  _G.__bullet = oxygen.scene:create("bullet")
end
return script
)lua",
    SlotTestHash(6));
  ASSERT_NE(executable, nullptr);
  auto scene = std::make_shared<scene::Scene>("tower");
  auto node = scene->CreateNode("tower");
  ASSERT_TRUE(AddTaggedSlot(node, 0, "a", executable));

  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  co::testing::TestEventLoop loop;
  co::Run(loop, module.OnFixedSimulation(observer_ptr { &frame }));
  co::Run(loop, module.OnFixedSceneMutation(observer_ptr { &frame }));

  EXPECT_FALSE(frame.HasErrors())
    << (frame.HasErrors() ? frame.GetErrors().front().message : "");
  ExpectLua(module, "assert(_G.__bullet:is_alive())");
}

//! Removing a script leaves the other ones of its node running: they are not
//! started again, and miss no hook.
NOLINT_TEST_F(ScriptInstanceTest, RemovedScriptLeavesTheOthersRunning)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  const auto executable = CompileSlotExecutable(R"lua(
local script = oxygen.script {
  params = { tag = oxygen.param.string {} },
}
local function log(what, self)
  table.insert(_G.__log, what .. ":" .. self.params.tag)
end
function script.on_start(self) log("start", self) end
function script.on_gameplay(self, _dt) log("gameplay", self) end
function script.on_destroy(self) log("destroy", self) end
return script
)lua",
    SlotTestHash(2));
  ASSERT_NE(executable, nullptr);
  auto scene = std::make_shared<scene::Scene>("remove-first");
  auto node = scene->CreateNode("node");
  ASSERT_TRUE(AddTaggedSlot(node, 0, "a", executable));
  ASSERT_TRUE(AddTaggedSlot(node, 0, "b", executable));
  ASSERT_TRUE(AddTaggedSlot(node, 0, "c", executable));
  ExpectLua(module, "_G.__log = {}");
  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  RunGameplayFrame(module, frame);
  scene->SyncObservers();

  auto scripting = node.GetScripting();
  ASSERT_TRUE(scripting.RemoveSlot(scripting.Slots().front()));
  RunGameplayFrame(module, frame); // Before the scene has reported it.
  scene->SyncObservers();
  RunGameplayFrame(module, frame);

  EXPECT_FALSE(frame.HasErrors());
  ExpectLua(module, R"lua(
local expected = table.concat({
  "start:a", "start:b", "start:c",
  "gameplay:a", "gameplay:b", "gameplay:c",
  "gameplay:b", "gameplay:c",
  "destroy:a",
  "gameplay:b", "gameplay:c",
}, ",")
local actual = table.concat(_G.__log, ",")
assert(actual == expected, actual)
)lua");
}

//! `self` carries the owning node and read-only effective parameters, and
//! methods resolve on the script table.
NOLINT_TEST_F(ScriptInstanceTest, SelfCarriesNodeAndReadOnlyParameters)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  const auto executable = CompileSlotExecutable(R"lua(
local script = oxygen.script {
  params = {
    speed = oxygen.param.float { default = 1.5 },
    target = oxygen.param.asset { kind = "material" },
  },
}
function script:describe()
  return self.node.name
end
function script.on_start(self)
  assert(self:describe() == "script-node", "self.node is not the owner")
  assert(self.params.speed == 1.5, "declared default missing")
  assert(self.params.target == "01234567-89ab-cdef-0123-456789abcdef",
    "asset override is not its key")
  assert(not pcall(function() self.params.speed = 2 end),
    "self.params is writable")
  assert(self.script.node == self.node and self.script.params.speed == 1.5)
  self.started = true
end
function script.on_gameplay(self, _dt)
  assert(self.started, "instance state was not kept")
  _G.__self_checked = true
end
return script
)lua",
    SlotTestHash(2));
  ASSERT_NE(executable, nullptr);
  const auto declarations
    = data::ScriptParameters { FloatDeclaration("speed", 1.5F) };
  auto scene = std::make_shared<scene::Scene>("self");
  auto node = scene->CreateNode("script-node");
  ASSERT_TRUE(node.AttachScripting());
  auto scripting = node.GetScripting();
  ASSERT_TRUE(scripting.AddSlot(MakeScriptAsset(declarations)));
  const auto target
    = data::AssetKey::FromString("01234567-89ab-cdef-0123-456789abcdef");
  ASSERT_TRUE(target.has_value());
  ASSERT_TRUE(scripting.SetParameter(scripting.Slots().front(), "target",
    data::ScriptParam { data::ScriptAssetParam {
      .key = target.value(),
      .asset_type = data::AssetType::kMaterial,
    } }));
  ASSERT_TRUE(scripting.MarkSlotReady(scripting.Slots().front(), executable));

  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  RunSlotHooks(module, frame);

  EXPECT_FALSE(frame.HasErrors());
  ExpectLua(module, "assert(_G.__self_checked == true)");
}

//! A potion makes the runner faster while it runs. The script of the runner
//! reads the new speed the next time, and has not started again.
NOLINT_TEST_F(ScriptInstanceTest, ChangedParameterReachesTheRunningScript)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  const auto runner_code = CompileSlotExecutable(R"lua(
local script = oxygen.script {
  params = { speed = oxygen.param.float { default = 1 } },
}
function script.on_start(self)
  _G.__runner = self.node
  table.insert(_G.__log, "start")
end
function script.on_gameplay(self, _dt)
  local listed = 0
  for name, value in self.params do
    assert(name == "speed" and value == self.params.speed, "wrong listing")
    listed += 1
  end
  assert(listed == 1, "the listing misses a parameter")
  table.insert(_G.__log, tostring(self.params.speed))
end
return script
)lua",
    SlotTestHash(4));
  const auto potion_code = CompileSlotExecutable(R"lua(
local script = oxygen.script {}
function script.on_scene_mutation(_self, _dt)
  _G.__runner:scripts()[1].params.speed = 3
end
return script
)lua",
    SlotTestHash(5));
  ASSERT_NE(runner_code, nullptr);
  ASSERT_NE(potion_code, nullptr);
  auto scene = std::make_shared<scene::Scene>("potion");
  auto runner = scene->CreateNode("runner");
  auto potion = scene->CreateNode("potion");
  const auto declarations
    = data::ScriptParameters { FloatDeclaration("speed", 1.0F) };
  for (const auto& [node, asset, code] : {
         std::tuple { &runner, MakeScriptAsset(declarations), runner_code },
         std::tuple { &potion, MakeScriptAsset(), potion_code },
       }) {
    ASSERT_TRUE(node->AttachScripting());
    auto scripting = node->GetScripting();
    ASSERT_TRUE(scripting.AddSlot(asset));
    ASSERT_TRUE(scripting.MarkSlotReady(scripting.Slots().front(), code));
  }
  ExpectLua(module, "_G.__log = {}");

  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  RunSlotHooks(module, frame);
  scene->SyncObservers();
  RunSlotHooks(module, frame);

  EXPECT_FALSE(frame.HasErrors());
  ExpectLua(module, R"lua(
local actual = table.concat(_G.__log, ",")
assert(actual == "start,1,3", actual)
)lua");
}

//! A node parameter is the scene node it is bound to, and nil when unbound.
NOLINT_TEST_F(ScriptInstanceTest, NodeParameterIsItsBoundNode)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  const auto executable = CompileSlotExecutable(R"lua(
local script = oxygen.script {
  params = {
    target = oxygen.param.node {},
    unbound = oxygen.param.node {},
  },
}
function script.on_start(self)
  assert(self.params.target.name == "target-node",
    "the node parameter is not its bound node")
  assert(self.params.unbound == nil, "an unbound node parameter is not nil")
  _G.__node_checked = true
end
return script
)lua",
    SlotTestHash(3));
  ASSERT_NE(executable, nullptr);
  auto scene = std::make_shared<scene::Scene>("nodes");
  auto node = scene->CreateNode("script-node");
  const auto target = scene->CreateNode("target-node");
  ASSERT_TRUE(node.AttachScripting());
  auto scripting = node.GetScripting();
  ASSERT_TRUE(scripting.AddSlot(MakeScriptAsset()));
  const auto& slot = scripting.Slots().front();
  for (const auto* name : { "target", "unbound" }) {
    ASSERT_TRUE(scripting.SetParameter(slot, name,
      data::ScriptParam { data::ScriptNodeParam { .node_index = 1U } }));
  }
  ASSERT_TRUE(scripting.BindNodeParameter(slot, "target", target));
  ASSERT_TRUE(scripting.MarkSlotReady(scripting.Slots().front(), executable));

  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  RunSlotHooks(module, frame);

  EXPECT_FALSE(frame.HasErrors());
  ExpectLua(module, "assert(_G.__node_checked == true)");
}

//! A started instance gets on_destroy when it ends by any route, and its
//! listeners are released afterwards.
NOLINT_TEST_F(ScriptInstanceTest, StartedInstanceEndsWithOnDestroy)
{
  enum class End : uint8_t {
    kSlotRemoved,
    kNodeDestroyed,
    kSceneChanged,
    kExecutableChanged,
  };
  for (const auto end : {
         End::kSlotRemoved,
         End::kNodeDestroyed,
         End::kSceneChanged,
         End::kExecutableChanged,
       }) {
    TRACE_GCHECK_F(
      [&] {
        auto module = MakeModule();
        AttachWithProbe(module);
        auto scene = MakeSceneWithExecutableSlot(
          "destroy", CompileSlotExecutable(kLifecycleScript, SlotTestHash(3)));
        ASSERT_NE(scene, nullptr);
        engine::FrameContext frame;
        frame.SetScene(observer_ptr { scene.get() });
        RunSlotHooks(module, frame);
        // Deliver the slot's activation, as a frame's observer sync would.
        scene->SyncObservers();

        auto node = scene->GetRootNodes().front();
        auto scripting = node.GetScripting();
        auto other_scene = std::make_shared<scene::Scene>("other");
        switch (end) {
        case End::kSlotRemoved:
          ASSERT_TRUE(scripting.RemoveSlot(scripting.Slots().front()));
          scene->SyncObservers();
          break;
        case End::kNodeDestroyed:
          ASSERT_TRUE(scene->DestroyNode(node));
          scene->SyncObservers();
          break;
        case End::kSceneChanged:
          frame.SetScene(observer_ptr { other_scene.get() });
          RunSlotHooks(module, frame);
          break;
        case End::kExecutableChanged:
          ASSERT_TRUE(scripting.MarkSlotReady(scripting.Slots().front(),
            CompileSlotExecutable(
              std::string(kLifecycleScript) + "-- changed\n",
              SlotTestHash(4))));
          scene->SyncObservers();
          break;
        }

        EXPECT_FALSE(frame.HasErrors());
        EXPECT_THAT(
          Log(), ::testing::ElementsAre("start", "gameplay", "destroy"));
        ExpectLua(
          module, "assert(oxygen.events.listener_count('frame.start') == 0)");
        module.OnShutdown();
        ClearLog();
      }(),
      static_cast<int>(end));
  }
}

//! Module shutdown ends started instances.
NOLINT_TEST_F(ScriptInstanceTest, ShutdownEndsStartedInstances)
{
  auto module = MakeModule();
  AttachWithProbe(module);
  auto scene = MakeSceneWithExecutableSlot(
    "shutdown", CompileSlotExecutable(kLifecycleScript, kShutdownHash));
  ASSERT_NE(scene, nullptr);
  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  RunSlotHooks(module, frame);

  module.OnShutdown();

  EXPECT_THAT(Log(), ::testing::ElementsAre("start", "gameplay", "destroy"));
}

//! An instance whose on_start fails is faulted: it gets no further hooks and
//! no on_destroy.
NOLINT_TEST_F(ScriptInstanceTest, FailedStartGetsNoFurtherHooks)
{
  auto module = MakeModule();
  AttachWithProbe(module);
  auto scene = MakeSceneWithExecutableSlot("failed-start",
    CompileSlotExecutable(R"lua(
local script = oxygen.script {}
function script.on_start(self) error("start failed") end
function script.on_gameplay(self, _dt) oxygen.events.test_probe("gameplay") end
function script.on_destroy(self) oxygen.events.test_probe("destroy") end
return script
)lua",
      kFailedStartHash));
  ASSERT_NE(scene, nullptr);
  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  RunSlotHooks(module, frame);
  scene->SyncObservers();
  RunSlotHooks(module, frame);
  auto node = scene->GetRootNodes().front();
  auto scripting = node.GetScripting();
  ASSERT_TRUE(scripting.RemoveSlot(scripting.Slots().front()));
  scene->SyncObservers();

  ASSERT_EQ(frame.GetErrors().size(), 1U);
  EXPECT_NE(
    frame.GetErrors().front().message.find("on_start"), std::string::npos);
  EXPECT_TRUE(Log().empty());
}

//! A chunk must return the table made by `oxygen.script`.
NOLINT_TEST_F(ScriptInstanceTest, ChunkMustReturnScriptTable)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  auto scene = MakeSceneWithExecutableSlot("plain-table",
    CompileSlotExecutable(
      "return { on_gameplay = function() _G.__ran = true end }",
      kPlainTableHash));
  ASSERT_NE(scene, nullptr);
  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  RunSlotHooks(module, frame);

  ASSERT_EQ(frame.GetErrors().size(), 1U);
  EXPECT_NE(
    frame.GetErrors().front().message.find("oxygen.script"), std::string::npos);
  ExpectLua(module, "assert(_G.__ran == nil)");
}

//! Ending a play session ends every started instance while its node is
//! still reachable.
NOLINT_TEST_F(ScriptInstanceTest, SessionEndEndsInstancesWithNodeReachable)
{
  auto module = MakeModule();
  AttachWithProbe(module);
  auto scene = MakeSceneWithExecutableSlot("session-end",
    CompileSlotExecutable(R"lua(
local script = oxygen.script {}
function script.on_start(self) oxygen.events.test_probe("start") end
function script.on_destroy(self)
  oxygen.events.test_probe(self.node:is_alive() and "destroy" or "dead")
end
return script
)lua",
      kSessionEndHash));
  ASSERT_NE(scene, nullptr);
  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  RunSlotHooks(module, frame);

  module.OnSessionEnd(observer_ptr<IAsyncEngine> { &FakeEngine() });

  EXPECT_FALSE(frame.HasErrors());
  EXPECT_THAT(Log(), ::testing::ElementsAre("start", "destroy"));
}

//! A script global set in one session is gone in the next.
NOLINT_TEST_F(ScriptInstanceTest, SessionEndClearsScriptGlobals)
{
  auto module = MakeModule();
  ASSERT_TRUE(AttachModule(module));
  ExpectLua(module, "_G.__session_value = 42");

  module.OnSessionEnd(observer_ptr<IAsyncEngine> { &FakeEngine() });

  ExpectLua(module, "assert(_G.__session_value == nil)");
}

//! Diagnostic handlers and binding packs survive the end of a session.
NOLINT_TEST_F(ScriptInstanceTest, DiagnosticHandlersSurviveSessionEnd)
{
  auto module = MakeModule();
  AttachWithProbe(module);
  int diagnostics = 0;
  const auto handler = module.AddDiagnosticHandler(
    [&diagnostics](
      const ScriptDiagnostic& /*diagnostic*/) -> void { ++diagnostics; });
  module.OnSessionEnd(observer_ptr<IAsyncEngine> { &FakeEngine() });
  auto scene = MakeSceneWithExecutableSlot("session-diagnostic",
    CompileSlotExecutable(R"lua(
local script = oxygen.script {}
function script.on_start(self)
  oxygen.events.test_probe("start")
  error("second session failure")
end
return script
)lua",
      kSessionDiagnosticHash));
  ASSERT_NE(scene, nullptr);
  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });

  RunSlotHooks(module, frame);

  EXPECT_EQ(diagnostics, 1);
  EXPECT_THAT(Log(), ::testing::ElementsAre("start"));
  EXPECT_TRUE(module.RemoveDiagnosticHandler(handler));
}

//! What a script asked to load is handed over in gameplay, after the hooks,
//! where the script finds the scene and the time.
NOLINT_TEST_F(ScriptInstanceTest, LoadedAssetIsHandedOverInGameplay)
{
  auto loader = PendingLoader {};
  auto module = MakeModule();
  AttachWithProbe(module);
  FakeEngine().AddModule(module);
  FakeEngine().SetAssetLoader(observer_ptr { &loader });
  auto scene = MakeSceneWithExecutableSlot("load-callback",
    CompileSlotExecutable(R"lua(
local script = oxygen.script {}
function script.on_start(self)
  oxygen.assets.load_material_async("01234567-89ab-cdef-0123-456789abcdef",
    function()
      assert(oxygen.time.delta_seconds ~= nil)
      assert(oxygen.scene:query("script-node"):first() ~= nil, "no scene")
      oxygen.events.test_probe("loaded")
    end)
end
function script.on_gameplay(self, _dt) oxygen.events.test_probe("gameplay") end
return script
)lua",
      kLoadCallbackHash));
  ASSERT_NE(scene, nullptr);
  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  RunGameplayFrame(module, frame);

  loader.FinishLoads();
  RunGameplayFrame(module, frame);

  EXPECT_FALSE(frame.HasErrors());
  EXPECT_THAT(Log(), ::testing::ElementsAre("gameplay", "gameplay", "loaded"));
}

//! A listener that is made in the function of a load belongs to the instance
//! that asked for the load: when it fails, only this instance stops, and the
//! module is not to blame.
NOLINT_TEST_F(ScriptInstanceTest, FailingListenerOfALoadStopsItsInstanceOnly)
{
  auto loader = PendingLoader {};
  auto module = MakeModule();
  AttachWithProbe(module);
  FakeEngine().AddModule(module);
  FakeEngine().SetAssetLoader(observer_ptr { &loader });
  auto scene = MakeSceneWithExecutableSlot("load-listener",
    CompileSlotExecutable(R"lua(
local script = oxygen.script {}
function script.on_start(self)
  oxygen.assets.load_material_async("01234567-89ab-cdef-0123-456789abcdef",
    function()
      oxygen.events.on("app.probe", function() error("listener failed") end,
        { phase = "gameplay" })
    end)
end
function script.on_gameplay(self, _dt)
  oxygen.events.test_probe("gameplay")
  oxygen.events.test_emit("app.probe")
end
return script
)lua",
      kLoadListenerHash));
  ASSERT_NE(scene, nullptr);
  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  RunGameplayFrame(module, frame);

  loader.FinishLoads();
  RunGameplayFrame(module, frame);
  RunGameplayFrame(module, frame);

  const auto errors = frame.GetErrors();
  ASSERT_EQ(errors.size(), 1U);
  EXPECT_EQ(errors.front().kind, engine::FrameErrorKind::kContentFailure);
  EXPECT_THAT(Log(), ::testing::ElementsAre("gameplay", "gameplay"));
}

//! An error in the function of a load is a diagnostic of its instance, which
//! gets no further hooks.
NOLINT_TEST_F(ScriptInstanceTest, ErrorInALoadCallbackStopsItsInstance)
{
  auto loader = PendingLoader {};
  auto module = MakeModule();
  AttachWithProbe(module);
  FakeEngine().AddModule(module);
  FakeEngine().SetAssetLoader(observer_ptr { &loader });
  auto diagnostics = std::vector<ScriptDiagnostic> {};
  static_cast<void>(module.AddDiagnosticHandler(
    [&diagnostics](const ScriptDiagnostic& diagnostic) -> void {
      diagnostics.push_back(diagnostic);
    }));
  auto scene = MakeSceneWithExecutableSlot("load-error",
    CompileSlotExecutable(R"lua(
local script = oxygen.script {}
function script.on_start(self)
  oxygen.assets.load_material_async("01234567-89ab-cdef-0123-456789abcdef",
    function() error("callback failed") end)
end
function script.on_gameplay(self, _dt) oxygen.events.test_probe("gameplay") end
return script
)lua",
      kLoadErrorHash));
  ASSERT_NE(scene, nullptr);
  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  RunGameplayFrame(module, frame);

  loader.FinishLoads();
  RunGameplayFrame(module, frame);
  RunGameplayFrame(module, frame);

  ASSERT_EQ(diagnostics.size(), 1U);
  const auto& slot = diagnostics.front().slot;
  ASSERT_HAS_VALUE(slot);
  EXPECT_EQ(slot->node, "script-node");
  EXPECT_THAT(Log(), ::testing::ElementsAre("gameplay", "gameplay"));
}

//! The function of a load goes with its instance.
NOLINT_TEST_F(ScriptInstanceTest, EndedInstanceHearsNoLoad)
{
  auto loader = PendingLoader {};
  auto module = MakeModule();
  AttachWithProbe(module);
  FakeEngine().AddModule(module);
  FakeEngine().SetAssetLoader(observer_ptr { &loader });
  auto scene = MakeSceneWithExecutableSlot("load-ended",
    CompileSlotExecutable(R"lua(
local script = oxygen.script {}
function script.on_start(self)
  oxygen.assets.load_material_async("01234567-89ab-cdef-0123-456789abcdef",
    function() oxygen.events.test_probe("loaded") end)
end
return script
)lua",
      kLoadEndedHash));
  ASSERT_NE(scene, nullptr);
  engine::FrameContext frame;
  frame.SetScene(observer_ptr { scene.get() });
  RunGameplayFrame(module, frame);
  auto node = scene->GetRootNodes().front();
  auto scripting = node.GetScripting();
  ASSERT_TRUE(scripting.RemoveSlot(scripting.Slots().front()));
  scene->SyncObservers();

  loader.FinishLoads();
  RunGameplayFrame(module, frame);

  EXPECT_FALSE(frame.HasErrors());
  EXPECT_TRUE(Log().empty());
}

} // namespace oxygen::scripting::test
