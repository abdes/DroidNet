//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <algorithm>
#include <utility>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/EngineTag.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Scripting/Bindings/Contracts/IScriptBindingPack.h>
#include <Oxygen/Scripting/Bindings/LuauDefinitions.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Scripting/test/Fakes/FakeAsyncEngine.h>
#include <Oxygen/Testing/GTest.h>

namespace oxygen::engine::internal {
struct EngineTagFactory {
  static auto Get() noexcept -> EngineTag { return EngineTag {}; }
};
} // namespace oxygen::engine::internal

namespace oxygen::scripting::test {

using oxygen::core::MakePhaseMask;
using oxygen::core::PhaseId;
using oxygen::engine::ModuleTimingData;
using namespace std::chrono_literals;

class ScriptingModuleTest : public ::testing::Test {
public:
protected:
  static constexpr auto kDefaultTestPriority = engine::ModulePriority { 100U };

  using Tag = oxygen::engine::internal::EngineTagFactory;

  static auto MakeModule() -> ScriptingModule
  {
    return ScriptingModule { kDefaultTestPriority };
  }

  auto AttachModule(ScriptingModule& module) -> bool
  {
    return module.OnAttached(observer_ptr { &fake_engine_ });
  }

  //! Attaches a module whose scripts also have what \p pack offers.
  auto AttachModuleWith(ScriptingModule& module,
    bindings::contracts::ScriptBindingPackPtr pack) -> bool
  {
    auto packs = bindings::CreateDefaultBindingPacks();
    packs.push_back(std::move(pack));
    const bool are_registered
      = std::ranges::all_of(packs, [&module](auto& each) -> bool {
          return module.RegisterBindingPack(std::move(each));
        });
    return are_registered && AttachModule(module);
  }

  [[nodiscard]] auto FakeEngine() noexcept -> FakeAsyncEngine&
  {
    return fake_engine_;
  }

  [[nodiscard]] auto FakeEngine() const noexcept -> const FakeAsyncEngine&
  {
    return fake_engine_;
  }

private:
  FakeAsyncEngine fake_engine_;
};

} // namespace oxygen::scripting::test
