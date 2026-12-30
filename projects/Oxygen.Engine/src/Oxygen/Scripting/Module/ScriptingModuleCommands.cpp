//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <ratio>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include <Luau/Compiler.h>
#include <fmt/format.h>
#include <lua.h>
#include <nlohmann/json.hpp>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Commands/Command.h>
#include <Oxygen/Commands/CommandRegistry.h>
#include <Oxygen/Commands/Params.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Event.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/Bindings/ApiSearch.h>
#include <Oxygen/Scripting/Bindings/Bridge/Mistakes.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/ScriptPhase.h>
#include <Oxygen/Scripting/Module/ScriptSourceReload.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Scripting/Monitor/ApiCallWatcher.h>
#include <Oxygen/Scripting/Monitor/ScriptCallMonitor.h>
#include <Oxygen/Scripting/Monitor/ValueText.h>

//! \file
//! The console commands that show and change what the scripts of a running
//! program do. Each of them ends by itself, and has a limit for what it writes.

namespace oxygen::scripting {

using commands::CommandArgs;
using commands::CommandContext;
using commands::CommandDefinition;
using commands::CommandParam;
using commands::CommandResult;
using commands::ExecutionStatus;
using commands::ParamType;
using commands::ParamValue;
using nlohmann::json;

struct ScriptingModule::PendingCommand {
  std::function<CommandResult()> run;
  //! The frames that have to end first.
  int64_t frames { 0 };
  std::optional<CommandResult> result;
  co::Event done;

  //! Nobody waits for a command that was cancelled.
  static auto IsAbandoned(const PendingCommandPtr& command) -> bool
  {
    return command.use_count() == 1;
  }

  auto Finish(CommandResult with) -> void
  {
    result = std::move(with);
    done.Trigger();
  }
};

namespace {

  constexpr auto kMostFrames = 3600.0;
  constexpr auto kMostSeconds = 600.0;
  constexpr auto kMostTraceLines = 10'000.0;
  constexpr auto kMostRows = std::size_t { 100 };
  constexpr auto kMostHotLines = std::size_t { 15 };
  constexpr auto kMostHotFunctions = std::size_t { 10 };
  constexpr auto kBytesInKib = 1024.0;

  auto Milliseconds(const ScriptCallMonitor::Duration time) -> double
  {
    return std::chrono::duration<double, std::milli>(time).count();
  }

  auto Failure(std::string message) -> CommandResult
  {
    return CommandResult::Failure(ExecutionStatus::kError, std::move(message));
  }

  auto NameParam(std::string help) -> CommandParam
  {
    return {
      .name = "node",
      .type = ParamType::kString,
      .help = std::move(help),
      .required = true,
      .rest_of_line = true,
    };
  }

  auto FramesParam(const int64_t usual) -> CommandParam
  {
    return {
      .name = "frames",
      .type = ParamType::kInt,
      .help = "How many frames it measures",
      .default_value = ParamValue { usual },
      .min_value = 1.0,
      .max_value = kMostFrames,
    };
  }

  auto TellMatches(const bindings::ApiMatches& matches) -> CommandResult
  {
    auto text = std::string {};
    auto described = json::array();
    for (const auto& [name, type, comment] : matches.shown) {
      text += fmt::format("{}: {}\n", name, type);
      auto match = json { { "name", name }, { "type", type } };
      if (!comment.empty()) {
        text += fmt::format("    {}\n", comment);
        match["comment"] = comment;
      }
      described.push_back(std::move(match));
    }
    if (matches.more > 0) {
      text += fmt::format("... and {} more\n", matches.more);
    }
    return CommandResult::Success(std::move(text),
      json { { "found", std::move(described) }, { "more", matches.more } });
  }

  //! Calls \p function, and returns the text of an error that Luau raises.
  auto Protected(lua_State* state, const std::function<void()>& function)
    -> std::optional<std::string>
  {
    const auto top = lua_gettop(state);
    const auto call = [](lua_State* called) -> int {
      (*static_cast<const std::function<void()>*>(
        lua_tolightuserdata(called, 1)))();
      return 0;
    };
    lua_pushcfunction(state, call, "console");
    // Luau only hands the pointer back.
    // NOLINTNEXTLINE(*-const-cast)
    lua_pushlightuserdata(state, const_cast<std::function<void()>*>(&function));
    auto error = std::optional<std::string> {};
    if (lua_pcall(state, 1, 0, 0) != LUA_OK) {
      const auto* const text = lua_tostring(state, -1);
      error = text != nullptr ? text : "an error without a text";
    }
    lua_settop(state, top);
    return error;
  }

  //! Loads \p text as a function, or pushes why it cannot be one.
  auto LoadText(lua_State* state, const std::string& text, const int env_ref)
    -> bool
  {
    const auto bytecode = Luau::compile(
      text, Luau::CompileOptions { .optimizationLevel = 1, .debugLevel = 2 });
    lua_getref(state, env_ref);
    const auto env = lua_gettop(state);
    const auto status
      = luau_load(state, "=console", bytecode.data(), bytecode.size(), env);
    lua_remove(state, env);
    return status == LUA_OK;
  }

  //! The variables of the file that the functions of a script use.
  auto FileVariablesText(lua_State* state, const int script) -> std::string
  {
    auto text = std::string {};
    auto seen = std::set<std::string, std::less<>> {};
    lua_pushnil(state);
    while (lua_next(state, script) != 0) {
      if (lua_isfunction(state, -1) && lua_iscfunction(state, -1) == 0) {
        for (int index = 1;; ++index) {
          const auto* const name = lua_getupvalue(state, -1, index);
          if (name == nullptr) {
            break;
          }
          // An optimized script does not keep the names.
          const bool is_shown = *name != '\0' && !lua_isfunction(state, -1)
            && lua_rawequal(state, -1, script) == 0;
          if (is_shown && seen.insert(name).second) {
            text += fmt::format("  local {} = {}\n", name,
              ValueText(state, -1, ValueDetail::kObjects));
          }
          lua_pop(state, 1);
        }
      }
      lua_pop(state, 1);
    }
    return text;
  }

} // namespace

//=== Commands that wait for a frame ===-----------------------------------//

auto ScriptingModule::ResultOf(PendingCommandPtr command)
  -> co::Co<CommandResult>
{
  co_await command->done;
  // Whoever says that it is done has set the result before.
  // NOLINTNEXTLINE(bugprone-unchecked-optional-access)
  co_return *command->result;
}

auto ScriptingModule::InGameplay(std::function<CommandResult()> command)
  -> co::Co<CommandResult>
{
  auto pending = std::make_shared<PendingCommand>();
  if (lua_state_ == nullptr) {
    pending->Finish(Failure("scripts are not running"));
  } else {
    pending->run = std::move(command);
    gameplay_commands_.push_back(pending);
  }
  return ResultOf(std::move(pending));
}

auto ScriptingModule::AfterFrames(const int64_t frames,
  const std::function<void()>& start, std::function<CommandResult()> finish)
  -> co::Co<CommandResult>
{
  auto pending = std::make_shared<PendingCommand>();
  if (lua_state_ == nullptr) {
    pending->Finish(Failure("scripts are not running"));
  } else if (measurement_ != nullptr) {
    pending->Finish(Failure("another command is measuring; wait for it"));
  } else {
    pending->run = std::move(finish);
    pending->frames = frames;
    measurement_ = pending;
    start();
  }
  return ResultOf(std::move(pending));
}

auto ScriptingModule::RunGameplayCommands() -> void
{
  if (gameplay_commands_.empty()) {
    return;
  }
  // One that a command adds waits for the next frame.
  for (const auto& command : std::exchange(gameplay_commands_, {})) {
    if (!PendingCommand::IsAbandoned(command)) {
      command->Finish(command->run());
    }
  }
}

auto ScriptingModule::AdvanceMeasurement() -> void
{
  if (api_calls_->IsTracing()) {
    api_calls_->EndTraceWhenDue();
  }
  if (measurement_ == nullptr) {
    return;
  }
  const bool is_abandoned = PendingCommand::IsAbandoned(measurement_);
  if (--measurement_->frames > 0 && !is_abandoned) {
    return;
  }
  // It also ends the measuring when nobody wants to know.
  const auto command = std::exchange(measurement_, nullptr);
  command->Finish(command->run());
}

auto ScriptingModule::CancelPendingCommands() -> void
{
  const auto cancelled = CommandResult::Failure(
    ExecutionStatus::kCancelled, "the scripts have ended");
  for (const auto& command : std::exchange(gameplay_commands_, {})) {
    command->Finish(cancelled);
  }
  if (const auto command = std::exchange(measurement_, nullptr)) {
    static_cast<void>(command->run());
    command->Finish(cancelled);
  }
}

//=== The instances ===-----------------------------------------------------//

auto ScriptingModule::FindInstances(const std::string_view text) const
  -> std::vector<SlotRuntimeKey>
{
  const auto wanted = InSmallLetters(text);
  auto exact = std::vector<SlotRuntimeKey> {};
  auto partial = std::vector<SlotRuntimeKey> {};
  for (const auto& active : active_frame_slots_) {
    const auto found = slot_runtimes_.find(active.key);
    if (found == slot_runtimes_.end()) {
      continue;
    }
    const auto& state = found->second;
    if (state.node_name == text) {
      exact.push_back(active.key);
    } else if (InSmallLetters(state.node_name).contains(wanted)
      || InSmallLetters(state.source_name).contains(wanted)) {
      partial.push_back(active.key);
    }
  }
  return exact.empty() ? partial : exact;
}

auto ScriptingModule::NoInstance(const std::string_view text) const
  -> CommandResult
{
  auto names = std::vector<std::string_view> {};
  for (const auto& [key, state] : slot_runtimes_) {
    names.emplace_back(state.node_name);
  }
  const auto mistake = bindings::bridge::UnknownName(
    text, "a node or a script that runs", names);
  return Failure(fmt::format("'{}' {}", mistake.subject, mistake.message));
}

auto ScriptingModule::IsEnabled(const SlotRuntimeKey& key) const -> bool
{
  const auto scene = observed_scene_.lock();
  const auto node = scene ? scene->GetNode(key.node_handle) : std::nullopt;
  if (!node || !node->HasScripting()) {
    return false;
  }
  const auto slots = node->GetScripting().Slots();
  const auto slot = std::ranges::find(
    slots, key.slot_id, &scene::ScriptingComponent::Slot::Id);
  return slot != slots.end() && slot->IsEnabled();
}

auto ScriptingModule::ListInstances(const int64_t frames) -> CommandResult
{
  const auto costs = monitor_->StopMeasuring();
  struct Row {
    const SlotRuntimeState* state { nullptr };
    double milliseconds { 0.0 };
    bool is_enabled { true };
  };
  auto rows = std::vector<Row> {};
  auto total = 0.0;
  for (const auto& [key, state] : slot_runtimes_) {
    const auto cost = costs.find(state.event_owner_id);
    const auto time = cost == costs.end()
      ? 0.0
      : Milliseconds(cost->second.time) / static_cast<double>(frames);
    rows.push_back({
      .state = &state,
      .milliseconds = time,
      .is_enabled = IsEnabled(key),
    });
    total += time;
  }
  // Equal ones have an order too, so that two lists can be compared.
  std::ranges::sort(rows, [](const Row& left, const Row& right) -> bool {
    return left.milliseconds != right.milliseconds
      ? left.milliseconds > right.milliseconds
      : std::tie(left.state->node_name, left.state->slot_index)
        < std::tie(right.state->node_name, right.state->slot_index);
  });
  auto text
    = fmt::format("{} script(s), {:.3f} ms per frame\n", rows.size(), total);
  auto described = json::array();
  for (const auto& row :
    std::span(rows).first(std::min(rows.size(), kMostRows))) {
    const auto* state = row.state->started ? "running" : "not started";
    if (row.state->faulted) {
      state = "stopped by an error";
    } else if (!row.is_enabled) {
      state = "switched off";
    }
    text += fmt::format("{:>9.3f} ms  {}  {}  {}\n", row.milliseconds,
      FormatSlot(row.state->node_name, row.state->slot_index),
      row.state->source_name, state);
    described.push_back({
      { "node", row.state->node_name },
      { "slot", row.state->slot_index + 1U },
      { "script", row.state->source_name },
      { "state", state },
      { "ms_per_frame", row.milliseconds },
    });
  }
  if (rows.size() > kMostRows) {
    text += fmt::format("... and {} more\n", rows.size() - kMostRows);
  }
  return CommandResult::Success(std::move(text),
    json {
      { "count", rows.size() },
      { "ms_per_frame", total },
      { "scripts", std::move(described) },
    });
}

auto ScriptingModule::InstanceText(const SlotRuntimeState& state) -> std::string
{
  auto text
    = fmt::format("{}  {}{}\n", FormatSlot(state.node_name, state.slot_index),
      state.source_name, state.faulted ? "  stopped by an error" : "");
  if (state.self_ref < 0 || state.script_ref < 0) {
    return text + "  it could not be loaded\n";
  }
  const auto error = Protected(lua_state_, [&] -> void {
    if (state.slot) {
      lua_getref(lua_state_, state.self_ref);
      lua_getfield(lua_state_, -1, "params");
      for (const auto& entry : state.slot->Parameters()) {
        lua_getfield(lua_state_, -1, std::string(entry.key).c_str());
        text += fmt::format("  self.params.{} = {}\n", entry.key,
          ValueText(lua_state_, -1, ValueDetail::kObjects));
        lua_pop(lua_state_, 1);
      }
      lua_pop(lua_state_, 2);
    }
    lua_getref(lua_state_, state.self_ref);
    const auto self = lua_gettop(lua_state_);
    lua_pushnil(lua_state_);
    while (lua_next(lua_state_, self) != 0) {
      if (lua_type(lua_state_, -2) == LUA_TSTRING) {
        const auto name = std::string_view(lua_tostring(lua_state_, -2));
        if (name != "params") {
          text += fmt::format("  self.{} = {}\n", name,
            ValueText(lua_state_, -1, ValueDetail::kObjects));
        }
      }
      lua_pop(lua_state_, 1);
    }
    lua_getref(lua_state_, state.script_ref);
    text += FileVariablesText(lua_state_, lua_gettop(lua_state_));
  });
  return error ? fmt::format("{}  {}\n", text, *error) : text;
}

auto ScriptingModule::RestartInstances(const std::string_view text)
  -> CommandResult
{
  const auto keys = FindInstances(text);
  if (keys.empty()) {
    return NoInstance(text);
  }
  auto names = std::string {};
  auto described = json::array();
  for (const auto& key : keys) {
    // The `on_destroy` of one may have ended another.
    const auto found = slot_runtimes_.find(key);
    if (found == slot_runtimes_.end()) {
      continue;
    }
    names += fmt::format("{}{}", names.empty() ? "" : "; ",
      FormatSlot(found->second.node_name, found->second.slot_index));
    described.push_back({
      { "node", found->second.node_name },
      { "slot", found->second.slot_index + 1U },
      { "script", found->second.source_name },
    });
    auto ended = slot_runtimes_.extract(found);
    EndInstance(ended.mapped());
  }
  // The hooks of this phase make them anew.
  return CommandResult::Success(
    fmt::format("Restarted {}", names), std::move(described));
}

auto ScriptingModule::RunText(const std::string& text) -> CommandResult
{
  auto* const state = lua_state_;
  if (console_owner_id_ == 0) {
    console_owner_id_ = bindings::CreateEventListenerOwner(
      state, [] -> bindings::EventOwnerState {
        return bindings::EventOwnerState::kListening;
      });
  }
  const ScriptCallMonitor::Call monitored(observer_ptr { monitor_.get() },
    {
      .owner = console_owner_id_,
      .memory_category = monitor_->MemoryCategoryOf("(console)"),
    });
  const bindings::ScopedEventListenerOwner owner_scope(
    state, console_owner_id_);
  auto output = std::string {};
  auto is_loaded = false;
  const auto error = Protected(state, [&] -> void {
    const auto bottom = lua_gettop(state);
    // A value is shown without the author having to write `return`.
    if (!LoadText(state, "return " + text, console_env_ref_)) {
      lua_pop(state, 1);
      if (!LoadText(state, text, console_env_ref_)) {
        lua_error(state);
      }
    }
    is_loaded = true;
    lua_call(state, 0, LUA_MULTRET);
    const auto results = lua_gettop(state) - bottom;
    for (int index = 1;
      index <= results && std::cmp_less_equal(index, kMostRows); ++index) {
      output += output.empty() ? "" : ", ";
      output += ValueText(state, bottom + index, ValueDetail::kObjects);
    }
  });
  if (error) {
    return CommandResult::Failure(
      is_loaded ? ExecutionStatus::kError : ExecutionStatus::kInvalidArguments,
      *error);
  }
  return CommandResult::Success(std::move(output));
}

//=== The rest of the machine ===-------------------------------------------//

namespace {

  //! What stands behind the name of an event that is about a thing.
  auto HowItIsHeard(const bindings::EventKind kind) -> std::string_view
  {
    switch (kind) {
    case bindings::EventKind::kEverybody:
      return "";
    case bindings::EventKind::kTold:
      return " (told to a thing)";
    case bindings::EventKind::kSaid:
      return " (said by a thing)";
    case bindings::EventKind::kChanged:
      return " (a state that changes)";
    }
    return "";
  }

} // namespace

auto ScriptingModule::EventsText(const std::string_view name) const
  -> std::string
{
  const auto wanted = InSmallLetters(name);
  auto text = std::string {};
  auto rows = std::size_t { 0 };
  for (const auto& event : bindings::ListEvents(lua_state_)) {
    const auto name_of_event = input_event_bridge_.EventText(event.name)
      + std::string(HowItIsHeard(event.kind));
    if (!InSmallLetters(name_of_event).contains(wanted)) {
      continue;
    }
    if (++rows > kMostRows) {
      return text + "... and more; give a part of the name\n";
    }
    text += fmt::format("{}: heard {} time(s), failed {}\n", name_of_event,
      event.stats.fired, event.stats.errors);
    if (event.listeners.empty()) {
      text += "    nobody listens\n";
    }
    for (const auto& [owner, phase] : std::span(event.listeners)
           .first(std::min(event.listeners.size(), kMostRows))) {
      const auto only = phase
        ? fmt::format(", only in {}", bindings::NameOfPhase(*phase))
        : std::string {};
      const auto instance = std::ranges::find(
        slot_runtimes_, owner, [](const auto& entry) -> uint64_t {
          return entry.second.event_owner_id;
        });
      if (owner == console_owner_id_ && owner != 0) {
        text += fmt::format("    the console{}\n", only);
      } else if (owner == 0 || instance == slot_runtimes_.end()) {
        text += fmt::format("    no script in particular{}\n", only);
      } else {
        const auto& state = instance->second;
        text += fmt::format("    {}  {}{}\n",
          FormatSlot(state.node_name, state.slot_index), state.source_name,
          only);
      }
    }
  }
  return text.empty() ? "no such event was heard or emitted yet\n" : text;
}

auto ScriptingModule::TellMemory(const bool collect) const -> CommandResult
{
  if (collect) {
    lua_gc(lua_state_, LUA_GCCOLLECT, 0);
  }
  auto use = monitor_->MemoryUse();
  std::ranges::stable_sort(
    use, std::ranges::greater {}, &decltype(use)::value_type::second);
  const auto total = lua_totalbytes(lua_state_, -1);
  auto text = fmt::format(
    "{:.1f} KiB in all\n", static_cast<double>(total) / kBytesInKib);
  auto described = json::array();
  for (const auto& [script, bytes] :
    std::span(use).first(std::min(use.size(), kMostRows))) {
    text += fmt::format(
      "{:>10.1f} KiB  {}\n", static_cast<double>(bytes) / kBytesInKib, script);
    described.push_back({ { "script", script }, { "bytes", bytes } });
  }
  return CommandResult::Success(std::move(text),
    json { { "bytes", total }, { "scripts", std::move(described) } });
}

auto ScriptingModule::TellProfile(const int64_t frames) -> CommandResult
{
  const auto lines = monitor_->StopProfiling();
  const auto calls = api_calls_->StopCounting();
  const auto per_frame = [frames](const double value) -> double {
    return value / static_cast<double>(frames);
  };
  auto total = 0.0;
  for (const auto& line : lines) {
    total += Milliseconds(line.time);
  }
  auto text = lines.empty()
    ? std::string("no script ran\n")
    : fmt::format(
        "{:.3f} ms per frame, mostly in these lines:\n", per_frame(total));
  auto hot_lines = json::array();
  for (const auto& line :
    std::span(lines).first(std::min(lines.size(), kMostHotLines))) {
    const auto time = Milliseconds(line.time);
    text += fmt::format("{:>9.3f} ms {:>3.0f}%  {}:{}{}{}\n", per_frame(time),
      total > 0.0 ? 100.0 * time / total : 0.0, line.source, line.line,
      line.function.empty() ? "" : "  in ", line.function);
    hot_lines.push_back({
      { "script", line.source },
      { "line", line.line },
      { "function", line.function },
      { "ms_per_frame", per_frame(time) },
    });
  }
  if (!calls.empty()) {
    text += "Calls to the script API per frame:\n";
  }
  auto hot_functions = json::array();
  for (const auto& [name, count] :
    std::span(calls).first(std::min(calls.size(), kMostHotFunctions))) {
    const auto calls_per_frame = per_frame(static_cast<double>(count));
    text += fmt::format("{:>12.1f}  {}\n", calls_per_frame, name);
    hot_functions.push_back(
      { { "function", name }, { "calls_per_frame", calls_per_frame } });
  }
  return CommandResult::Success(std::move(text),
    json {
      { "ms_per_frame", per_frame(total) },
      { "lines", std::move(hot_lines) },
      { "api_calls", std::move(hot_functions) },
    });
}

//=== The commands ===------------------------------------------------------//

auto ScriptingModule::RegisterCommands(
  const observer_ptr<commands::CommandRegistry> registry) noexcept -> void
{
  if (registry == nullptr) {
    return;
  }
  RegisterMaintenanceCommands(*registry);
  RegisterInstanceCommands(*registry);
  RegisterApiCommands(*registry);
  RegisterMeasuringCommands(*registry);
}

auto ScriptingModule::RegisterMaintenanceCommands(
  commands::CommandRegistry& registry) -> void
{
  static_cast<void>(registry.Register(commands::CommandDefinition {
    .name = "scripting.reload_all",
    .label = "Reload All Scripts",
    .help = "Recompile every script of the scene from its source",
    .handler = [this](const commands::CommandArgs&,
                 const commands::CommandContext&) -> commands::CommandResult {
      if (!attached_ || !source_reload_) {
        return {
          .status = commands::ExecutionStatus::kError,
          .error = "Engine not attached",
        };
      }
      const auto submitted = source_reload_->ReloadAll(observed_scene_.lock());
      return {
        .status = commands::ExecutionStatus::kOk,
        .output = fmt::format("Recompiling {} script(s)...", submitted),
        .data = nlohmann::json { { "scripts", submitted } },
      };
    },
  }));

  static_cast<void>(registry.Register(commands::CommandDefinition {
    .name = "scripting.list_mounts",
    .label = "List Source Mounts",
    .help = "List the source mounts external scripts resolve through",
    .handler = [this](const commands::CommandArgs&,
                 const commands::CommandContext&) -> commands::CommandResult {
      if (!attached_) {
        return {
          .status = commands::ExecutionStatus::kError,
          .error = "Engine not attached",
        };
      }
      DCHECK_NOTNULL_F(engine_);
      const auto mounts = engine_->GetPathFinder().SourceMounts();
      std::string output = "Source Mounts:\n";
      auto described = nlohmann::json::array();
      for (const auto& [name, folder] : mounts) {
        const auto exists = std::filesystem::exists(folder);
        output += fmt::format("  - /{} -> {} ({})\n", name,
          folder.generic_string(), exists ? "active" : "missing");
        described.push_back({
          { "name", name },
          { "folder", folder.generic_string() },
          { "exists", exists },
        });
      }
      return {
        .status = commands::ExecutionStatus::kOk,
        .output = output,
        .data = std::move(described),
      };
    },
  }));
}

auto ScriptingModule::RegisterInstanceCommands(
  commands::CommandRegistry& registry) -> void
{
  static_cast<void>(registry.Register(CommandDefinition {
    .name = "scripting.run",
    .label = "Run Script Text",
    .help = "Run some Luau in the next frame, and show its value. What it "
            "defines is there for the next time",
    .params = {
      CommandParam {
        .name = "text",
        .type = ParamType::kString,
        .help = "For example: oxygen.scene:query(\"**/Sun\"):first().light.kind",
        .required = true,
        .verbatim = true,
      },
    },
    .flags = commands::CommandFlags::kDevOnly,
    .async_handler = [this](const CommandArgs& args, const CommandContext& /*context*/)
      -> co::Co<CommandResult> {
      return InGameplay([this, text = args.GetString("text")]
          -> CommandResult { return RunText(text); });
    },
  }));

  static_cast<void>(registry.Register(CommandDefinition {
    .name = "scripting.restart",
    .label = "Restart Scripts",
    .help
    = "End the scripts of a node and start them anew, also after an error",
    .params = { NameParam("The name of the node, or a part of it or of the "
                          "script"), },
    .async_handler = [this](const CommandArgs& args,
                       const CommandContext& /*context*/) -> co::Co<CommandResult> {
      return InGameplay([this, node = args.GetString("node")] -> CommandResult {
        return RestartInstances(node);
      });
    },
  }));

  static_cast<void>(registry.Register(CommandDefinition {
    .name = "scripting.inspect",
    .label = "Inspect Scripts",
    .help = "Show the parameters, the fields and the variables of a script",
    .params = { NameParam("The name of the node, or a part of it or of the "
                          "script"), },
    .handler = [this](const CommandArgs& args,
                 const CommandContext& /*context*/) -> CommandResult {
      constexpr auto kMostInspected = std::size_t { 5 };
      if (lua_state_ == nullptr) {
        return Failure("scripts are not running");
      }
      const auto& node = args.GetString("node");
      const auto keys = FindInstances(node);
      if (keys.empty()) {
        return NoInstance(node);
      }
      auto text = std::string {};
      for (const auto& key :
        std::span(keys).first(std::min(keys.size(), kMostInspected))) {
        text += InstanceText(slot_runtimes_.at(key));
      }
      if (keys.size() > kMostInspected) {
        text += fmt::format("... and {} more\n", keys.size() - kMostInspected);
      }
      return CommandResult::Success(std::move(text));
    },
  }));
}

auto ScriptingModule::RegisterApiCommands(commands::CommandRegistry& registry)
  -> void
{
  static_cast<void>(registry.Register(CommandDefinition {
    .name = "scripting.api",
    .label = "Search the Script API",
    .help = "Find what scripts can use, by its name or its description",
    .params = {
      CommandParam {
        .name = "text",
        .type = ParamType::kString,
        .help = "A part of the name, for example: cone",
        .required = true,
        .rest_of_line = true,
      },
    },
    .handler = [this](const CommandArgs& args,
                 const CommandContext& /*context*/) -> CommandResult {
      const auto& text = args.GetString("text");
      const auto found = bindings::SearchApi(binding_packs_, text);
      return found.shown.empty()
        ? Failure(fmt::format("nothing in the script API is like '{}'", text))
        : TellMatches(found);
    },
  }));

  static_cast<void>(registry.Register(CommandDefinition {
    .name = "scripting.events",
    .label = "List Script Events",
    .help = "Show the events, who listens to them, and how often they were heard",
    .params = {
      CommandParam {
        .name = "name",
        .type = ParamType::kString,
        .help = "A part of the name; all events when empty",
        .default_value = ParamValue { std::string {} },
      },
    },
    .handler = [this](const CommandArgs& args,
                 const CommandContext& /*context*/) -> CommandResult {
      return lua_state_ == nullptr
        ? Failure("scripts are not running")
        : CommandResult::Success(EventsText(args.GetString("name")));
    },
  }));

  static_cast<void>(registry.Register(CommandDefinition {
    .name = "scripting.trace",
    .label = "Trace Script API Calls",
    .help = "Write to the log who calls a function of the script API, and with "
            "what. It ends by itself; without a name it ends at once",
    .params = {
      CommandParam {
        .name = "function",
        .type = ParamType::kString,
        .help = "A part of the name, for example: Light.range",
        .default_value = ParamValue { std::string {} },
      },
      CommandParam {
        .name = "seconds",
        .type = ParamType::kInt,
        .help = "How long it goes on",
        .default_value = ParamValue { int64_t { 10 } },
        .min_value = 1.0,
        .max_value = kMostSeconds,
      },
      CommandParam {
        .name = "lines",
        .type = ParamType::kInt,
        .help = "How many lines it writes",
        .default_value = ParamValue { int64_t { 100 } },
        .min_value = 1.0,
        .max_value = kMostTraceLines,
      },
    },
    .handler = [this](const CommandArgs& args,
                 const CommandContext& /*context*/) -> CommandResult {
      if (lua_state_ == nullptr) {
        return Failure("scripts are not running");
      }
      const auto& function = args.GetString("function");
      if (function.empty()) {
        api_calls_->StopTrace();
        return CommandResult::Success("The trace has ended");
      }
      const auto seconds = args.GetInt("seconds");
      const auto lines = args.GetInt("lines");
      api_calls_->StartTrace({
        .pattern = InSmallLetters(function),
        .max_lines = static_cast<std::size_t>(lines),
        .duration = std::chrono::seconds { seconds },
      });
      return CommandResult::Success(fmt::format(
        "Calls to '{}' are in the log for {} s, or {} lines", function, seconds,
        lines));
    },
  }));
}

auto ScriptingModule::RegisterMeasuringCommands(
  commands::CommandRegistry& registry) -> void
{
  static_cast<void>(registry.Register(CommandDefinition {
    .name = "scripting.list",
    .label = "List Scripts",
    .help
    = "Show the scripts of the scene and the time that each of them takes",
    .params = { FramesParam(60) },
    .async_handler
    = [this](const CommandArgs& args,
        const CommandContext& /*context*/) -> co::Co<CommandResult> {
      const auto frames = args.GetInt("frames");
      return AfterFrames(
        frames, [this] -> void { monitor_->StartMeasuring(); },
        [this, frames] -> CommandResult { return ListInstances(frames); });
    },
  }));

  static_cast<void>(registry.Register(CommandDefinition {
    .name = "scripting.profile",
    .label = "Profile Scripts",
    .help = "Show the lines in which scripts spend their time, and what they "
            "call most. Scripts are slower meanwhile",
    .params = { FramesParam(120) },
    .async_handler
    = [this](const CommandArgs& args,
        const CommandContext& /*context*/) -> co::Co<CommandResult> {
      const auto frames = args.GetInt("frames");
      return AfterFrames(
        frames,
        [this] -> void {
          monitor_->StartProfiling();
          api_calls_->StartCounting();
        },
        [this, frames] -> CommandResult { return TellProfile(frames); });
    },
  }));

  static_cast<void>(registry.Register(CommandDefinition {
    .name = "scripting.memory",
    .label = "Script Memory",
    .help = "Show how much memory each script holds",
    .params = {
      CommandParam {
        .name = "collect",
        .type = ParamType::kBool,
        .help = "Collect the garbage first, which can take some milliseconds",
        .default_value = ParamValue { false },
      },
    },
    .handler = [this](const CommandArgs& args,
                 const CommandContext& /*context*/) -> CommandResult {
      return lua_state_ == nullptr
        ? Failure("scripts are not running")
        : TellMemory(args.GetBool("collect"));
    },
  }));
}

} // namespace oxygen::scripting
