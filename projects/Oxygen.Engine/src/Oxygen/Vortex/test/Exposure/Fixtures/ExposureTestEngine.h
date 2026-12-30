//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::vortex::testing::exposure {

class ExposureTestEngine : public IAsyncEngine {
public:
  // MOCK_METHOD generates the signature syntax and framework calls; noexcept
  // is required by the IAsyncEngine overrides.
  // NOLINTBEGIN(bugprone-exception-escape,modernize-use-trailing-return-type)
  MOCK_METHOD(observer_ptr<content::IAssetLoader>, GetAssetLoader, (),
    (const, noexcept, override));
  MOCK_METHOD(scripting::IScriptCompilationService&,
    GetScriptCompilationService, (), (noexcept, override));
  MOCK_METHOD(const scripting::IScriptCompilationService&,
    GetScriptCompilationService, (), (const, noexcept, override));
  MOCK_METHOD(
    const PathFinder&, GetPathFinder, (), (const, noexcept, override));
  MOCK_METHOD(
    std::weak_ptr<Graphics>, GetGraphics, (), (const, noexcept, override));
  MOCK_METHOD(std::shared_ptr<Platform>, GetPlatformShared, (),
    (const, noexcept, override));
  MOCK_METHOD(
    const EngineConfig&, GetEngineConfig, (), (const, noexcept, override));
  MOCK_METHOD(console::Console&, GetConsole, (), (noexcept, override));
  MOCK_METHOD(
    const console::Console&, GetConsole, (), (const, noexcept, override));
  MOCK_METHOD(
    commands::CommandRegistry&, GetCommands, (), (noexcept, override));
  MOCK_METHOD(bool, IsRunning, (), (const, override));
  MOCK_METHOD(void, Stop, (), (override));
  MOCK_METHOD(void, Pause, (), (override));
  MOCK_METHOD(void, Resume, (), (override));
  MOCK_METHOD(bool, IsPaused, (), (const, override));
  MOCK_METHOD(void, Step, (frame::Count), (override));
  MOCK_METHOD(frame::Count, GetPendingSteps, (), (const, override));
  MOCK_METHOD(bool, IsSessionRequested, (), (const, override));
  MOCK_METHOD(bool, BeginSession, (), (override));
  MOCK_METHOD(void, EndSession, (), (override));
  MOCK_METHOD(SessionState, GetSessionState, (), (const, override));
  MOCK_METHOD(void, SetSeedOfNextGame, (std::uint64_t), (override));
  MOCK_METHOD(void, SetRunsAhead, (bool), (override));
  MOCK_METHOD(void, SetTimeScale, (double), (override));
  MOCK_METHOD(ModuleSubscription, SubscribeModuleAttached,
    (engine::ModuleAttachedCallback, bool), (override));
  MOCK_METHOD(void, SetScriptSourceChangedHandler, (ScriptSourceChangedHandler),
    (override));
  MOCK_METHOD(std::optional<std::reference_wrapper<engine::EngineModule>>,
    GetModuleByType, (TypeId), (const, noexcept, override));
  // NOLINTEND(bugprone-exception-escape,modernize-use-trailing-return-type)
};

} // namespace oxygen::vortex::testing::exposure
