//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "ScriptingModule_slot_helpers.h"
#include <fmt/format.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Content/ResourceKey.h>
#include <Oxygen/Content/test/Fakes/StubAssetLoader.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/Asset.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Data/ScriptResource.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Scripting/test/ScriptingModule_test_fixture.h>
#include <Oxygen/Serio/ByteBuffer.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scripting::test {

namespace {

  namespace pak = data::pak::scripting;

  //! Has scripts in memory, each with its bytecode.
  class ScriptLoader final : public content::testing::StubAssetLoader {
  public:
    //! A script without a text has no code.
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters): both are texts.
    auto Add(const std::string_view name, const std::string_view source,
      const data::ScriptParameters& declarations) -> std::string
    {
      const auto key
        = data::AssetKey::FromVirtualPath(fmt::format("/Game/{}", name));
      auto desc = pak::ScriptAssetDesc {};
      if (!source.empty()) {
        desc.bytecode_resource_index = data::ResourceReferenceIndex { 0U };
        codes_.push_back(Compile(source));
        places_.emplace(key, codes_.size());
      }
      scripts_.emplace(
        key, std::make_shared<data::ScriptAsset>(key, desc, declarations));
      return data::to_string(key);
    }

    using StubAssetLoader::GetScriptAsset;
    auto GetScriptAsset(const data::AssetKey& key)
      -> std::shared_ptr<data::ScriptAsset> override
    {
      const auto found = scripts_.find(key);
      return found != scripts_.end() ? found->second : nullptr;
    }

    auto MakeScriptResourceKeyForAsset(
      const data::Asset& asset, const data::ResourceReferenceIndex /*index*/)
      -> std::optional<content::ResourceKey> override
    {
      const auto found = places_.find(asset.GetAssetKey());
      return found != places_.end()
        ? std::optional { content::ResourceKey { found->second } }
        : std::nullopt;
    }

    auto GetScriptResource(const content::ResourceKey key)
      -> std::shared_ptr<data::ScriptResource> override
    {
      return codes_.at(key.get() - 1U);
    }

  private:
    [[nodiscard]] auto Compile(const std::string_view source) const
      -> std::shared_ptr<data::ScriptResource>
    {
      const auto code
        = CompileSlotBytecode(source, SlotTestHash(1000U + codes_.size()));
      EXPECT_NE(code, nullptr);
      auto desc = pak::ScriptResourceDesc {};
      desc.language = pak::ScriptLanguage::kLuau;
      desc.encoding = pak::ScriptEncoding::kBytecode;
      return std::make_shared<data::ScriptResource>(desc,
        serio::ByteBuffer::CopyOf(std::as_bytes(std::span(code->BytesView())))
          .value());
    }

    std::unordered_map<data::AssetKey, std::shared_ptr<data::ScriptAsset>>
      scripts_;
    //! Where the code of a script is, from 1 on.
    std::unordered_map<data::AssetKey, std::uint64_t> places_;
    std::vector<std::shared_ptr<data::ScriptResource>> codes_;
  };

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
  oxygen.events.on("shout", function() self.heard += 1 end)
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

  //! `steps` has one function for each frame.
  constexpr auto kPrelude = std::string_view { R"lua(
_G.log, _G.frame = {}, 0
function refuses(expected, call)
  local ok, message = pcall(call)
  assert(not ok, "accepted, but should say: " .. expected)
  assert(string.find(message, expected, 1, true),
    "should say '" .. expected .. "', and says '" .. message .. "'")
end
function on_gameplay()
  _G.frame += 1
  _G.bot = _G.bot or oxygen.scene:query("Bot"):first()
  _G.tower = _G.tower or oxygen.scene:query("Tower"):first()
  local step = _G.steps[_G.frame]
  if step then
    step()
  end
end
)lua" };

  class SceneScriptsTest : public ScriptingModuleTest {
  protected:
    auto SetUp() -> void override
    {
      const auto declarations = data::ScriptParameters {
        { "frames", 3 },
        { "color", Vec3 { 0.0F, 0.0F, 1.0F } },
        { "strength", 0.5F },
        { "by", data::ScriptNodeParam {} },
      };
      const auto frozen = loader_.Add("frozen.oscript", kFrozen, declarations);
      const auto broken = loader_.Add("broken.oscript", {}, {});
      FakeEngine().SetAssetLoader(
        observer_ptr<content::IAssetLoader> { &loader_ });
      FakeEngine().AddModule(module_);
      ASSERT_TRUE(AttachModule(module_));
      static_cast<void>(module_.AddDiagnosticHandler(
        [this](const ScriptDiagnostic& diagnostic) -> void {
          diagnostics_.push_back(diagnostic);
        }));
      Execute(kPrelude);
      Execute(fmt::format("_G.frozen, _G.broken = '{}', '{}'", frozen, broken));
      ASSERT_TRUE(scene_->CreateNode("Bot").IsAlive());
      ASSERT_TRUE(scene_->CreateNode("Tower").IsAlive());
    }

    auto Execute(const std::string_view source) -> void
    {
      const auto result = module_.ExecuteScript(ScriptExecutionRequest {
        .source_text = ScriptSourceText { source },
        .chunk_name = ScriptChunkName { "test" },
      });
      EXPECT_TRUE(result.ok) << result.message;
    }

    //! Plays so many frames, as the engine does.
    auto Play(const int frames) -> void
    {
      auto loop = co::testing::TestEventLoop {};
      for (auto i = 0; i < frames; ++i) {
        auto frame = engine::FrameContext {};
        frame.SetScene(observer_ptr { scene_.get() });
        const auto context = observer_ptr { &frame };
        module_.OnFrameStart(context);
        frame.SetCurrentPhase(core::PhaseId::kGameplay, Tag::Get());
        co::Run(loop, module_.OnGameplay(context));
        frame.SetCurrentPhase(core::PhaseId::kSceneMutation, Tag::Get());
        co::Run(loop, module_.OnSceneMutation(context));
        scene_->SyncObservers();
        module_.OnFrameEnd(context);
        for (const auto& error : frame.GetErrors()) {
          errors_.push_back(error.message);
        }
      }
    }

    [[nodiscard]] auto Errors() const -> const std::vector<std::string>&
    {
      return errors_;
    }
    [[nodiscard]] auto Diagnostics() const
      -> const std::vector<ScriptDiagnostic>&
    {
      return diagnostics_;
    }

  private:
    ScriptLoader loader_;
    ScriptingModule module_ { MakeModule() };
    std::shared_ptr<scene::Scene> scene_
      = std::make_shared<scene::Scene>("harbour");
    std::vector<std::string> errors_;
    std::vector<ScriptDiagnostic> diagnostics_;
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
local function shout() oxygen.events.emit("shout") end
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
    Play(3);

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
