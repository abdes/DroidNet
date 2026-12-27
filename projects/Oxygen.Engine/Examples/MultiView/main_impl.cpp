//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>
#include <memory>
#include <print>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

#include "DemoShell/Runtime/DemoMain.h"
#include "DemoShell/Services/SettingsService.h"
#include "MultiView/MainModule.h"
#include "MultiView/ScenarioCatalog.h"

#include <Oxygen/Clap/Fluent/DSL.h>
#include <Oxygen/Clap/Fluent/OptionValueBuilder.h>
#include <Oxygen/Clap/Option.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Host/HostConfig.h>
#include <Oxygen/Host/RunHost.h>
#include <Oxygen/SceneSync/RuntimeMotionProducerModule.h>
#include <Oxygen/Vortex/Renderer.h>

namespace examples = oxygen::examples;
namespace host = oxygen::host;
namespace multiview = oxygen::examples::multiview;

namespace {

constexpr std::string_view kListOption = "--list-scenarios";

auto ListScenarios() -> void
{
  for (const auto& scenario : multiview::AllScenarios()) {
    std::println("{}\n    {}", scenario.name, scenario.what_one_sees);
  }
}

} // namespace

extern "C" auto MainImpl(std::span<const char*> args) -> int
{
  using oxygen::clap::Option;
  using oxygen::clap::Options;

  if (std::ranges::contains(args, kListOption,
        [](const char* arg) -> std::string_view { return arg; })) {
    ListScenarios();
    return 0;
  }

  examples::SettingsService::ForDemoApp();

  auto name = std::string { multiview::AllScenarios().front().name };
  auto list = false;
  auto scenario = std::size_t { 0U };
  auto options = std::make_shared<Options>("MultiView");
  options->Add(Option::WithKey("scenario")
      .About("What the views show together; --list-scenarios lists them")
      .Long("scenario")
      .WithValue<std::string>()
      .DefaultValue(name)
      .UserFriendlyName("name")
      .StoreTo(&name)
      .Build());
  options->Add(Option::WithKey("list-scenarios")
      .About("List the scenarios with what one sees, and exit")
      .Long("list-scenarios")
      .WithValue<bool>()
      .DefaultValue(false)
      .StoreTo(&list)
      .Build());

  return examples::RunDemo(args,
    {
      .program = "multi-view",
      .about = "Several views at once, in scenarios",
      .application = "MultiView Example",
      .options = { { options, false } },
      .configure = [&](const oxygen::clap::CommandLineContext&,
                     host::HostConfig&) -> void {
        const auto found = multiview::FindScenario(name);
        if (!found) {
          throw std::invalid_argument(
            "There is no scenario '" + name + "'; --list-scenarios lists them");
        }
        scenario = *found;
      },
      .register_modules
      = [&](oxygen::AsyncEngine& engine, host::HostContext& context) -> void {
        host::RegisterRequiredModule(
          engine, std::make_unique<multiview::MainModule>(context, scenario));
        host::RegisterRequiredModule(engine,
          std::make_unique<oxygen::scenesync::RuntimeMotionProducerModule>());
        examples::RegisterDemoRenderer(engine, context)
          ->SetGroundGridConfig({ .enabled = false });
      },
    });
}
