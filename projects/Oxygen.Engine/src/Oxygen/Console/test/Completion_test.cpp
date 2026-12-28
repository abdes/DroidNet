//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Console/test/ConsoleTest.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::commands::CommandContext;
using oxygen::commands::CommandDefinition;
using oxygen::commands::CommandFlags;
using oxygen::commands::CommandResult;
using oxygen::commands::ExecutionStatus;
using oxygen::console::testing::ConsoleTest;

class ConsoleCompletion : public ConsoleTest { };

NOLINT_TEST_F(ConsoleCompletion, RanksByFrequencyAndRecency)
{
  ASSERT_TRUE(registry_
      .Register(CommandDefinition {
        .name = "r.reset",
        .help = "Reset",
        .flags = CommandFlags::kNone,
        .handler = [](const oxygen::commands::CommandArgs&,
                     const CommandContext&) -> CommandResult {
          return CommandResult {
            .status = ExecutionStatus::kOk, .output = {}, .error = {}
          };
        },
      })
      .IsValid());

  ASSERT_TRUE(registry_
      .Register(CommandDefinition {
        .name = "r.reload",
        .help = "Reload",
        .flags = CommandFlags::kNone,
        .handler = [](const oxygen::commands::CommandArgs&,
                     const CommandContext&) -> CommandResult {
          return CommandResult {
            .status = ExecutionStatus::kOk, .output = {}, .error = {}
          };
        },
      })
      .IsValid());

  EXPECT_EQ(console_.Execute("r.reload").status, ExecutionStatus::kOk);
  EXPECT_EQ(console_.Execute("r.reset").status, ExecutionStatus::kOk);
  EXPECT_EQ(console_.Execute("r.reload").status, ExecutionStatus::kOk);

  const auto completions = console_.Complete("r.re");
  ASSERT_GE(completions.size(), 2);
  EXPECT_EQ(completions[0].token, "r.reload");
  EXPECT_EQ(completions[1].token, "r.reset");
}

NOLINT_TEST_F(ConsoleCompletion, IsCaseInsensitive)
{
  ASSERT_TRUE(registry_
      .Register(CommandDefinition {
        .name = "sys.Exit",
        .help = "Exit",
        .flags = CommandFlags::kNone,
        .handler = [](const oxygen::commands::CommandArgs&,
                     const CommandContext&) -> CommandResult {
          return CommandResult {
            .status = ExecutionStatus::kOk, .output = {}, .error = {}
          };
        },
      })
      .IsValid());

  auto completions = console_.Complete("SYS.EX");
  ASSERT_EQ(completions.size(), 1);
  EXPECT_EQ(completions[0].token, "sys.Exit");

  completions = console_.Complete("sys.ex");
  ASSERT_EQ(completions.size(), 1);
  EXPECT_EQ(completions[0].token, "sys.Exit");
}

NOLINT_TEST_F(ConsoleCompletion, SupportsCyclingState)
{
  ASSERT_TRUE(registry_
      .Register(CommandDefinition {
        .name = "gfx.reload",
        .help = "Reload",
        .flags = CommandFlags::kNone,
        .handler = [](const oxygen::commands::CommandArgs&,
                     const CommandContext&) -> CommandResult {
          return CommandResult {
            .status = ExecutionStatus::kOk, .output = {}, .error = {}
          };
        },
      })
      .IsValid());
  ASSERT_TRUE(registry_
      .Register(CommandDefinition {
        .name = "gfx.reset",
        .help = "Reset",
        .flags = CommandFlags::kNone,
        .handler = [](const oxygen::commands::CommandArgs&,
                     const CommandContext&) -> CommandResult {
          return CommandResult {
            .status = ExecutionStatus::kOk, .output = {}, .error = {}
          };
        },
      })
      .IsValid());

  const auto start = console_.BeginCompletionCycle("gfx.re");
  ASSERT_NE(start, nullptr);

  const auto next = console_.NextCompletion();
  ASSERT_NE(next, nullptr);
  const auto wrapped = console_.NextCompletion();
  ASSERT_NE(wrapped, nullptr);
  const auto previous = console_.PreviousCompletion();
  ASSERT_NE(previous, nullptr);

  EXPECT_EQ(previous->token, next->token);
}

} // namespace
