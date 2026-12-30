//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Config/PathFinder.h>
#include <Oxygen/Console/CVar.h>
#include <Oxygen/Console/Completion.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Console/Internal/CompletionCycle.h>
#include <Oxygen/Console/Internal/History.h>
#include <Oxygen/Console/StartupPlan.h>

namespace oxygen::console {

//! Console variables, and the console's text front end over commands.
/*!
 The registry owns console variables (registration, latching, persistence,
 startup values) and turns console lines into command invocations. Commands
 themselves live in a `commands::CommandRegistry`; this registry adds the
 console built-ins (`help`, `find`, `cvar.*`) to it and
 removes them again when destroyed.
*/
class Registry final {
public:
  explicit Registry(observer_ptr<commands::CommandRegistry> commands,
    PathFinder path_finder, size_t history_capacity);
  ~Registry();

  OXYGEN_MAKE_NON_COPYABLE(Registry)
  OXYGEN_MAKE_NON_MOVABLE(Registry)

  [[nodiscard]] auto RegisterCVar(CVarDefinition definition,
    const CVarRegistrationOptions& options = {}) -> CVarHandle;
  [[nodiscard]] auto FindCVar(std::string_view name) const
    -> observer_ptr<const CVarSnapshot>;
  [[nodiscard]] auto Commands() const noexcept
    -> observer_ptr<commands::CommandRegistry>
  {
    return commands_;
  }

  [[nodiscard]] auto SetCVarFromText(const Console::SetCVarRequest& request,
    const commands::CommandContext& context = {}) -> commands::CommandResult;
  auto ApplyStartupPlan(const ConsoleStartupPlan& startup_plan) -> void;
  [[nodiscard]] auto ApplyLatchedCVars() -> size_t;
  [[nodiscard]] auto SaveArchiveCVars(ArchiveSaveMode mode
    = ArchiveSaveMode::kAutomatic) -> commands::CommandResult;
  [[nodiscard]] auto LoadArchiveCVars(
    const commands::CommandContext& context = commands::CommandContext {
      .source = commands::CommandSource::kConfigFile,
      .shipping_build = false,
    }) -> commands::CommandResult;
  [[nodiscard]] auto ApplyCommandLineOverrides(
    std::span<const std::string_view> arguments,
    const commands::CommandContext& context = commands::CommandContext {
      .source = commands::CommandSource::kAutomation,
      .shipping_build = false,
    }) -> commands::CommandResult;
  [[nodiscard]] auto SaveHistory() const -> commands::CommandResult;
  [[nodiscard]] auto LoadHistory() -> commands::CommandResult;
  [[nodiscard]] auto ListSymbols(bool include_hidden = false) const
    -> std::vector<ConsoleSymbol>;

  auto SetSourcePolicy(commands::CommandSource source,
    const Console::SourcePolicy& policy) -> void;

  //! Parse a console line (commands separated by `;`) into invocations; a
  //! variable name alone reads it (`cvar.get`), followed by a value sets it
  //! (`cvar.set`).
  [[nodiscard]] auto Parse(std::string_view line) const
    -> Result<std::vector<commands::CommandInvocation>,
      commands::CommandResult>;
  //! Run a console line synchronously; an asynchronous command in it returns
  //! `kPending` (a command dispatcher runs those).
  [[nodiscard]] auto Execute(std::string_view line,
    const commands::CommandContext& context = {}) -> commands::CommandResult;
  //! Record a line typed in the console, for history and completion ranking.
  auto RecordHistory(std::string_view line) -> void;
  //! Record the outcome of a line, for console output.
  auto RecordExecution(std::string line, commands::CommandResult result)
    -> void;
  //! Record a command of a line that ran successfully, for completion
  //! ranking.
  auto RecordUsage(const commands::CommandInvocation& invocation) -> void;
  [[nodiscard]] auto Complete(std::string_view prefix) const
    -> std::vector<CompletionCandidate>;
  [[nodiscard]] auto BeginCompletionCycle(std::string_view prefix)
    -> observer_ptr<const CompletionCandidate>;
  [[nodiscard]] auto NextCompletion()
    -> observer_ptr<const CompletionCandidate>;
  [[nodiscard]] auto PreviousCompletion()
    -> observer_ptr<const CompletionCandidate>;
  [[nodiscard]] auto CurrentCompletion() const
    -> observer_ptr<const CompletionCandidate>;

  [[nodiscard]] auto GetHistory() const noexcept
    -> const std::vector<std::string>&;
  [[nodiscard]] auto GetExecutionRecords() const
    -> const std::vector<Console::ExecutionRecord>&;
  auto ClearExecutionRecords() -> void;

private:
  struct CompletionUsage {
    uint64_t frequency { 0 };
    uint64_t last_used_tick { 0 };
  };

  struct CVarEntry {
    CVarSnapshot snapshot;
    uint32_t id { 0 };
    std::optional<CVarValueOrigin> latched_origin;
    std::optional<CVarValueOrigin> restart_origin;
    std::optional<CVarValue> persisted_value;
  };

  enum class ApplyValueDisposition : uint8_t {
    kSilent,
    kReport,
  };

  struct ApplyValueResult {
    commands::CommandResult result;
    bool applied { false };
  };

  //! Commands and variables with the pattern in their name or their help:
  //! commands first, each kind by name. Hidden variables are not among them.
  [[nodiscard]] auto FindSymbols(const std::string& pattern) const
    -> commands::CommandResult;

  //! A line whose command takes the rest of it as it was typed.
  struct VerbatimLine {
    std::string command;
    std::string parameter;
    std::string text;
  };

  [[nodiscard]] auto FindVerbatim(std::string_view line) const
    -> std::optional<VerbatimLine>;
  void RegisterBuiltinCommands();
  //! The answer to a change that is not allowed; nothing when it is.
  [[nodiscard]] auto RefuseChange(const CVarDefinition& definition,
    const commands::CommandContext& context) const
    -> std::optional<commands::CommandResult>;
  [[nodiscard]] auto IsCVarMutationAllowed(const CVarDefinition& definition,
    const commands::CommandContext& context) const -> bool;
  [[nodiscard]] auto SourcePolicyFor(commands::CommandSource source) const
    -> const Console::SourcePolicy&;

  [[nodiscard]] static auto TryParseValue(
    const CVarValue& hint, std::string_view text, CVarValue& out_value) -> bool;
  static auto ClampValue(const CVarDefinition& definition, CVarValue& value)
    -> void;
  [[nodiscard]] static auto ValueToString(const CVarValue& value)
    -> std::string;
  [[nodiscard]] static auto OriginRank(CVarValueOrigin origin) noexcept -> int;
  //! `requester` says in the log who asks for the value.
  [[nodiscard]] auto ApplyStampedValue(CVarEntry& cvar,
    const StampedCVarValue& stamped_value, std::string_view requester,
    ApplyValueDisposition disposition) -> ApplyValueResult;
  auto ApplyCachedStartupValue(CVarEntry& cvar) -> bool;
  auto ApplyCachedPersistedValue(CVarEntry& cvar) -> bool;
  void RecordCompletionUsage(std::string_view token);

  History history_;
  uint32_t next_id_ { 1 };
  uint64_t completion_tick_ { 1 };
  CompletionCycle completion_cycle_;
  std::unordered_map<std::string, CompletionUsage> completion_usage_;
  observer_ptr<commands::CommandRegistry> commands_;
  PathFinder path_finder_;
  std::vector<commands::CommandHandle> builtin_handles_;

  Console::SourcePolicy local_source_policy_ {};
  Console::SourcePolicy config_source_policy_ {
    .allow_cvars = true,
    .allow_dev_only = true,
    .allow_cheat = false,
  };
  Console::SourcePolicy remote_source_policy_ {};
  Console::SourcePolicy automation_source_policy_ {
    .allow_cvars = true,
    .allow_dev_only = true,
    .allow_cheat = false,
  };

  std::unordered_map<std::string, CVarEntry> cvars_;
  std::unordered_map<std::string, StampedCVarValue> startup_cvar_values_;
  std::unordered_map<std::string, CVarValue> persisted_cvar_values_;
  std::vector<Console::ExecutionRecord> execution_records_;
};

} // namespace oxygen::console
