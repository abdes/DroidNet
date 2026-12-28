//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <string>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Console/test/ConsoleTest.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/TestPathFinder.h>

namespace {

using oxygen::commands::ExecutionStatus;
using oxygen::console::Console;
using oxygen::console::testing::ConsoleFilesTest;
using oxygen::console::testing::ConsoleTest;

class ConsoleHistory : public ConsoleTest { };
class ConsoleHistoryFiles : public ConsoleFilesTest { };

NOLINT_TEST_F(ConsoleHistory, RecordsExecutedLines)
{
  EXPECT_EQ(console_.Execute("help").status, ExecutionStatus::kOk);
  EXPECT_EQ(console_.Execute("list commands").status, ExecutionStatus::kOk);

  const auto& entries = console_.GetHistory();
  ASSERT_EQ(entries.size(), 2);
  EXPECT_EQ(entries[0], "help");
  EXPECT_EQ(entries[1], "list commands");
}

NOLINT_TEST_F(ConsoleHistory, DoesNotRecordDuplicateConsecutiveLines)
{
  EXPECT_EQ(console_.Execute("help").status, ExecutionStatus::kOk);
  EXPECT_EQ(console_.Execute("help").status, ExecutionStatus::kOk);

  const auto& entries = console_.GetHistory();
  EXPECT_EQ(entries.size(), 1);
  EXPECT_EQ(entries[0], "help");
}

//! Only lines typed in the console are history.
NOLINT_TEST_F(ConsoleHistory, RecordsOnlyLocalConsoleLines)
{
  EXPECT_EQ(console_.Execute("help").status, ExecutionStatus::kOk);
  EXPECT_EQ(console_
              .Execute("list commands",
                oxygen::commands::CommandContext {
                  .source = oxygen::commands::CommandSource::kAutomation,
                })
              .status,
    ExecutionStatus::kOk);

  const auto& entries = console_.GetHistory();
  ASSERT_EQ(entries.size(), 1);
  EXPECT_EQ(entries[0], "help");
}

NOLINT_TEST_F(ConsoleHistory, RespectsCapacity)
{
  constexpr size_t kHistoryCapacity = 32;
  oxygen::commands::CommandRegistry command_registry;
  Console console { oxygen::observer_ptr { &command_registry },
    oxygen::testing::MakeTestPathFinder(), kHistoryCapacity };

  // Register commands so they don't fail with kNotFound
  constexpr int kTotalCommands = 40;
  for (int i = 0; i < kTotalCommands; ++i) {
    ASSERT_TRUE(command_registry
        .Register({ .name = "cmd" + std::to_string(i),
          .help = "dummy",
          .flags = oxygen::commands::CommandFlags::kNone,
          .handler = [](const auto&, const auto&) -> auto {
            return oxygen::commands::CommandResult { .status
              = oxygen::commands::ExecutionStatus::kOk,
              .output = {},
              .error = {} };
          } })
        .IsValid());
  }

  for (int i = 0; i < kTotalCommands; ++i) {
    EXPECT_EQ(
      console.Execute("cmd" + std::to_string(i)).status, ExecutionStatus::kOk);
  }

  const auto& entries = console.GetHistory();
  EXPECT_EQ(entries.size(), kHistoryCapacity);
  EXPECT_EQ(entries.front(), "cmd8");
  EXPECT_EQ(entries.back(), "cmd39");
}

NOLINT_TEST_F(ConsoleHistoryFiles, PersistsAcrossSessions)
{
  for (const auto* name : { "cmd1", "cmd2" }) {
    ASSERT_TRUE(registry_
        .Register({
          .name = name,
          .help = "dummy",
          .flags = oxygen::commands::CommandFlags::kNone,
          .handler = [](const auto&, const auto&) -> auto {
            return oxygen::commands::CommandResult {
              .status = ExecutionStatus::kOk,
              .output = {},
              .error = {},
            };
          },
        })
        .IsValid());
    EXPECT_EQ(console_.Execute(name).status, ExecutionStatus::kOk);
  }
  EXPECT_EQ(console_.SaveHistory().status, ExecutionStatus::kOk);

  oxygen::commands::CommandRegistry next_registry;
  Console next_session {
    oxygen::observer_ptr { &next_registry },
    path_finder_,
  };
  EXPECT_EQ(next_session.LoadHistory().status, ExecutionStatus::kOk);
  const auto& entries = next_session.GetHistory();
  ASSERT_EQ(entries.size(), 2);
  EXPECT_EQ(entries[0], "cmd1");
  EXPECT_EQ(entries[1], "cmd2");
}

} // namespace
