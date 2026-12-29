//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api {

auto EngineAccess::Engine() const -> IAsyncEngine&
{
  const auto engine = bindings::GetActiveEngine(state_);
  CHECK_NOTNULL_F(engine);
  return *engine;
}

auto EngineAccess::Frame() const -> observer_ptr<engine::FrameContext>
{
  return bindings::GetActiveFrameContext(state_);
}

auto EngineAccess::Scene() const -> observer_ptr<oxygen::scene::Scene>
{
  const auto frame = Frame();
  return frame != nullptr ? frame->GetScene() : nullptr;
}

auto EngineAccess::Listeners() const -> bindings::EventListeners
{
  return bindings::EventListeners { state_ };
}

auto EngineAccess::StepEdges() const
  -> observer_ptr<const scripting::input::StepEdges>
{
  return bindings::GetStepEdges(state_);
}

} // namespace oxygen::scripting::api
