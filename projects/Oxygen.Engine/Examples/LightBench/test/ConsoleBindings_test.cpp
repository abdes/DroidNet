//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>
#include <stdexcept>
#include <string>

#include "LightBench/LightBenchConsoleBindings.h"
#include "LightBench/LightBenchSettings.h"

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TestPathFinder.h>

namespace oxygen::examples::light_bench::testing {

class LightBenchConsole : public ::testing::Test {
protected:
  commands::CommandRegistry commands_;
  console::Console console_ {
    observer_ptr { &commands_ },
    oxygen::testing::MakeTestPathFinder(),
  };
};

NOLINT_TEST_F(LightBenchConsole, ValidatesArgumentsDispatchesAndRetiresCommands)
{
  std::optional<LightBenchPreset> pending;
  unsigned resets = 0;
  const auto context = commands::CommandContext {
    .source = commands::CommandSource::kAutomation,
    .shipping_build = true,
  };
  {
    LightBenchConsoleBindings bindings(console_,
      {
        .select = [&](LightBenchPreset preset) { pending = preset; },
        .reset = [&] { ++resets; },
        .inspect = [] { return "owner snapshot"; },
      });
    EXPECT_EQ(console_.Complete("lightbench.").size(), 3U);
    EXPECT_NE(console_.Execute("lightbench.presets", context)
                .output.find("outdoor-daylight"),
      std::string::npos);
    EXPECT_EQ(console_.Execute("lightbench.preset invalid", context).status,
      commands::ExecutionStatus::kInvalidArguments);
    EXPECT_FALSE(pending);
    const auto queued = console_.Execute("lightbench.preset indoor", context);
    EXPECT_EQ(queued.status, commands::ExecutionStatus::kOk);
    EXPECT_TRUE(queued.output.starts_with("queued"));
    EXPECT_EQ(pending, LightBenchPreset::kIndoor);
    EXPECT_EQ(
      console_.Execute("lightbench.preset", context).output, "owner snapshot");
    EXPECT_EQ(console_.Execute("lightbench.reset extra", context).status,
      commands::ExecutionStatus::kInvalidArguments);
    EXPECT_EQ(resets, 0U);
    EXPECT_EQ(console_.Execute("lightbench.reset", context).status,
      commands::ExecutionStatus::kOk);
    EXPECT_EQ(resets, 1U);
    // Applying a queued preset and resetting the real scene are covered by
    // console_preset_and_settings in the in-app Test Engine suite.
  }
  EXPECT_TRUE(console_.Complete("lightbench.").empty());
  EXPECT_EQ(console_.Execute("lightbench.reset", context).status,
    commands::ExecutionStatus::kNotFound);
}

NOLINT_TEST_F(LightBenchConsole, FailedRegistrationRollsBackOnlyItsOwnCommands)
{
  const auto existing = commands_.Register({
    .name = "lightbench.reset",
    .help = "Existing owner",
    .flags = commands::CommandFlags::kNone,
    .handler = [](const auto&, const auto&) -> commands::CommandResult {
      return { .output = "existing" };
    },
  });
  ASSERT_TRUE(existing.IsValid());
  const auto construct = [&] {
    LightBenchConsoleBindings binding(console_,
      {
        .select = [](LightBenchPreset) { },
        .reset = [] { },
        .inspect = [] { return "ready"; },
      });
  };
  EXPECT_THROW(construct(), std::runtime_error);
  EXPECT_EQ(console_.Complete("lightbench.").size(), 1U);
  EXPECT_EQ(console_.Execute("lightbench.reset").output, "existing");
  EXPECT_EQ(console_.Execute("lightbench.presets").status,
    commands::ExecutionStatus::kNotFound);
}

} // namespace oxygen::examples::light_bench::testing
