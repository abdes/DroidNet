//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <optional>

#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Console/CVar.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Console/test/ConsoleTest.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::commands::CommandContext;
using oxygen::commands::CommandFlags;
using oxygen::commands::CommandResult;
using oxygen::commands::ExecutionStatus;
using oxygen::console::CVarFlags;
using oxygen::console::testing::ConsoleTest;

class ConsoleExecution : public ConsoleTest { };

NOLINT_TEST_F(ConsoleExecution, SupportsCommandChaining)
{
  bool was_called = false;

  ASSERT_TRUE(console_
      .RegisterCVar({
        .name = "sys.val",
        .help = "System value",
        .default_value = int64_t { 1 },
        .flags = CVarFlags::kNone,
        .min_value = std::nullopt,
        .max_value = std::nullopt,
      })
      .IsValid());

  ASSERT_TRUE(registry_
      .Register({
        .name = "sys.mark",
        .help = "Mark command",
        .flags = CommandFlags::kNone,
        .handler = [&was_called](const oxygen::commands::CommandArgs&,
                     const CommandContext&) -> CommandResult {
          was_called = true;
          return CommandResult {
            .status = ExecutionStatus::kOk, .output = {}, .error = {}
          };
        },
      })
      .IsValid());

  const auto result = console_.Execute("sys.val 4; sys.mark");
  EXPECT_EQ(result.status, ExecutionStatus::kOk);
  EXPECT_TRUE(was_called);
  EXPECT_EQ(std::get<int64_t>(console_.FindCVar("sys.val")->current_value), 4);
}

NOLINT_TEST_F(ConsoleExecution, HandlesExecutionErrorsInChains)
{
  int call_count = 0;
  ASSERT_TRUE(registry_
      .Register({
        .name = "cmd.inc",
        .help = "Increment",
        .flags = CommandFlags::kNone,
        .handler = [&call_count](const oxygen::commands::CommandArgs&,
                     const CommandContext&) -> CommandResult {
          call_count++;
          return CommandResult {
            .status = ExecutionStatus::kOk, .output = {}, .error = {}
          };
        },
      })
      .IsValid());

  ASSERT_TRUE(registry_
      .Register({
        .name = "cmd.fail",
        .help = "Fails",
        .handler = [](const oxygen::commands::CommandArgs&,
                     const CommandContext&) -> CommandResult {
          return CommandResult::Failure(ExecutionStatus::kError, "failed");
        },
      })
      .IsValid());

  // The whole line is checked before anything runs: a typo runs nothing.
  const auto unknown = console_.Execute("cmd.inc; unknown.cmd; cmd.inc");
  EXPECT_EQ(unknown.status, ExecutionStatus::kNotFound);
  EXPECT_EQ(call_count, 0);

  // A command that fails while running stops the rest of the line.
  const auto failed = console_.Execute("cmd.inc; cmd.fail; cmd.inc");
  EXPECT_EQ(failed.status, ExecutionStatus::kError);
  EXPECT_EQ(call_count, 1);
}

NOLINT_TEST_F(ConsoleExecution, ProvidesBuiltinHelpFindAndList)
{
  ASSERT_TRUE(registry_
      .Register({
        .name = "sys.custom",
        .help = "Custom command help",
        .flags = CommandFlags::kNone,
        .handler = [](const oxygen::commands::CommandArgs&,
                     const CommandContext&) -> CommandResult {
          return CommandResult {
            .status = ExecutionStatus::kOk, .output = {}, .error = {}
          };
        },
      })
      .IsValid());

  const auto list_result = console_.Execute("list commands");
  EXPECT_EQ(list_result.status, ExecutionStatus::kOk);
  EXPECT_NE(list_result.output.find("sys.custom"), std::string::npos);

  const auto help_result = console_.Execute("help sys.custom");
  EXPECT_EQ(help_result.status, ExecutionStatus::kOk);
  EXPECT_NE(help_result.output.find("Custom command help"), std::string::npos);

  const auto find_result = console_.Execute("find custom");
  EXPECT_EQ(find_result.status, ExecutionStatus::kOk);
  EXPECT_NE(find_result.output.find("sys.custom"), std::string::npos);
}

} // namespace
