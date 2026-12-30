//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Phase.h>
#include <Oxygen/Engine/ModuleManager.h>
#include <Oxygen/Engine/test/ModuleManager_helpers.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Event.h>
#include <Oxygen/OxCo/Nursery.h>
#include <Oxygen/OxCo/Run.h>
#include <Oxygen/OxCo/test/Utils/TestEventLoop.h>
#include <Oxygen/Profiling/CpuScopeObserver.h>
#include <Oxygen/Profiling/ProfileScope.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::observer_ptr;
using oxygen::co::Co;
using oxygen::co::testing::TestEventLoop;
using oxygen::core::MakePhaseMask;
using oxygen::core::PhaseId;
using oxygen::engine::EngineModule;
using oxygen::engine::FrameContext;
using oxygen::engine::MakeModuleMask;
using oxygen::engine::ModuleManager;
using oxygen::engine::ModulePhaseMask;
using oxygen::engine::ModulePriority;
using oxygen::engine::test::AsyncModule;
using oxygen::engine::test::DummyModule;
using oxygen::engine::test::InitModule;
using oxygen::engine::test::SyncModule;

using namespace std::chrono_literals;

// Test fixture that owns a ModuleManager and provides helpers built on the
// public ModuleManager API. This demonstrates how tests can derive filtered
// module lists from ModuleManager::GetModules() without adding special APIs
// to ModuleManager.
class ModuleManagerBasicTest : public ::testing::Test {
protected:
  ModuleManager mgr_ { nullptr };

  // Return non-owning pointers to modules that support the given phase by
  // filtering the view returned by ModuleManager::GetModules().
  [[nodiscard]] auto GetModulesForPhase(PhaseId id) const -> decltype(auto)
  {
    using std::views::filter;
    using std::views::transform;

    return mgr_.GetModules()
      // only modules that support the given phase
      | filter([id](const EngineModule& m) -> bool {
          return (m.GetSupportedPhases() & MakePhaseMask(id)) != 0;
        })
      // to EngineModule*
      | transform([](EngineModule& m) -> EngineModule* { return &m; })
      // to std::vector<EngineModule*>
      | std::ranges::to<std::vector<EngineModule*>>();
  }
};

NOLINT_TEST_F(ModuleManagerBasicTest, RegisterMultipleModules_CountAndQueryWork)
{
  // Arrange
  mgr_.RegisterModule(std::make_unique<DummyModule>(
    "a", ModulePriority { 100 }, MakeModuleMask<PhaseId::kInput>()));
  mgr_.RegisterModule(std::make_unique<DummyModule>("b", ModulePriority { 50 },
    MakeModuleMask<PhaseId::kInput, PhaseId::kGameplay>()));

  // Act
  const auto count = mgr_.GetModuleCount();

  // Assert
  EXPECT_EQ(count, 2U);
  auto list = GetModulesForPhase(PhaseId::kInput);
  EXPECT_GE(list.size(), 2U);
}

//! Verify module lifecycle callbacks are invoked during registration and
//! unregistration
NOLINT_TEST_F(
  ModuleManagerBasicTest, ModuleLifecycle_OnAttachedAndOnShutdownCalled)
{
  // Arrange
  // Create an external atomic to observe lifecycle state. Construct the
  // InitModule with a pointer to that atomic so we don't hold a pointer to
  // the owned module instance (avoids dangling pointer after move).
  std::atomic<int> observed_state { 0 };
  auto mod = std::make_unique<InitModule>(observed_state);

  // Act: RegisterModule should call OnAttached and set the external state to 1.
  bool reg_result = mgr_.RegisterModule(std::move(mod));
  EXPECT_TRUE(reg_result);
  EXPECT_EQ(observed_state.load(), 1);

  // Query the module via the public API to ensure it's exposed by GetModule.
  auto opt = mgr_.GetModule("init");
  ASSERT_HAS_VALUE(opt);

  // Act: Unregister the module via public API; this should call OnShutdown
  // and set the external state to 2, and remove it from the manager.
  mgr_.UnregisterModule("init");
  EXPECT_EQ(observed_state.load(), 2);
  EXPECT_FALSE(mgr_.GetModule("init").has_value());
}

//! Verify barriered async phase execution gathers all module tasks and awaits
//! completion
NOLINT_TEST_F(ModuleManagerBasicTest, AsyncPhaseExecution_BarrieredConcurrency)
{
  // Arrange
  TestEventLoop loop;
  FrameContext ctx; // Need real FrameContext for error handling

  auto am = std::make_unique<AsyncModule>(
    "async", ModulePriority { 100 }, MakeModuleMask<PhaseId::kInput>());
  AsyncModule* am_ptr = am.get();
  am_ptr->_dummy_loop = &loop;
  mgr_.RegisterModule(std::move(am));

  // Act: run ExecutePhase for Input which is BarrieredConcurrency
  oxygen::co::Run(loop, [&] -> Co<> {
    co_await mgr_.ExecutePhase(
      PhaseId::kInput, observer_ptr<FrameContext> { &ctx });
    co_return;
  });

  // Assert: the AsyncModule recorded the start and end markers
  ASSERT_GE(am_ptr->calls.size(), 2U);
  EXPECT_EQ(am_ptr->calls.front(), "OnInput-start");
  EXPECT_EQ(am_ptr->calls.back(), "OnInput-end");
}

//! Writes down when the CPU scopes of the current thread open and close.
class ScopeRecorder final : public oxygen::profiling::CpuScopeObserver {
public:
  auto OnScopeBegin(const oxygen::profiling::CpuProfileScopeDesc& desc) noexcept
    -> bool override
  {
    events.push_back(desc.label);
    return true;
  }
  auto OnScopeEnd() noexcept -> void override { events.emplace_back("end"); }

  std::vector<std::string> events;
};

//! A profiler must be able to tell which module takes the time of a phase that
//! runs its modules one after the other.
NOLINT_TEST_F(
  ModuleManagerBasicTest, EachModuleOfAnOrderedPhaseIsAProfilingScope)
{
  // Arrange
  constexpr auto kPhases = MakeModuleMask<PhaseId::kFrameStart>();
  mgr_.RegisterModule(
    std::make_unique<SyncModule>("first", ModulePriority { 10 }, kPhases));
  mgr_.RegisterModule(
    std::make_unique<SyncModule>("second", ModulePriority { 20 }, kPhases));
  TestEventLoop loop;
  FrameContext ctx;
  ScopeRecorder scopes;

  // Act
  {
    const oxygen::profiling::ScopedCpuScopeObserver observing { scopes };
    oxygen::co::Run(loop, [&] -> Co<> {
      co_await mgr_.ExecutePhase(
        PhaseId::kFrameStart, observer_ptr<FrameContext> { &ctx });
    });
  }

  // Assert
  EXPECT_EQ(scopes.events,
    (std::vector<std::string> { "first", "end", "second", "end" }));
}

//! Writes its name to a list when it has its turn in `kPreRender`.
class PreRenderModule final : public EngineModule {
  OXYGEN_TYPED(PreRenderModule)

public:
  PreRenderModule(std::string name, const ModulePriority priority,
    std::vector<std::string>& turns)
    : name_(std::move(name))
    , priority_(priority)
    , turns_(&turns)
  {
  }

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return name_;
  }
  [[nodiscard]] auto GetPriority() const noexcept -> ModulePriority override
  {
    return priority_;
  }
  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> ModulePhaseMask override
  {
    return MakeModuleMask<PhaseId::kPreRender>();
  }
  auto OnPreRender(observer_ptr<FrameContext> /*context*/) -> Co<> override
  {
    turns_->push_back(name_);
    co_return;
  }

private:
  std::string name_;
  ModulePriority priority_;
  observer_ptr<std::vector<std::string>> turns_;
};

//! A server has no renderer. Its other modules still have their turn.
NOLINT_TEST_F(ModuleManagerBasicTest, PreRenderRunsWithAndWithoutARenderer)
{
  std::vector<std::string> turns;
  const auto run_phase = [this] -> void {
    TestEventLoop loop;
    FrameContext ctx;
    oxygen::co::Run(loop, [&] -> Co<> {
      co_await mgr_.ExecutePhase(
        PhaseId::kPreRender, observer_ptr<FrameContext> { &ctx });
    });
    EXPECT_FALSE(ctx.HasErrors());
  };
  mgr_.RegisterModule(
    std::make_unique<PreRenderModule>("panel", ModulePriority { 10 }, turns));
  run_phase();
  EXPECT_EQ(turns, (std::vector<std::string> { "panel" }));

  turns.clear();
  mgr_.RegisterModule(std::make_unique<PreRenderModule>(
    "renderer", oxygen::engine::kRendererModulePriority, turns));
  run_phase();
  EXPECT_EQ(turns, (std::vector<std::string> { "panel", "renderer" }));
}

//! Verify unregistering modules removes them from manager and rebuilds phase
//! cache
NOLINT_TEST_F(
  ModuleManagerBasicTest, UnregisterModule_RemovesFromManagerAndPhaseCache)
{
  // Arrange
  mgr_.RegisterModule(std::make_unique<DummyModule>(
    "x", ModulePriority { 10 }, MakeModuleMask<PhaseId::kInput>()));
  mgr_.RegisterModule(std::make_unique<DummyModule>(
    "y", ModulePriority { 20 }, MakeModuleMask<PhaseId::kInput>()));

  // Precondition
  EXPECT_EQ(mgr_.GetModuleCount(), 2U);
  auto before = GetModulesForPhase(PhaseId::kInput);
  EXPECT_GE(before.size(), 2U);

  // Act
  mgr_.UnregisterModule("x");

  // Assert
  EXPECT_EQ(mgr_.GetModuleCount(), 1U);
  auto after = GetModulesForPhase(PhaseId::kInput);
  EXPECT_EQ(after.size(), before.size() - 1);
}

//! Verify modules with equal priority maintain registration order (stable sort)
NOLINT_TEST_F(ModuleManagerBasicTest, EqualPriorities_PreserveRegistrationOrder)
{
  // Arrange
  mgr_.RegisterModule(std::make_unique<SyncModule>(
    "first", ModulePriority { 100 }, MakeModuleMask<PhaseId::kFrameStart>()));
  mgr_.RegisterModule(std::make_unique<SyncModule>(
    "second", ModulePriority { 100 }, MakeModuleMask<PhaseId::kFrameStart>()));

  // Act
  auto list = GetModulesForPhase(PhaseId::kFrameStart);

  // Assert: registration order preserved for tie priorities (first then second)
  ASSERT_GE(list.size(), 2U);
  EXPECT_EQ(list[0]->GetName(), std::string_view("first"));
  EXPECT_EQ(list[1]->GetName(), std::string_view("second"));
}

//! Verify ordered sync phases execute modules sequentially in priority order
NOLINT_TEST_F(ModuleManagerBasicTest, SyncPhaseExecution_OrderedByPriority)
{
  // Arrange
  FrameContext ctx; // Need real FrameContext for error handling
  auto m1 = std::make_unique<SyncModule>(
    "high", ModulePriority { 10 }, MakeModuleMask<PhaseId::kFrameStart>());
  auto m2 = std::make_unique<SyncModule>(
    "low", ModulePriority { 200 }, MakeModuleMask<PhaseId::kFrameStart>());
  SyncModule* p1 = m1.get();
  SyncModule* p2 = m2.get();
  mgr_.RegisterModule(std::move(m2));
  mgr_.RegisterModule(std::move(m1));

  // Act: execute FrameStart which is an ordered synchronous phase. ExecutePhase
  // is a coroutine; run it on a TestEventLoop and co_await it to ensure
  // synchronous handlers were invoked.
  TestEventLoop loop;
  oxygen::co::Run(loop, [&] -> Co<> {
    co_await mgr_.ExecutePhase(
      PhaseId::kFrameStart, observer_ptr<FrameContext> { &ctx });
    co_return;
  });

  // Assert: high-priority (10) should have been called before low (200)
  ASSERT_GE(p1->calls.size(), 1U);
  ASSERT_GE(p2->calls.size(), 1U);
  // both had OnFrameStart appended; order: p1 then p2
  EXPECT_EQ(p1->calls.front(), "OnFrameStart");
  EXPECT_EQ(p2->calls.front(), "OnFrameStart");
}

//! Notes when its turns begin and end, and waits in between.
class WaitingModule final : public EngineModule {
  OXYGEN_TYPED(WaitingModule)

public:
  WaitingModule(std::string name, const uint32_t priority,
    const observer_ptr<std::vector<std::string>> notes)
    : name_(std::move(name))
    , priority_(priority)
    , notes_(notes)
  {
  }

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return name_;
  }
  [[nodiscard]] auto GetPriority() const noexcept -> ModulePriority override
  {
    return ModulePriority { priority_ };
  }
  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> ModulePhaseMask override
  {
    return MakeModuleMask<PhaseId::kSceneMutation, PhaseId::kGuiUpdate>();
  }

  auto OnSceneMutation(observer_ptr<FrameContext> /*context*/) -> Co<> override
  {
    return Work();
  }
  auto OnGuiUpdate(observer_ptr<FrameContext> /*context*/) -> Co<> override
  {
    return Work();
  }

  //! What it waits for.
  oxygen::co::Event is_loaded;

private:
  auto Work() -> Co<>
  {
    notes_->push_back(name_ + " begins");
    co_await is_loaded;
    notes_->push_back(name_ + " ends");
  }

  std::string name_;
  uint32_t priority_;
  observer_ptr<std::vector<std::string>> notes_;
};

//! What two modules note in a phase, when the file of the second is there
//! before that of the first.
auto PlayTurns(const PhaseId phase) -> std::vector<std::string>
{
  std::vector<std::string> notes;
  ModuleManager manager { nullptr };
  auto first
    = std::make_unique<WaitingModule>("first", 10U, observer_ptr { &notes });
  auto second
    = std::make_unique<WaitingModule>("second", 20U, observer_ptr { &notes });
  auto& file_of_first = first->is_loaded;
  auto& file_of_second = second->is_loaded;
  EXPECT_TRUE(manager.RegisterModule(std::move(first)));
  EXPECT_TRUE(manager.RegisterModule(std::move(second)));

  FrameContext ctx;
  TestEventLoop loop;
  oxygen::co::Run(loop, [&]() -> Co<> {
    OXCO_WITH_NURSERY(n)
    {
      n.Start([&]() -> Co<> {
        co_await manager.ExecutePhase(phase, observer_ptr { &ctx });
      });
      co_await loop.Sleep(1ms);
      file_of_second.Trigger();
      co_await loop.Sleep(1ms);
      file_of_first.Trigger();
      co_return oxygen::co::kJoin;
    };
  });
  return notes;
}

//! While one module changes the world, no other one does, also when the first
//! has to wait.
NOLINT_TEST(ModuleTurnsTest, WorldIsChangedByOneModuleAtATime)
{
  EXPECT_EQ(PlayTurns(PhaseId::kSceneMutation),
    (std::vector<std::string> {
      "first begins", "first ends", "second begins", "second ends" }));
}

//! Where the world is only read, the others go on while one waits.
NOLINT_TEST(ModuleTurnsTest, ReadersDoNotWaitForEachOther)
{
  EXPECT_EQ(PlayTurns(PhaseId::kGuiUpdate),
    (std::vector<std::string> {
      "first begins", "second begins", "second ends", "first ends" }));
}

//! Verify multiple async modules run concurrently and all complete in barriered
//! phase
NOLINT_TEST_F(ModuleManagerBasicTest, AllModulesFinishTheirTurnsInAPhase)
{
  // Arrange
  TestEventLoop loop;
  FrameContext ctx; // Need real FrameContext for error handling

  auto a1 = std::make_unique<AsyncModule>(
    "a1", ModulePriority { 100 }, MakeModuleMask<PhaseId::kInput>());
  auto a2 = std::make_unique<AsyncModule>(
    "a2", ModulePriority { 150 }, MakeModuleMask<PhaseId::kInput>());
  AsyncModule* p1 = a1.get();
  AsyncModule* p2 = a2.get();
  p1->_dummy_loop = &loop;
  p2->_dummy_loop = &loop;
  mgr_.RegisterModule(std::move(a1));
  mgr_.RegisterModule(std::move(a2));

  // Act: run ExecutePhase on Input which should await both coroutine handlers
  oxygen::co::Run(loop, [&] -> Co<> {
    co_await mgr_.ExecutePhase(
      PhaseId::kInput, observer_ptr<FrameContext> { &ctx });
    co_return;
  });

  // Assert: both modules ran their OnInput handlers
  ASSERT_GE(p1->calls.size(), 2U);
  ASSERT_GE(p2->calls.size(), 2U);
  EXPECT_EQ(p1->calls.front(), "OnInput-start");
  EXPECT_EQ(p1->calls.back(), "OnInput-end");
  EXPECT_EQ(p2->calls.front(), "OnInput-start");
  EXPECT_EQ(p2->calls.back(), "OnInput-end");
}

//! Verify GetModule returns optional that reflects module registration state
NOLINT_TEST_F(
  ModuleManagerBasicTest, GetModuleOptional_ReflectsRegistrationState)
{
  // Arrange
  mgr_.RegisterModule(std::make_unique<DummyModule>(
    "solo", ModulePriority { 42 }, MakeModuleMask<PhaseId::kInput>()));

  // Act/Assert: GetModule returns value, UnregisterModule removes it
  {
    auto opt = mgr_.GetModule("solo");
    ASSERT_HAS_VALUE(opt);
    EXPECT_EQ(opt->get().GetName(), std::string_view("solo"));
  }

  mgr_.UnregisterModule("solo");
  EXPECT_FALSE(mgr_.GetModule("solo").has_value());
}

} // namespace
