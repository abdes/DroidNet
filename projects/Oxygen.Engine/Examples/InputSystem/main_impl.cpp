//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <filesystem>
#include <memory>
#include <span>
#include <string>

#include "DemoShell/Runtime/DemoMain.h"
#include "DemoShell/Runtime/SceneDemoModule.h"
#include "InputSystem/MainModule.h"

#include <Oxygen/Clap/Fluent/DSL.h>
#include <Oxygen/Clap/Fluent/OptionValueBuilder.h>
#include <Oxygen/Clap/Option.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/RunHost.h>
#include <Oxygen/PhysicsModule/PhysicsModule.h>
#include <Oxygen/SceneSync/SceneObserverSyncModule.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>

namespace examples = oxygen::examples;
namespace host = oxygen::host;

namespace {

auto MakeSceneOptions(examples::SceneDemoOptions& startup)
  -> oxygen::clap::Options::Ptr
{
  auto options = std::make_shared<oxygen::clap::Options>("Scene");
  options->Add(oxygen::clap::Option::WithKey("pak")
      .About("The pak to play from. It is remembered, so that later starts do "
             "not need it, until another one is given")
      .Long("pak")
      .WithValue<std::filesystem::path>()
      .UserFriendlyName("file")
      .StoreTo(&startup.pak)
      .Build());
  options->Add(oxygen::clap::Option::WithKey("scene")
      .About("The cooked scene whose input is shown, by name, virtual path, "
             "stem, or key")
      .Long("scene")
      .WithValue<std::string>()
      .DefaultValue(startup.scene_name)
      .UserFriendlyName("scene")
      .StoreTo(&startup.scene_name)
      .Build());
  return options;
}

} // namespace

extern "C" auto MainImpl(std::span<const char*> args) -> int
{
  auto startup = examples::SceneDemoOptions {
    .has_content_loader = false,
    .scene_name = "InputMachines",
  };
  return examples::RunDemo(args,
    {
      .program = "input-system",
      .about = "Shows what becomes of the input of a scene",
      .application = "Input System Example",
      .runtime_options = { .headless = false },
      .options = { { MakeSceneOptions(startup), false } },
      .register_modules
      = [&](oxygen::AsyncEngine& engine, host::HostContext& context) -> void {
        host::RegisterRequiredModule(engine,
          std::make_unique<oxygen::physics::PhysicsModule>(
            oxygen::engine::kPhysicsModulePriority));
        host::RegisterRequiredModule(engine,
          std::make_unique<oxygen::scenesync::SceneObserverSyncModule>(
            oxygen::engine::kSceneObserverSyncModulePriority));
        host::RegisterRequiredModule(engine,
          std::make_unique<oxygen::scripting::ScriptingModule>(
            oxygen::engine::kScriptingModulePriority));
        host::RegisterRequiredModule(engine,
          std::make_unique<examples::input_system::MainModule>(
            context, startup));
        examples::RegisterDemoRenderer(engine, context);
      },
    });
}
