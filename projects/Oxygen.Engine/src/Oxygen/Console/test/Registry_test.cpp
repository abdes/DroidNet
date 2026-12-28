//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <optional>

#include <Oxygen/Commands/Command.h>
#include <Oxygen/Console/CVar.h>
#include <Oxygen/Console/Completion.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Console/test/ConsoleTest.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::commands::CommandFlags;
using oxygen::commands::ExecutionStatus;
using oxygen::console::CompletionKind;
using oxygen::console::CVarFlags;
using oxygen::console::testing::ConsoleTest;

class ConsoleRegistry : public ConsoleTest { };

NOLINT_TEST_F(ConsoleRegistry, ListSymbolsReturnsAllVisibleSymbols)
{
  ASSERT_TRUE(console_
      .RegisterCVar({
        .name = "sys.val",
        .help = "Val",
        .default_value = int64_t { 0 },
        .flags = CVarFlags::kNone,
        .min_value = std::nullopt,
        .max_value = std::nullopt,
      })
      .IsValid());

  ASSERT_TRUE(registry_
      .Register({ .name = "sys.cmd",
        .help = "Cmd",
        .flags = CommandFlags::kNone,
        .handler = [](const auto&, const auto&) -> auto {
          return oxygen::commands::CommandResult {
            .status = ExecutionStatus::kOk, .output = {}, .error = {}
          };
        } })
      .IsValid());

  const auto symbols = console_.ListSymbols(false);
  ASSERT_GE(symbols.size(), 2);

  bool found_cvar = false;
  bool found_cmd = false;
  for (const auto& s : symbols) {
    if (s.token == "sys.val" && s.kind == CompletionKind::kCVar) {
      found_cvar = true;
    }
    if (s.token == "sys.cmd" && s.kind == CompletionKind::kCommand) {
      found_cmd = true;
    }
  }
  EXPECT_TRUE(found_cvar);
  EXPECT_TRUE(found_cmd);
}

NOLINT_TEST_F(ConsoleRegistry, CaptureExecutionRecords)
{
  EXPECT_EQ(console_.Execute("help").status, ExecutionStatus::kOk);
  EXPECT_EQ(console_.Execute("unknown.cmd").status, ExecutionStatus::kNotFound);

  const auto& records = console_.GetExecutionRecords();
  constexpr size_t kExpectedRecords = 2;
  ASSERT_EQ(records.size(), kExpectedRecords);
  EXPECT_EQ(records[0].line, "help");
  EXPECT_EQ(records[1].line, "unknown.cmd");

  console_.ClearExecutionRecords();
  EXPECT_TRUE(console_.GetExecutionRecords().empty());
}

NOLINT_TEST_F(ConsoleRegistry, PreventDuplicateRegistrations)
{
  const auto h1 = console_.RegisterCVar({
    .name = "test",
    .help = "Test",
    .default_value = int64_t { 0 },
    .flags = CVarFlags::kNone,
    .min_value = std::nullopt,
    .max_value = std::nullopt,
  });
  const auto h2 = console_.RegisterCVar({
    .name = "test",
    .help = "Test duplicate",
    .default_value = int64_t { 1 },
    .flags = CVarFlags::kNone,
    .min_value = std::nullopt,
    .max_value = std::nullopt,
  });

  EXPECT_TRUE(h1.IsValid());
  EXPECT_FALSE(h2.IsValid());
}

} // namespace
