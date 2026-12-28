//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include <Oxygen/Base/Finally.h>
#include <Oxygen/Base/Logging.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Console/CVar.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Console/StartupPlan.h>
#include <Oxygen/Console/test/ConsoleTest.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedLogCapture.h>

namespace {

using oxygen::commands::ExecutionStatus;
using oxygen::console::CVarDefinition;
using oxygen::console::CVarFlags;
using oxygen::console::CVarValue;
using oxygen::console::CVarValueOrigin;
using oxygen::console::testing::ConsoleTest;
using oxygen::testing::ScopedLogCapture;

class ConsoleCVar : public ConsoleTest { };

NOLINT_TEST_F(ConsoleCVar, HandlesAllSupportedTypes)
{
  // Bool
  ASSERT_TRUE(console_
      .RegisterCVar({
        .name = "b.test",
        .help = "Bool test",
        .default_value = false,
        .flags = CVarFlags::kNone,
        .min_value = std::nullopt,
        .max_value = std::nullopt,
      })
      .IsValid());

  // Int
  const int64_t initial_int = 42;
  ASSERT_TRUE(console_
      .RegisterCVar({
        .name = "i.test",
        .help = "Int test",
        .default_value = initial_int,
        .flags = CVarFlags::kNone,
        .min_value = std::nullopt,
        .max_value = std::nullopt,
      })
      .IsValid());

  // Float
  const double initial_float = 1.5;
  ASSERT_TRUE(console_
      .RegisterCVar({
        .name = "f.test",
        .help = "Float test",
        .default_value = initial_float,
        .flags = CVarFlags::kNone,
        .min_value = std::nullopt,
        .max_value = std::nullopt,
      })
      .IsValid());

  // String
  ASSERT_TRUE(console_
      .RegisterCVar({
        .name = "s.test",
        .help = "String test",
        .default_value = std::string("init"),
        .flags = CVarFlags::kNone,
        .min_value = std::nullopt,
        .max_value = std::nullopt,
      })
      .IsValid());

  EXPECT_EQ(console_.Execute("b.test true").status, ExecutionStatus::kOk);
  EXPECT_EQ(std::get<bool>(console_.FindCVar("b.test")->current_value), true);

  const int64_t target_int = 100;
  EXPECT_EQ(console_.Execute("i.test 100").status, ExecutionStatus::kOk);
  EXPECT_EQ(
    std::get<int64_t>(console_.FindCVar("i.test")->current_value), target_int);

  const double target_float = 2.25;
  EXPECT_EQ(console_.Execute("f.test 2.25").status, ExecutionStatus::kOk);
  EXPECT_EQ(
    std::get<double>(console_.FindCVar("f.test")->current_value), target_float);

  EXPECT_EQ(
    console_.Execute("s.test \"hello world\"").status, ExecutionStatus::kOk);
  EXPECT_EQ(std::get<std::string>(console_.FindCVar("s.test")->current_value),
    "hello world");
}

NOLINT_TEST_F(ConsoleCVar, RejectsInvalidTypeAndClampsBounds)
{
  const int64_t default_lights = 4;
  const double min_lights = 1.0;
  const double max_lights = 8.0;
  const auto int_handle = console_.RegisterCVar(CVarDefinition {
    .name = "sys.max_lights",
    .help = "Maximum visible lights",
    .default_value = default_lights,
    .flags = CVarFlags::kNone,
    .min_value = min_lights,
    .max_value = max_lights,
  });
  ASSERT_TRUE(int_handle.IsValid());

  {
    const auto result = console_.Execute("sys.max_lights 999");
    EXPECT_EQ(result.status, ExecutionStatus::kOk);
    const auto snapshot = console_.FindCVar("sys.max_lights");
    ASSERT_NE(snapshot, nullptr);
    ASSERT_TRUE(std::holds_alternative<int64_t>(snapshot->current_value));
    EXPECT_EQ(std::get<int64_t>(snapshot->current_value),
      static_cast<int64_t>(max_lights));
  }

  {
    const auto result = console_.Execute("sys.max_lights -5");
    EXPECT_EQ(result.status, ExecutionStatus::kOk);
    const auto snapshot = console_.FindCVar("sys.max_lights");
    ASSERT_NE(snapshot, nullptr);
    ASSERT_TRUE(std::holds_alternative<int64_t>(snapshot->current_value));
    EXPECT_EQ(std::get<int64_t>(snapshot->current_value),
      static_cast<int64_t>(min_lights));
  }

  {
    const auto result = console_.Execute("sys.max_lights nope");
    EXPECT_EQ(result.status, ExecutionStatus::kInvalidArguments);
  }
}

//! Command lines give startup values as text; they are parsed for the
//! variable's type when it registers, and unparsable text is ignored.
NOLINT_TEST_F(ConsoleCVar, TextStartupValuesAreParsedForTheType)
{
  oxygen::console::ConsoleStartupPlan plan;
  plan.Set("r.enabled", std::string_view { "true" });
  plan.Set("r.count", std::string_view { "7" });
  plan.Set("r.scale", std::string_view { "0.5" });
  plan.Set("r.broken", std::string_view { "maybe" });
  console_.ApplyStartupPlan(plan);

  const auto define = [this](const char* name, CVarValue value) -> void {
    ASSERT_TRUE(console_
        .RegisterCVar(CVarDefinition {
          .name = name,
          .help = "test",
          .default_value = std::move(value),
          .flags = CVarFlags::kNone,
          .min_value = std::nullopt,
          .max_value = std::nullopt,
        })
        .IsValid());
  };
  define("r.enabled", false);
  define("r.count", int64_t { 1 });
  define("r.scale", 1.0);

  const ScopedLogCapture warnings("BrokenValue", loguru::Verbosity_WARNING);
  define("r.broken", false);
  EXPECT_FALSE(warnings.Messages().empty());

  EXPECT_TRUE(std::get<bool>(console_.FindCVar("r.enabled")->current_value));
  EXPECT_EQ(std::get<int64_t>(console_.FindCVar("r.count")->current_value), 7);
  EXPECT_DOUBLE_EQ(
    std::get<double>(console_.FindCVar("r.scale")->current_value), 0.5);
  EXPECT_FALSE(std::get<bool>(console_.FindCVar("r.broken")->current_value));
}

NOLINT_TEST_F(ConsoleCVar, StringWithAllowedValuesRejectsOthers)
{
  oxygen::console::ConsoleStartupPlan plan;
  plan.Set("view.mode", std::string_view { "bogus" });
  console_.ApplyStartupPlan(plan);

  const ScopedLogCapture warnings("BogusValue", loguru::Verbosity_WARNING);
  ASSERT_TRUE(console_
      .RegisterCVar(CVarDefinition {
        .name = "view.mode",
        .help = "View mode",
        .default_value = std::string("lit"),
        .flags = CVarFlags::kNone,
        .min_value = std::nullopt,
        .max_value = std::nullopt,
        .allowed_values = { "lit", "unlit" },
      })
      .IsValid());
  const auto current = [this] -> std::string {
    return std::get<std::string>(console_.FindCVar("view.mode")->current_value);
  };

  // The startup value is not allowed, so the default stays.
  EXPECT_EQ(current(), "lit");
  EXPECT_FALSE(warnings.Messages().empty());

  EXPECT_EQ(console_.Execute("view.mode unlit").status, ExecutionStatus::kOk);
  EXPECT_EQ(current(), "unlit");

  const auto rejected = console_.Execute("view.mode wireframe");
  EXPECT_EQ(rejected.status, ExecutionStatus::kInvalidArguments);
  EXPECT_NE(rejected.error.find("lit, unlit"), std::string::npos);
  EXPECT_EQ(current(), "unlit");

  const std::array<std::string_view, 1> args { "+view.mode=nope" };
  EXPECT_EQ(console_.ApplyCommandLineOverrides(args).status,
    ExecutionStatus::kInvalidArguments);
  EXPECT_EQ(current(), "unlit");
}

NOLINT_TEST_F(ConsoleCVar, ReadOnlyCVarsCannotBeModified)
{
  ASSERT_TRUE(console_
      .RegisterCVar({
        .name = "sys.version",
        .help = "Engine version",
        .default_value = std::string("1.0.0"),
        .flags = CVarFlags::kReadOnly,
        .min_value = std::nullopt,
        .max_value = std::nullopt,
      })
      .IsValid());

  const ScopedLogCapture warnings("ReadOnly", loguru::Verbosity_WARNING);
  const auto result = console_.Execute("sys.version \"2.0.0\"");
  EXPECT_EQ(result.status, ExecutionStatus::kDenied);
  EXPECT_FALSE(warnings.Messages().empty());
  EXPECT_EQ(
    std::get<std::string>(console_.FindCVar("sys.version")->current_value),
    "1.0.0");
}

NOLINT_TEST_F(ConsoleCVar, LatchedCVarsUpdateOnApply)
{
  ASSERT_TRUE(console_
      .RegisterCVar({
        .name = "r.latched",
        .help = "Latched test",
        .default_value = int64_t { 0 },
        .flags = CVarFlags::kLatched,
        .min_value = std::nullopt,
        .max_value = std::nullopt,
      })
      .IsValid());

  EXPECT_EQ(console_.Execute("r.latched 1").status, ExecutionStatus::kOk);
  EXPECT_EQ(
    std::get<int64_t>(console_.FindCVar("r.latched")->current_value), 0);
  EXPECT_EQ(console_.FindCVar("r.latched")->current_origin,
    CVarValueOrigin::kAppDefault);
  const auto latched = console_.FindCVar("r.latched")->latched_value;
  ASSERT_HAS_VALUE(latched);
  EXPECT_EQ(latched, oxygen::console::CVarValue { int64_t { 1 } });

  EXPECT_EQ(console_.ApplyLatchedCVars(), 1U);
  EXPECT_EQ(
    std::get<int64_t>(console_.FindCVar("r.latched")->current_value), 1);
  EXPECT_EQ(console_.FindCVar("r.latched")->current_origin,
    CVarValueOrigin::kRuntimeExplicit);
}

//! No change to a variable goes unseen, and neither does one that is ignored.
NOLINT_TEST_F(ConsoleCVar, LogsAppliedAndIgnoredChangesAtInfo)
{
  const auto saved_verbosity = loguru::g_global_verbosity;
  const auto restore_verbosity = oxygen::Finally([saved_verbosity] -> void {
    loguru::g_global_verbosity = saved_verbosity;
  });
  loguru::g_global_verbosity = loguru::Verbosity_INFO;

  ScopedLogCapture capture("console_cvar_info_logs", loguru::Verbosity_INFO);
  ASSERT_TRUE(console_
      .RegisterCVar({
        .name = "r.trace",
        .help = "Trace logging test",
        .default_value = int64_t { 1 },
        .flags = CVarFlags::kNone,
        .min_value = std::nullopt,
        .max_value = std::nullopt,
      })
      .IsValid());

  capture.Clear();
  ASSERT_EQ(console_.Execute("r.trace 2").status, ExecutionStatus::kOk);
  EXPECT_FALSE(capture.Messages().empty());

  capture.Clear();
  auto startup_plan = oxygen::console::ConsoleStartupPlan {};
  startup_plan.Set("r.trace", int64_t { 3 });
  console_.ApplyStartupPlan(startup_plan);

  EXPECT_FALSE(capture.Messages().empty());
}

} // namespace
