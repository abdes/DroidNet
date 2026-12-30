//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Content/test/Fakes/StubAssetLoader.h>
#include <Oxygen/Cooker/testing/SceneBuilder.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/Asset.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/SceneAsset.h>
#include <Oxygen/Data/SceneComposition.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Engine/Scripting/ScriptBytecodeBlob.h>
#include <Oxygen/Engine/Scripting/ScriptSourceBlob.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/Attachment/SceneScriptAttachment.h>
#include <Oxygen/Scripting/IScriptSourceResolver.h>
#include <Oxygen/Scripting/test/Fakes/FakeScriptCompilationService.h>
#include <Oxygen/Serio/ByteBuffer.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::scripting::test {

namespace {
  using data::AssetKey;
  using data::ScriptAssetParam;
  using data::ScriptNodeParam;
  using data::pak::scripting::ScriptLanguage;
  using CompileState = scene::ScriptingComponent::Slot::CompileState;
  using State = SceneScriptSlotOutcome::State;

  constexpr int32_t kExecutionOrder = 4;

  auto Key(const std::string_view path) -> AssetKey
  {
    return AssetKey::FromVirtualPath(path);
  }

  auto Param(const std::string_view key, const data::ScriptParam& value)
    -> data::ScriptParameters::value_type
  {
    return { std::string { key }, value };
  }

  //! A script asset declaring `speed` (float), `helper` (a script asset) and
  //! `target` (a node).
  auto MakeScript(const AssetKey& key) -> std::shared_ptr<data::ScriptAsset>
  {
    const auto params = data::ScriptParameters {
      Param("speed", 1.0F),
      Param("helper",
        ScriptAssetParam { .key = {}, .asset_type = data::AssetType::kScript }),
      Param("target", ScriptNodeParam {}),
    };
    return std::make_shared<data::ScriptAsset>(key,
      data::pak::scripting::ScriptAssetDesc {},
      data::ScriptDeclarations { .params = params });
  }

  //! Serves the script assets a test registers.
  class TestLoader final : public content::testing::StubAssetLoader {
  public:
    auto AddScript(const AssetKey& key) -> void
    {
      scripts_.insert_or_assign(key, MakeScript(key));
    }

    auto GetScriptAsset(const AssetKey& key, const data::Asset& /*context*/)
      -> std::shared_ptr<data::ScriptAsset> override
    {
      const auto it = scripts_.find(key);
      return it != scripts_.end() ? it->second : nullptr;
    }

  private:
    std::unordered_map<AssetKey, std::shared_ptr<data::ScriptAsset>> scripts_;
  };

  //! Resolves registered scripts to bytecode or to Luau source.
  class TestResolver final : public IScriptSourceResolver {
  public:
    auto UseBytecode(const AssetKey& key) -> void { bytecode_.push_back(key); }
    auto UseSource(const AssetKey& key) -> void { source_.push_back(key); }

    [[nodiscard]] auto Resolve(const ResolveRequest& request) const
      -> ResolveResult override
    {
      const auto key = request.asset.get().GetAssetKey();
      if (std::ranges::contains(bytecode_, key)) {
        return {
          .ok = true,
          .blob = ScriptBytecodeBlob::FromOwned({ 1, 2, 3 },
            ScriptLanguage::kLuau, {}, {}, ScriptBlobOrigin::kEmbeddedResource,
            ScriptBlobCanonicalName { "bytecode" }),
          .error_message = {},
        };
      }
      if (std::ranges::contains(source_, key)) {
        const std::string text = "return 1";
        return {
          .ok = true,
          .blob = ScriptSourceBlob::FromOwned(
            serio::ByteBuffer::CopyOf(std::as_bytes(std::span(text))).value(),
            ScriptLanguage::kLuau, {}, {}, ScriptBlobOrigin::kExternalFile,
            ScriptBlobCanonicalName { "source.luau" }),
          .error_message = {},
        };
      }
      return { .ok = false, .blob = {}, .error_message = "no source" };
    }

  private:
    std::vector<AssetKey> bytecode_;
    std::vector<AssetKey> source_;
  };

  class SceneScriptAttachmentTest : public ::testing::Test {
  protected:
    //! Builds a scene asset with three nodes and a scripting component on
    //! node 0, and creates the matching runtime nodes.
    auto MakeScene() -> std::shared_ptr<data::SceneAsset>
    {
      auto builder = cooker::testing::SceneBuilder { "Attachment" };
      const auto root = builder.Node("Root");
      builder.Node("Target", root);
      builder.Node("Other", root);
      // The composed slots are the ones a test sets; the cooked record only
      // has to be valid.
      builder.ScriptSlot(root, Key("/test/Cooked.oscript"));
      for (const auto* name : { "Root", "Target", "Other" }) {
        nodes_.push_back(scene_->CreateNode(name));
      }
      return builder.Build(Key("/test/Scene.oscene"));
    }

    //! Sets the composed slots of the scene's root node.
    auto SetSlots(std::vector<data::ComposedSlot> slots) -> void
    {
      slots_ = std::move(slots);
    }

    //! Attaches `asset` composed alone, with the slots the test set.
    auto Attach(std::shared_ptr<const data::SceneAsset> asset,
      const std::span<const scene::SceneNode> requester_nodes = {})
      -> SceneScriptAttachmentResult
    {
      auto composed = data::ComposedScene {};
      composed.occurrences.push_back({
        .scene = std::move(asset),
        .slots = slots_,
      });
      const auto attachment = SceneScriptAttachment(
        loader_, resolver_, observer_ptr { &compiler_ });
      // One occurrence: the nodes created for the scene.
      const auto nodes = std::vector<std::vector<scene::SceneNode>> { nodes_ };
      return attachment.Attach(composed, 0U, nodes, requester_nodes);
    }

    //! Applies parameter `key` of the root's slot again, from the slots the
    //! test set.
    auto ApplyAgain(std::shared_ptr<const data::SceneAsset> asset,
      const std::string_view key) -> SceneScriptAttachmentResult
    {
      auto composed = data::ComposedScene {};
      composed.occurrences.push_back({
        .scene = std::move(asset),
        .slots = slots_,
      });
      const auto attachment = SceneScriptAttachment(
        loader_, resolver_, observer_ptr { &compiler_ });
      const auto nodes = std::vector<std::vector<scene::SceneNode>> { nodes_ };
      return attachment.ApplyParameter(
        composed, 0U, nodes, {}, 0U, slots_.front().slot_id, key);
    }

    auto RootSlot() -> const scene::ScriptingComponent::Slot&
    {
      return nodes_.front().GetScripting().Slots().front();
    }

    [[nodiscard]] auto Nodes() -> std::vector<scene::SceneNode>&
    {
      return nodes_;
    }
    [[nodiscard]] auto Loader() -> TestLoader& { return loader_; }
    [[nodiscard]] auto Resolver() -> TestResolver& { return resolver_; }

  private:
    std::shared_ptr<scene::Scene> scene_
      = std::make_shared<scene::Scene>("attach");
    std::vector<scene::SceneNode> nodes_;
    std::vector<data::ComposedSlot> slots_;
    TestLoader loader_;
    TestResolver resolver_;
    FakeScriptCompilationService compiler_;
  };

  //! A slot of the root node whose parameters its own scene supplies.
  auto Slot(const AssetKey& script, data::ScriptParameters params = {})
    -> data::ComposedSlot
  {
    auto slot = data::ComposedSlot {
      .node_index = 0U,
      .script = script,
      .execution_order = kExecutionOrder,
    };
    for (auto& [key, value] : params) {
      slot.parameters.push_back({
        .key = std::move(key),
        .value = std::move(value),
        .supplier = 0U,
      });
    }
    return slot;
  }

} // namespace

//! Embedded bytecode makes the slot ready at once, with its execution order.
NOLINT_TEST_F(SceneScriptAttachmentTest, BytecodeSlotIsReady)
{
  const auto script = Key("/test/Rotate.oscript");
  Loader().AddScript(script);
  Resolver().UseBytecode(script);
  SetSlots({ Slot(script) });
  const auto asset = MakeScene();

  const auto result = Attach(asset);

  ASSERT_EQ(result.slots.size(), 1U);
  EXPECT_EQ(result.slots.front().state, State::kReady);
  EXPECT_TRUE(result.slots.front().diagnostics.empty());
  EXPECT_EQ(RootSlot().State(), CompileState::kReady);
  EXPECT_EQ(RootSlot().ExecutionOrder(), kExecutionOrder);
}

//! Source goes through the compilation service, which marks the slot ready.
NOLINT_TEST_F(SceneScriptAttachmentTest, SourceSlotCompiles)
{
  const auto script = Key("/test/Source.oscript");
  Loader().AddScript(script);
  Resolver().UseSource(script);
  SetSlots({ Slot(script) });
  const auto asset = MakeScene();

  const auto result = Attach(asset);

  ASSERT_EQ(result.slots.size(), 1U);
  EXPECT_EQ(result.slots.front().state, State::kCompiling);
  EXPECT_EQ(RootSlot().State(), CompileState::kReady);
}

//! A host waits while a script anywhere in the scene is being compiled. It does
//! not wait for one that has failed.
NOLINT_TEST_F(SceneScriptAttachmentTest, SceneWaitsForWhatIsCompiled)
{
  auto scene = std::make_shared<scene::Scene>("harbour");
  auto quay = scene->CreateNode("quay");
  auto crane = scene->CreateChildNode(quay, "crane");
  ASSERT_TRUE(crane.has_value());
  EXPECT_FALSE(HasScriptsInCompilation(*scene));

  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  ASSERT_TRUE(crane->AttachScripting());
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  auto scripting = crane->GetScripting();
  scripting.AddSlot(std::make_shared<data::ScriptAsset>(
    Key("/test/Crane.oscript"), data::pak::scripting::ScriptAssetDesc {}));
  EXPECT_TRUE(HasScriptsInCompilation(*scene));

  ASSERT_TRUE(
    scripting.MarkSlotCompilationFailed(scripting.Slots().front(), "no end"));
  EXPECT_FALSE(HasScriptsInCompilation(*scene));
}

//! A missing script asset leaves a failed slot; the scene still attaches.
NOLINT_TEST_F(SceneScriptAttachmentTest, MissingScriptFailsItsSlot)
{
  const auto missing = Key("/test/Missing.oscript");
  SetSlots({ Slot(missing) });
  const auto asset = MakeScene();

  const auto result = Attach(asset);

  ASSERT_EQ(result.slots.size(), 1U);
  const auto& outcome = result.slots.front();
  EXPECT_EQ(outcome.state, State::kFailed);
  ASSERT_EQ(outcome.diagnostics.size(), 1U);
  EXPECT_EQ(outcome.diagnostics.front().code, DiagnosticCode::kAttachFailed);
  EXPECT_EQ(RootSlot().State(), CompileState::kCompilationFailed);
}

//! Overrides that match a declaration apply; the others are rejected with a
//! diagnostic each and the declared default stays.
NOLINT_TEST_F(SceneScriptAttachmentTest, OverridesAreCheckedAgainstDeclarations)
{
  const auto script = Key("/test/Rotate.oscript");
  const auto helper = Key("/test/Helper.oscript");
  Loader().AddScript(script);
  Resolver().UseBytecode(script);
  constexpr float kSpeed = 2.5F;
  constexpr uint32_t kMissingNode = 9U;
  SetSlots({
    Slot(script,
      {
        Param("speed", kSpeed),
        Param("helper",
          ScriptAssetParam {
            .key = helper,
            .asset_type = data::AssetType::kScript,
          }),
        Param("unknown", 1.0F),
        Param("target", ScriptNodeParam { .node_index = kMissingNode }),
      }),
  });
  const auto asset = MakeScene();

  const auto result = Attach(asset);

  ASSERT_EQ(result.slots.size(), 1U);
  const auto& outcome = result.slots.front();
  EXPECT_EQ(outcome.state, State::kReady);
  ASSERT_EQ(outcome.diagnostics.size(), 2U);
  for (const auto& diagnostic : outcome.diagnostics) {
    EXPECT_EQ(diagnostic.code, DiagnosticCode::kOverrideRejected);
  }
  auto scripting = Nodes().front().GetScripting();
  const auto& slot = RootSlot();
  EXPECT_EQ(std::get<float>(scripting.GetParameter(slot, "speed")), kSpeed);
  EXPECT_EQ(
    std::get<ScriptAssetParam>(scripting.GetParameter(slot, "helper")).key,
    helper);
  EXPECT_EQ(std::get<ScriptNodeParam>(scripting.GetParameter(slot, "target")),
    ScriptNodeParam {});
  EXPECT_FALSE(scripting.TryGetParameter(slot, "unknown").has_value());
}

//! A value of another type than the declaration is rejected.
NOLINT_TEST_F(SceneScriptAttachmentTest, OverrideOfAnotherTypeIsRejected)
{
  const auto script = Key("/test/Rotate.oscript");
  Loader().AddScript(script);
  Resolver().UseBytecode(script);
  SetSlots({ Slot(script, { Param("speed", int32_t { 3 }) }) });
  const auto asset = MakeScene();

  const auto result = Attach(asset);

  ASSERT_EQ(result.slots.front().diagnostics.size(), 1U);
  EXPECT_EQ(result.slots.front().diagnostics.front().code,
    DiagnosticCode::kOverrideRejected);
  EXPECT_EQ(std::get<float>(
              Nodes().front().GetScripting().GetParameter(RootSlot(), "speed")),
    1.0F);
}

//! A node parameter binds to the node created for its index.
NOLINT_TEST_F(SceneScriptAttachmentTest, NodeParameterBindsToItsNode)
{
  const auto script = Key("/test/Rotate.oscript");
  Loader().AddScript(script);
  Resolver().UseBytecode(script);
  SetSlots({
    Slot(script, { Param("target", ScriptNodeParam { .node_index = 1U }) }),
  });
  const auto asset = MakeScene();

  const auto result = Attach(asset);

  EXPECT_TRUE(result.slots.front().diagnostics.empty());
  EXPECT_EQ(RootSlot().TryGetBoundNode("target"), Nodes().at(1).GetHandle());
}

//! Applying a parameter again after a change takes the new effective value,
//! and the declared default once no value is left.
NOLINT_TEST_F(SceneScriptAttachmentTest, ParameterAppliesAgainAfterAChange)
{
  const auto script = Key("/test/Rotate.oscript");
  Loader().AddScript(script);
  Resolver().UseBytecode(script);
  constexpr float kAuthored = 2.5F;
  constexpr float kChanged = 4.0F;
  SetSlots({ Slot(script, { Param("speed", kAuthored) }) });
  const auto asset = MakeScene();
  (void)Attach(asset);

  SetSlots({ Slot(script, { Param("speed", kChanged) }) });
  const auto changed = ApplyAgain(asset, "speed");
  SetSlots({ Slot(script) });
  const auto speed_after_change = std::get<float>(
    Nodes().front().GetScripting().GetParameter(RootSlot(), "speed"));
  const auto cleared = ApplyAgain(asset, "speed");

  ASSERT_EQ(changed.slots.size(), 1U);
  EXPECT_TRUE(changed.slots.front().diagnostics.empty());
  EXPECT_EQ(speed_after_change, kChanged);
  ASSERT_EQ(cleared.slots.size(), 1U);
  EXPECT_EQ(std::get<float>(
              Nodes().front().GetScripting().GetParameter(RootSlot(), "speed")),
    1.0F);
}

//! A node value the requester of an instance composition supplies binds to
//! the requester's node it names.
NOLINT_TEST_F(SceneScriptAttachmentTest, RequesterNodeParameterBinds)
{
  const auto script = Key("/test/Rotate.oscript");
  Loader().AddScript(script);
  Resolver().UseBytecode(script);
  auto slot = Slot(script);
  slot.parameters.push_back({
    .key = "target",
    .value = ScriptNodeParam { .node_index = 0U },
    .supplier = data::kRequester,
  });
  SetSlots({ slot });
  const auto asset = MakeScene();
  const auto requester = std::vector { Nodes().at(2) };

  const auto result = Attach(asset, requester);

  EXPECT_TRUE(result.slots.front().diagnostics.empty());
  EXPECT_EQ(RootSlot().TryGetBoundNode("target"), Nodes().at(2).GetHandle());
}

} // namespace oxygen::scripting::test
