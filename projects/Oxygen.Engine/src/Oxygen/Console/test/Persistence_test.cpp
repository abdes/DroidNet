//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Console/CVar.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Console/StartupPlan.h>
#include <Oxygen/Console/test/ConsoleTest.h>
#include <Oxygen/Serio/AtomicFile.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/ScopedLogCapture.h>

namespace {

using nlohmann::json;
using oxygen::PathFinder;
using oxygen::commands::ExecutionStatus;
using oxygen::console::ArchiveSaveMode;
using oxygen::console::Console;
using oxygen::console::ConsoleStartupPlan;
using oxygen::console::CVarDefinition;
using oxygen::console::CVarFlags;
using oxygen::console::CVarRegistrationOptions;
using oxygen::console::CVarValueOrigin;
using oxygen::console::StampedCVarValue;
using oxygen::console::testing::ConsoleFilesTest;
using oxygen::testing::ScopedLogCapture;

class ConsolePersistence : public ConsoleFilesTest { };

auto WriteArchivedInt(const PathFinder& path_finder,
  const std::string_view name, const int64_t value) -> void
{
  json payload = json::object();
  payload["version"] = 1;
  payload["cvars"] = json::array({
    json::object({
      { "name", name },
      { "type", "Int" },
      { "value", value },
    }),
  });

  const auto archive_path = path_finder.CVarsArchivePath();
  std::filesystem::create_directories(archive_path.parent_path());
  std::ofstream stream(archive_path);
  stream << payload.dump(2);
}

auto ReadArchivedInt(const PathFinder& path_finder, const std::string_view name)
  -> std::optional<int64_t>
{
  std::ifstream stream(path_finder.CVarsArchivePath());
  if (!stream.is_open()) {
    return std::nullopt;
  }

  json payload;
  stream >> payload;
  if (!payload.is_object() || !payload.contains("cvars")
    || !payload["cvars"].is_array()) {
    return std::nullopt;
  }

  for (const auto& entry : payload["cvars"]) {
    if (!entry.is_object() || !entry.contains("name")
      || !entry["name"].is_string() || entry["name"].get<std::string>() != name
      || !entry.contains("value") || !entry["value"].is_number_integer()) {
      continue;
    }
    return entry["value"].get<int64_t>();
  }
  return std::nullopt;
}

auto RegisterArchivedInt(Console& console, const std::string_view name,
  const int64_t default_value, const CVarRegistrationOptions& options = {})
  -> void
{
  ASSERT_TRUE(console
      .RegisterCVar(
        CVarDefinition {
          .name = std::string(name),
          .help = "test cvar",
          .default_value = default_value,
          .flags = CVarFlags::kArchive,
          .min_value = std::nullopt,
          .max_value = std::nullopt,
        },
        options)
      .IsValid());
}

NOLINT_TEST_F(ConsolePersistence, PersistedPreferenceBeatsAppDefault)
{
  WriteArchivedInt(path_finder_, "r.quality", 2);

  RegisterArchivedInt(console_, "r.quality", 1, CVarRegistrationOptions {
    .initial = StampedCVarValue {
      .value = int64_t { 5 },
      .origin = CVarValueOrigin::kAppDefault,
    },
  });

  EXPECT_EQ(console_.LoadArchiveCVars().status, ExecutionStatus::kOk);
  const auto snapshot = console_.FindCVar("r.quality");
  ASSERT_NE(snapshot, nullptr);
  EXPECT_EQ(std::get<int64_t>(snapshot->current_value), 2);
  EXPECT_EQ(snapshot->current_origin, CVarValueOrigin::kPersistedPreference);
}

NOLINT_TEST_F(
  ConsolePersistence, StartupExplicitBeatsPersistedPreferenceForSession)
{
  WriteArchivedInt(path_finder_, "r.quality", 2);

  RegisterArchivedInt(console_, "r.quality", 1);
  auto startup_plan = ConsoleStartupPlan {};
  startup_plan.Set("r.quality", int64_t { 7 });
  console_.ApplyStartupPlan(startup_plan);

  EXPECT_EQ(console_.LoadArchiveCVars().status, ExecutionStatus::kOk);
  const auto snapshot = console_.FindCVar("r.quality");
  ASSERT_NE(snapshot, nullptr);
  EXPECT_EQ(std::get<int64_t>(snapshot->current_value), 7);
  EXPECT_EQ(snapshot->current_origin, CVarValueOrigin::kStartupExplicit);
}

NOLINT_TEST_F(
  ConsolePersistence, AutomaticSaveDoesNotPromoteStartupOnlyOverride)
{
  WriteArchivedInt(path_finder_, "r.quality", 2);

  RegisterArchivedInt(console_, "r.quality", 1);
  auto startup_plan = ConsoleStartupPlan {};
  startup_plan.Set("r.quality", int64_t { 7 });
  console_.ApplyStartupPlan(startup_plan);
  ASSERT_EQ(console_.LoadArchiveCVars().status, ExecutionStatus::kOk);

  EXPECT_EQ(console_.SaveArchiveCVars(ArchiveSaveMode::kAutomatic).status,
    ExecutionStatus::kOk);
  EXPECT_EQ(ReadArchivedInt(path_finder_, "r.quality"), 2);
}

NOLINT_TEST_F(
  ConsolePersistence, RuntimeExplicitOverwritesArchiveOnAutomaticSave)
{
  WriteArchivedInt(path_finder_, "r.quality", 2);

  RegisterArchivedInt(console_, "r.quality", 1);
  ASSERT_EQ(console_.LoadArchiveCVars().status, ExecutionStatus::kOk);
  ASSERT_EQ(console_.Execute("r.quality 9").status, ExecutionStatus::kOk);

  const auto snapshot = console_.FindCVar("r.quality");
  ASSERT_NE(snapshot, nullptr);
  EXPECT_EQ(snapshot->current_origin, CVarValueOrigin::kRuntimeExplicit);

  EXPECT_EQ(console_.SaveArchiveCVars(ArchiveSaveMode::kAutomatic).status,
    ExecutionStatus::kOk);
  EXPECT_EQ(ReadArchivedInt(path_finder_, "r.quality"), 9);
}

NOLINT_TEST_F(ConsolePersistence, ExplicitSavePromotesCurrentLiveValue)
{
  WriteArchivedInt(path_finder_, "r.quality", 2);

  RegisterArchivedInt(console_, "r.quality", 1);
  auto startup_plan = ConsoleStartupPlan {};
  startup_plan.Set("r.quality", int64_t { 7 });
  console_.ApplyStartupPlan(startup_plan);
  ASSERT_EQ(console_.LoadArchiveCVars().status, ExecutionStatus::kOk);

  EXPECT_EQ(console_.SaveArchiveCVars(ArchiveSaveMode::kExplicit).status,
    ExecutionStatus::kOk);
  EXPECT_EQ(ReadArchivedInt(path_finder_, "r.quality"), 7);
}

NOLINT_TEST_F(
  ConsolePersistence, LateRegistrationAppliesCachedPersistedPreference)
{
  WriteArchivedInt(path_finder_, "r.quality", 2);

  ASSERT_EQ(console_.LoadArchiveCVars().status, ExecutionStatus::kOk);
  RegisterArchivedInt(console_, "r.quality", 1);

  const auto snapshot = console_.FindCVar("r.quality");
  ASSERT_NE(snapshot, nullptr);
  EXPECT_EQ(std::get<int64_t>(snapshot->current_value), 2);
  EXPECT_EQ(snapshot->current_origin, CVarValueOrigin::kPersistedPreference);
}

NOLINT_TEST_F(
  ConsolePersistence, LateRegistrationPreservesHigherPrecedenceStartupExplicit)
{
  WriteArchivedInt(path_finder_, "r.quality", 2);

  auto startup_plan = ConsoleStartupPlan {};
  startup_plan.Set("r.quality", int64_t { 7 });
  console_.ApplyStartupPlan(startup_plan);
  ASSERT_EQ(console_.LoadArchiveCVars().status, ExecutionStatus::kOk);
  RegisterArchivedInt(console_, "r.quality", 1);

  const auto snapshot = console_.FindCVar("r.quality");
  ASSERT_NE(snapshot, nullptr);
  EXPECT_EQ(std::get<int64_t>(snapshot->current_value), 7);
  EXPECT_EQ(snapshot->current_origin, CVarValueOrigin::kStartupExplicit);
}

NOLINT_TEST_F(ConsolePersistence, CommandLineOverridesUseStartupExplicitOrigin)
{
  RegisterArchivedInt(console_, "r.quality", 1);

  const std::vector<std::string_view> args { "+r.quality=4" };
  const auto result = console_.ApplyCommandLineOverrides(args);
  EXPECT_EQ(result.status, ExecutionStatus::kOk);

  const auto snapshot = console_.FindCVar("r.quality");
  ASSERT_NE(snapshot, nullptr);
  EXPECT_EQ(std::get<int64_t>(snapshot->current_value), 4);
  EXPECT_EQ(snapshot->current_origin, CVarValueOrigin::kStartupExplicit);
}

NOLINT_TEST_F(ConsolePersistence, ExplicitSaveDoesNotPromoteAppForcedValue)
{
  WriteArchivedInt(path_finder_, "r.quality", 2);

  ASSERT_EQ(console_.LoadArchiveCVars().status, ExecutionStatus::kOk);
  RegisterArchivedInt(console_, "r.quality", 1, CVarRegistrationOptions {
    .initial = StampedCVarValue {
      .value = int64_t { 11 },
      .origin = CVarValueOrigin::kAppForced,
    },
  });

  const auto snapshot = console_.FindCVar("r.quality");
  ASSERT_NE(snapshot, nullptr);
  EXPECT_EQ(std::get<int64_t>(snapshot->current_value), 11);
  EXPECT_EQ(snapshot->current_origin, CVarValueOrigin::kAppForced);

  EXPECT_EQ(console_.SaveArchiveCVars(ArchiveSaveMode::kExplicit).status,
    ExecutionStatus::kOk);
  EXPECT_EQ(ReadArchivedInt(path_finder_, "r.quality"), 2);
}

//! A save replaces the archive while a reader holds the old one open, sharing
//! deletion; the reader keeps the bytes it opened.
NOLINT_TEST_F(ConsolePersistence, SaveReplacesAnArchiveAReaderHasOpen)
{
  WriteArchivedInt(path_finder_, "r.quality", 2);

  RegisterArchivedInt(console_, "r.quality", 1);
  ASSERT_EQ(console_.LoadArchiveCVars().status, ExecutionStatus::kOk);
  ASSERT_EQ(console_.Execute("r.quality 9").status, ExecutionStatus::kOk);

  const auto reader
    = oxygen::serio::OpenPublishedFile(path_finder_.CVarsArchivePath());
  ASSERT_HAS_VALUE(reader);

  EXPECT_EQ(console_.SaveArchiveCVars(ArchiveSaveMode::kAutomatic).status,
    ExecutionStatus::kOk);
  EXPECT_EQ(ReadArchivedInt(path_finder_, "r.quality"), 9);
}

//! What is typed and what a remote client sets are saved alike, for the next
//! session.
NOLINT_TEST_F(ConsolePersistence, SavesWhatAPersonOrARemoteClientHasSet)
{
  using oxygen::commands::CommandSource;
  RegisterArchivedInt(console_, "r.typed", 1);
  RegisterArchivedInt(console_, "r.remote", 1);
  ASSERT_EQ(
    console_.Execute("r.typed 2", { .source = CommandSource::kLocalConsole })
      .status,
    ExecutionStatus::kOk);
  ASSERT_EQ(
    console_.Execute("r.remote 3", { .source = CommandSource::kRemote }).status,
    ExecutionStatus::kOk);
  ASSERT_EQ(console_.SaveArchiveCVars().status, ExecutionStatus::kOk);

  oxygen::commands::CommandRegistry next_registry;
  Console next { oxygen::observer_ptr { &next_registry }, path_finder_ };
  RegisterArchivedInt(next, "r.typed", 1);
  RegisterArchivedInt(next, "r.remote", 1);
  ASSERT_EQ(next.LoadArchiveCVars().status, ExecutionStatus::kOk);

  EXPECT_EQ(std::get<int64_t>(next.FindCVar("r.typed")->current_value), 2);
  EXPECT_EQ(std::get<int64_t>(next.FindCVar("r.remote")->current_value), 3);
}

//! In an empty workspace there is nothing to load, and nothing changes.
NOLINT_TEST_F(ConsolePersistence, AnEmptyWorkspaceLeavesTheUsualValues)
{
  RegisterArchivedInt(console_, "r.quality", 5);

  EXPECT_EQ(console_.LoadArchiveCVars().status, ExecutionStatus::kNotFound);

  EXPECT_EQ(
    std::get<int64_t>(console_.FindCVar("r.quality")->current_value), 5);
}

//! A folder that cannot be written is an error of the save, not a crash.
NOLINT_TEST_F(ConsolePersistence, SavingFailsWhereNothingCanBeWritten)
{
  // A file is where the folder of the settings has to be.
  std::ofstream(
    path_finder_.Workspace().Folder(oxygen::WorkspaceFolder::kSettings))
    << "not a folder";
  RegisterArchivedInt(console_, "r.quality", 1);

  ScopedLogCapture errors("CannotSave", loguru::Verbosity_ERROR);
  EXPECT_EQ(console_.SaveArchiveCVars().status, ExecutionStatus::kError);
  EXPECT_FALSE(errors.Messages().empty());

  errors.Clear();
  EXPECT_EQ(console_.SaveHistory().status, ExecutionStatus::kError);
  EXPECT_FALSE(errors.Messages().empty());
}

} // namespace
