//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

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
#include <Oxygen/Core/Phase.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/Asset.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Data/ScriptResource.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scripting/Analysis/ScriptAnalyzer.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Scripting/test/ScriptingModule_test_fixture.h>
#include <Oxygen/Serio/ByteBuffer.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scripting::test {

//! Has scripts in memory, each with its bytecode.
class ScriptLoader final : public content::testing::StubAssetLoader {
public:
  //! Adds a script with what it declares, and gives its reference. One
  //! without a text has no code.
  auto Add(const std::string_view name, const std::string_view source)
    -> std::string
  {
    const auto analysis = ScriptAnalyzer {}.Analyze({
      .source_name = name,
      .source = std::as_bytes(std::span(source)),
      .level = AnalysisLevel::kDeclarations,
      .type_definitions = {},
    });
    for (const auto& problem : analysis.diagnostics) {
      ADD_FAILURE() << FormatSummary(problem);
    }
    const auto key
      = data::AssetKey::FromVirtualPath(fmt::format("/Game/{}", name));
    auto desc = data::pak::scripting::ScriptAssetDesc {};
    if (!source.empty()) {
      desc.bytecode_resource_index = data::ResourceReferenceIndex { 0U };
      codes_.push_back(Compile(source));
      places_.emplace(key, codes_.size());
    }
    scripts_.emplace(
      key, std::make_shared<data::ScriptAsset>(key, desc, analysis.Declared()));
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
    auto desc = data::pak::scripting::ScriptResourceDesc {};
    desc.language = data::pak::scripting::ScriptLanguage::kLuau;
    desc.encoding = data::pak::scripting::ScriptEncoding::kBytecode;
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

//! `steps` has one function for each frame.
inline constexpr auto kPrelude = std::string_view { R"lua(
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

class PlayedSceneTest : public ScriptingModuleTest {
protected:
  auto SetUp() -> void override
  {
    FakeEngine().SetAssetLoader(
      observer_ptr<content::IAssetLoader> { &loader_ });
    FakeEngine().AddModule(module_);
    ASSERT_TRUE(AttachModuleThatEmits(module_));
    static_cast<void>(module_.AddDiagnosticHandler(
      [this](const ScriptDiagnostic& diagnostic) -> void {
        diagnostics_.push_back(diagnostic);
      }));
    Execute(kPrelude);
    ASSERT_TRUE(scene_->CreateNode("Bot").IsAlive());
    ASSERT_TRUE(scene_->CreateNode("Tower").IsAlive());
  }

  //! Adds a script, and makes its reference the global of this name.
  auto AddScript(const std::string_view name, const std::string_view source)
    -> void
  {
    const auto reference = loader_.Add(fmt::format("{}.oscript", name), source);
    Execute(fmt::format("_G.{} = '{}'", name, reference));
  }

  auto Execute(const std::string_view source) -> void
  {
    const auto result = module_.ExecuteScript(ScriptExecutionRequest {
      .source_text = ScriptSourceText { source },
      .chunk_name = ScriptChunkName { "test" },
    });
    EXPECT_TRUE(result.ok) << result.message;
  }

  //! Plays so many frames with one tick each, as the engine does.
  auto Play(const int frames) -> void
  {
    auto loop = co::testing::TestEventLoop {};
    for (auto i = 0; i < frames; ++i) {
      auto frame = engine::FrameContext {};
      frame.SetScene(observer_ptr { scene_.get() });
      const auto context = observer_ptr { &frame };
      module_.OnFrameStart(context);
      frame.SetCurrentPhase(core::PhaseId::kFixedSimulation, Tag::Get());
      co::Run(loop, module_.OnFixedSimulation(context));
      scene_->SyncObservers();
      frame.SetCurrentPhase(core::PhaseId::kFixedSceneMutation, Tag::Get());
      co::Run(loop, module_.OnFixedSceneMutation(context));
      scene_->SyncObservers();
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

  //! Ends the program, as the engine does.
  auto End() -> void
  {
    FakeEngine().RemoveModule(module_);
    module_.OnShutdown();
  }

  [[nodiscard]] auto GetScene() -> scene::Scene& { return *scene_; }

  //! What was reported to the engine, and what to the authors.
  [[nodiscard]] auto Errors() const -> const std::vector<std::string>&
  {
    return errors_;
  }
  [[nodiscard]] auto Diagnostics() const -> const std::vector<ScriptDiagnostic>&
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

} // namespace oxygen::scripting::test
