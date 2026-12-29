//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "./SceneTest.h"

#include <Oxygen/Composition/TypeQueries.h>
#include <Oxygen/Core/Scripting/ScriptExecutable.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::data::AssetKey;
using oxygen::data::ScriptAsset;
using oxygen::data::pak::scripting::ScriptAssetDesc;
using oxygen::scene::Scene;
using oxygen::scene::SceneNode;
using oxygen::scene::ScriptingComponent;
using oxygen::scene::testing::Present;
using oxygen::scripting::ScriptExecutable;

auto MakeScriptAsset() -> std::shared_ptr<const ScriptAsset>
{
  ScriptAssetDesc desc {};
  return std::make_shared<ScriptAsset>(AssetKey {}, desc);
}

class CountingExecutable final : public ScriptExecutable {
public:
  explicit CountingExecutable(std::atomic<uint32_t>* run_count) noexcept
    : run_count_(run_count)
  {
  }

  auto Run() const noexcept -> void override
  {
    run_count_->fetch_add(1U, std::memory_order_relaxed);
  }

private:
  std::atomic<uint32_t>* run_count_ { nullptr };
};

class ScriptingComponentTest : public testing::Test {
protected:
  void SetUp() override { ASSERT_TRUE(node_.AttachScripting()); }

  //! The component of the node, which everybody can read.
  auto Component() -> const ScriptingComponent&
  {
    return Present(node_.GetImpl()).get().GetComponent<ScriptingComponent>();
  }

  std::shared_ptr<Scene> scene_ { std::make_shared<Scene>("scripts") };
  SceneNode node_ { scene_->CreateNode("crane") };
  SceneNode::Scripting scripting_ { node_.GetScripting() };
};

NOLINT_TEST_F(
  ScriptingComponentTest, AddSlot_StartsPendingWithNoDiagnosticsAndNoOpRun)
{
  scripting_.AddSlot(MakeScriptAsset());
  const auto slots = scripting_.Slots();

  ASSERT_EQ(slots.size(), 1U);
  EXPECT_EQ(slots.front().State(),
    ScriptingComponent::Slot::CompileState::kPendingCompilation);
  EXPECT_TRUE(slots.front().Diagnostics().empty());
  EXPECT_FALSE(slots.front().HasFailed());
  EXPECT_NO_THROW(slots.front().Run());
}

//! A node parameter binds to one node; binding it again replaces the node,
//! and an unbound parameter has no node.
NOLINT_TEST_F(ScriptingComponentTest, BindNodeParameter_RecordsTheLatestNode)
{
  const auto crate = scene_->CreateNode("crate");
  const auto barrel = scene_->CreateNode("barrel");
  scripting_.AddSlot(MakeScriptAsset());
  const auto& slot = scripting_.Slots().front();

  EXPECT_TRUE(scripting_.BindNodeParameter(slot, "target", crate));
  EXPECT_TRUE(scripting_.BindNodeParameter(slot, "target", barrel));

  const auto& bound = scripting_.Slots().front();
  EXPECT_EQ(bound.TryGetBoundNode("target"), barrel.GetHandle());
  EXPECT_EQ(bound.TryGetBoundNode("other"), std::nullopt);
}

//! Replacing a slot's asset keeps its overrides.
NOLINT_TEST_F(ScriptingComponentTest, ReplaceSlotAsset_KeepsOverrides)
{
  scripting_.AddSlot(MakeScriptAsset());
  ASSERT_TRUE(scripting_.SetParameter(
    scripting_.Slots().front(), "speed", oxygen::data::ScriptParam { 2.0F }));
  const auto replacement = MakeScriptAsset();

  EXPECT_TRUE(
    scripting_.ReplaceSlotAsset(scripting_.Slots().front(), replacement));

  const auto& slot = scripting_.Slots().front();
  EXPECT_EQ(slot.Asset(), replacement);
  EXPECT_TRUE(slot.HasOverrideParameter("speed"));
}

//! Removing an override restores the default and drops its node binding.
NOLINT_TEST_F(ScriptingComponentTest, RemoveParameter_DropsOverrideAndBinding)
{
  scripting_.AddSlot(MakeScriptAsset());
  const auto& slot = scripting_.Slots().front();
  ASSERT_TRUE(scripting_.SetParameter(slot, "target",
    oxygen::data::ScriptParam { oxygen::data::ScriptNodeParam { 1U } }));
  ASSERT_TRUE(scripting_.BindNodeParameter(slot, "target", node_));

  EXPECT_TRUE(scripting_.RemoveParameter(slot, "target"));
  EXPECT_FALSE(scripting_.RemoveParameter(slot, "target"));

  EXPECT_FALSE(scripting_.Slots().front().HasOverrideParameter("target"));
  EXPECT_EQ(scripting_.Slots().front().TryGetBoundNode("target"), std::nullopt);
}

//! A slot keeps the execution order it was added with.
NOLINT_TEST_F(ScriptingComponentTest, AddSlot_KeepsExecutionOrder)
{
  constexpr int32_t kOrder = 7;
  scripting_.AddSlot(MakeScriptAsset(), kOrder);
  scripting_.AddSlot(MakeScriptAsset());

  EXPECT_THAT(scripting_.Slots(),
    testing::ElementsAre(
      testing::Property(&ScriptingComponent::Slot::ExecutionOrder, kOrder),
      testing::Property(&ScriptingComponent::Slot::ExecutionOrder, 0)));
}

NOLINT_TEST_F(ScriptingComponentTest, MarkSlotReady_InstallsExecutableAndRuns)
{
  scripting_.AddSlot(MakeScriptAsset());
  ASSERT_EQ(scripting_.Slots().size(), 1U);

  std::atomic<uint32_t> run_count { 0U };
  const auto executable
    = std::make_shared<const CountingExecutable>(&run_count);

  EXPECT_TRUE(scripting_.MarkSlotReady(scripting_.Slots().front(), executable));
  EXPECT_EQ(scripting_.Slots().front().State(),
    ScriptingComponent::Slot::CompileState::kReady);
  EXPECT_FALSE(scripting_.Slots().front().HasFailed());

  scripting_.Slots().front().Run();
  EXPECT_EQ(run_count.load(std::memory_order_relaxed), 1U);
}

NOLINT_TEST_F(
  ScriptingComponentTest, MarkSlotCompilationFailed_DisablesAndLogsOnlyOnce)
{
  scripting_.AddSlot(MakeScriptAsset());
  ASSERT_EQ(scripting_.Slots().size(), 1U);

  EXPECT_TRUE(scripting_.MarkSlotCompilationFailed(
    scripting_.Slots().front(), "syntax error"));
  EXPECT_EQ(scripting_.Slots().front().State(),
    ScriptingComponent::Slot::CompileState::kCompilationFailed);
  EXPECT_TRUE(scripting_.Slots().front().HasFailed());
  ASSERT_EQ(scripting_.Slots().front().Diagnostics().size(), 1U);
  EXPECT_EQ(
    scripting_.Slots().front().Diagnostics().front().message, "syntax error");

  EXPECT_TRUE(scripting_.MarkSlotCompilationFailed(
    scripting_.Slots().front(), "new error"));
  ASSERT_EQ(scripting_.Slots().front().Diagnostics().size(), 1U);
  EXPECT_EQ(
    scripting_.Slots().front().Diagnostics().front().message, "syntax error");
  EXPECT_NO_THROW(scripting_.Slots().front().Run());
}

//! A bot that is stunned is copied. The copy is stunned as well, and each wakes
//! up by itself.
NOLINT_TEST_F(ScriptingComponentTest, SlotCanBeSwitchedOff)
{
  ASSERT_TRUE(scripting_.AddSlot(MakeScriptAsset()));
  EXPECT_TRUE(scripting_.Slots().front().IsEnabled());

  EXPECT_TRUE(scripting_.SetSlotEnabled(scripting_.Slots().front(), false));
  EXPECT_FALSE(scripting_.Slots().front().IsEnabled());
  auto copy = scene_->CreateNodeFrom(node_, "copy");
  ASSERT_HAS_VALUE(copy);
  EXPECT_FALSE(copy->GetScripting().Slots().front().IsEnabled());

  EXPECT_TRUE(scripting_.SetSlotEnabled(scripting_.Slots().front(), true));
  EXPECT_TRUE(scripting_.Slots().front().IsEnabled());
  EXPECT_FALSE(copy->GetScripting().Slots().front().IsEnabled());
}

NOLINT_TEST_F(ScriptingComponentTest, MarkSlotReady_RejectsNullExecutable)
{
  scripting_.AddSlot(MakeScriptAsset());
  ASSERT_EQ(scripting_.Slots().size(), 1U);

  EXPECT_FALSE(scripting_.MarkSlotReady(scripting_.Slots().front(), nullptr));
  EXPECT_EQ(scripting_.Slots().front().State(),
    ScriptingComponent::Slot::CompileState::kPendingCompilation);
}

NOLINT_TEST_F(
  ScriptingComponentTest, CopiesAndClonesHaveFreshRuntimeIncarnations)
{
  scripting_.AddSlot(MakeScriptAsset());
  const auto original = Component().IncarnationId();
  EXPECT_TRUE(original.IsValidV7());
  const ScriptingComponent copied(Component());
  EXPECT_NE(copied.IncarnationId(), original);
  EXPECT_TRUE(copied.IncarnationId().IsValidV7());
  EXPECT_EQ(copied.Slots().size(), Component().Slots().size());

  const auto clone = Component().Clone();
  ASSERT_NE(clone, nullptr);
  ASSERT_TRUE(oxygen::Is<ScriptingComponent>(*clone));
  // C++ RTTI is disabled; the engine's type ID was checked immediately above.
  const auto& cloned = static_cast<const ScriptingComponent&>(*clone);
  EXPECT_NE(cloned.IncarnationId(), original);
  EXPECT_NE(cloned.IncarnationId(), copied.IncarnationId());
  EXPECT_TRUE(cloned.IncarnationId().IsValidV7());
  EXPECT_EQ(cloned.Slots().size(), Component().Slots().size());
}

NOLINT_TEST_F(ScriptingComponentTest, StorageMovesPreserveRuntimeIncarnation)
{
  scripting_.AddSlot(MakeScriptAsset());
  ScriptingComponent original(Component());
  const auto incarnation = original.IncarnationId();
  const ScriptingComponent moved(std::move(original));
  EXPECT_EQ(moved.IncarnationId(), incarnation);
  // The runtime identity move contract explicitly leaves the source ID nil.
  // NOLINTNEXTLINE(bugprone-use-after-move)
  EXPECT_TRUE(original.IncarnationId().IsNil());
  EXPECT_EQ(moved.Slots().size(), 1U);
}

//! A script keeps its slot: it reads each new value, and the last one after the
//! slot is gone. The slot of a cloned node has values of its own.
NOLINT_TEST_F(ScriptingComponentTest, SlotIsReadAndNotCopied)
{
  const auto speed_of = [](const ScriptingComponent::Slot& slot) -> float {
    return std::get<float>(
      Present(slot.TryGetOverrideParameter("speed")).get());
  };
  const auto set_speed = [this](const float speed) -> void {
    ASSERT_TRUE(scripting_.SetParameter(scripting_.Slots().front(), "speed",
      oxygen::data::ScriptParam { speed }));
  };
  scripting_.AddSlot(MakeScriptAsset());
  set_speed(1.0F);
  const auto kept = scripting_.Slots().front();
  auto clone = Present(scene_->CreateNodeFrom(node_, "second crane"));

  set_speed(2.0F);
  EXPECT_EQ(speed_of(kept), 2.0F);
  EXPECT_EQ(speed_of(clone.GetScripting().Slots().front()), 1.0F);

  ASSERT_TRUE(scripting_.RemoveSlot(kept));
  EXPECT_EQ(speed_of(kept), 2.0F);
}

} // namespace
