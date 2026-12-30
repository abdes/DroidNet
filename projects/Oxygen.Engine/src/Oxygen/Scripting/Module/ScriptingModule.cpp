//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include <Luau/Compiler.h>
#include <fmt/format.h>
#include <lua.h>
#include <lualib.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Sha256.h>
#include <Oxygen/Console/CVar.h>
#include <Oxygen/Console/Console.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/Meta/Scripting/ScriptCompileMode.h>
#include <Oxygen/Core/Scripting/ScriptExecutable.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/AssetType.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Data/Schema/Generated.Units.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Engine/Scripting/IScriptCompilationService.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneNodeImpl.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scene/Types/RuntimeScriptSlotId.h>
#include <Oxygen/Scripting/Analysis/DiagnosticRenderer.h>
#include <Oxygen/Scripting/Analysis/ScriptAnalyzer.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/Analysis/ScriptGlobals.h>
#include <Oxygen/Scripting/Analysis/SimilarName.h>
#include <Oxygen/Scripting/Api/Scene/Handles.h> // IWYU pragma: keep
#include <Oxygen/Scripting/Api/Scene/MessageBindings.h>
#include <Oxygen/Scripting/Api/Scene/SceneNodeBindings.h>
#include <Oxygen/Scripting/Api/Scene/ScriptParamsBindings.h>
#include <Oxygen/Scripting/Api/Scene/Scripts.h>
#include <Oxygen/Scripting/Attachment/ScriptName.h>
#include <Oxygen/Scripting/Attachment/SlotCodeProvider.h>
#include <Oxygen/Scripting/Bindings/Bridge/Handle.h>
#include <Oxygen/Scripting/Bindings/Bridge/Members.h>
#include <Oxygen/Scripting/Bindings/Contracts/IScriptBindingPack.h>
#include <Oxygen/Scripting/Bindings/EventRuntime.h>
#include <Oxygen/Scripting/Bindings/LuaBindingCommon.h>
#include <Oxygen/Scripting/Bindings/LuauDefinitions.h>
#include <Oxygen/Scripting/Bindings/ScriptTables.h>
#include <Oxygen/Scripting/Bindings/StackGuard.h>
#include <Oxygen/Scripting/Compilers/LuauScriptCompiler.h>
#include <Oxygen/Scripting/Input/InputScriptEventBridge.h>
#include <Oxygen/Scripting/Module/DeclaredName.h>
#include <Oxygen/Scripting/Module/RuntimeDiagnostics.h>
#include <Oxygen/Scripting/Module/ScriptSourceReload.h>
#include <Oxygen/Scripting/Module/ScriptingModule.h>
#include <Oxygen/Scripting/Monitor/ApiCallWatcher.h>
#include <Oxygen/Scripting/Monitor/ScriptCallMonitor.h>
#include <Oxygen/Scripting/Resolver/ScriptSourceResolver.h>

namespace oxygen::scripting {

namespace {
  using bindings::EventOwnerState;

  constexpr int kLuaNoArgs = 0;
  constexpr int kLuaNoResults = 0;
  constexpr int kLuaStackTop = -1;
  constexpr int kLuaStackSecondTop = -2;
  constexpr int kLuaSingleValueCount = 1;

  constexpr std::string_view kCVarScriptingInputBridgeLogs
    = "scrp.input_bridge_logs";
  constexpr std::string_view kCVarScriptingInputBridgeLogVerbosity
    = "scrp.input_bridge_log_verbosity";
  constexpr std::string_view kCVarScriptingTimeLimit
    = "scripting.time_limit_ms";
  //! Long enough for every script that ends. Only an endless one needs more.
  constexpr int64_t kDefaultTimeLimitMs = 5000;
  constexpr int64_t kMaxTimeLimitMs = 600'000;
  constexpr int64_t kMinInputBridgeLogVerbosity = 0;
  constexpr int64_t kMaxInputBridgeLogVerbosity = 9;

  class ScopedActiveFrameContext final {
  public:
    ScopedActiveFrameContext(lua_State* state,
      const observer_ptr<engine::FrameContext> frame_context) noexcept
      : state_(state)
      , previous_(bindings::GetActiveFrameContext(state))
    {
      bindings::SetActiveFrameContext(state_, frame_context);
    }

    ~ScopedActiveFrameContext()
    {
      if (state_ != nullptr) {
        bindings::SetActiveFrameContext(state_, previous_);
      }
    }

    OXYGEN_MAKE_NON_COPYABLE(ScopedActiveFrameContext)
    OXYGEN_DEFAULT_MOVABLE(ScopedActiveFrameContext)

  private:
    lua_State* state_ { nullptr };
    observer_ptr<engine::FrameContext> previous_;
  };

  auto LuaToString(lua_State* state, int index) -> std::string
  {
    if (const auto* text = lua_tostring(state, index); text != nullptr) {
      return text;
    }
    return "unknown lua error";
  }

  auto BuildLuaErrorWithTraceback(lua_State* state) -> std::string
  {
    // Preserve original error text when available, then append traceback
    // without relying on lua_pcall message handlers.
    std::string message = LuaToString(state, kLuaStackTop);
    luaL_traceback(state, state, message.c_str(), 1);
    auto with_traceback = LuaToString(state, kLuaStackTop);
    lua_pop(state, 1); // traceback string
    return with_traceback;
  }

  auto OkResult() -> ScriptExecutionResult
  {
    return ScriptExecutionResult {
      .ok = true,
      .stage = "ok",
      .message = {},
    };
  }

  auto ErrorResult(std::string stage, std::string message)
    -> ScriptExecutionResult
  {
    return ScriptExecutionResult {
      .ok = false,
      .stage = std::move(stage),
      .message = std::move(message),
    };
  }

  auto IsValidLuaRef(const int ref) noexcept -> bool { return ref >= 0; }

  //! A slot diagnostic without a source location.
  auto SlotDiagnostic(const DiagnosticCode code, std::string message,
    std::vector<std::string> notes = {}) -> ScriptDiagnostic
  {
    return ScriptDiagnostic {
      .severity = DiagnosticSeverity::kError,
      .code = code,
      .message = std::move(message),
      .labels = {},
      .notes = std::move(notes),
      .help = std::nullopt,
      .slot = std::nullopt,
    };
  }

  //! Chunk name of a slot script, without `@`.
  auto SlotSourceName(const scene::ScriptingComponent::Slot& slot)
    -> std::string
  {
    const auto& asset = slot.Asset();
    return asset ? ScriptName(*asset) : "script";
  }

  //! True when `name` is a node or asset parameter of `slot` without a value.
  auto IsUnsetReference(const scene::ScriptingComponent::Slot& slot,
    const std::string_view name) -> bool
  {
    for (const auto& entry : slot.Parameters()) {
      if (entry.key != name) {
        continue;
      }
      const auto& value = entry.value.get();
      if (const auto* node = std::get_if<data::ScriptNodeParam>(&value)) {
        return node->node_index == data::pak::scripting::kUnsetNodeParam;
      }
      if (const auto* asset = std::get_if<data::ScriptAssetParam>(&value)) {
        return asset->key == data::AssetKey {};
      }
      return false;
    }
    return false;
  }

  //! SHA-256 of the executable's bytecode; detects in-place bytecode reloads.
  auto ExecutableFingerprint(const ScriptExecutable& executable)
    -> base::Sha256Digest
  {
    return base::ComputeSha256(std::as_bytes(executable.BytecodeView()));
  }

  //! Replaces the script table on the top with what it has for the name.
  /*!
   A script can inherit its hooks from another table. Then its metatable can
   have a function that finds them, so looking for a hook runs code of the
   script, and needs the same protection as calling one. Returns false when that
   code has failed, with the error on the top.
  */
  auto LookUpHook(lua_State* state, const std::string_view hook_name,
    const int handler_index) -> bool
  {
    const auto name = std::string(hook_name);
    const auto type = lua_rawgetfield(state, kLuaStackTop, name.c_str());
    if (type != LUA_TNIL || lua_getmetatable(state, kLuaStackSecondTop) == 0) {
      lua_remove(state, kLuaStackSecondTop); // the script table
      return true;
    }
    lua_pop(state, 2); // the metatable and nil
    const auto look_up = [](lua_State* called) -> int {
      lua_gettable(called, 1);
      return 1;
    };
    lua_pushcfunction(state, look_up, "inherited hook");
    lua_insert(state, kLuaStackSecondTop); // below the script table
    lua_pushlstring(state, name.data(), name.size());
    return lua_pcall(state, 2, 1, handler_index) == LUA_OK;
  }

  auto TryGetHookFunction(lua_State* state, std::string_view hook_name) -> bool
  {
    // Preferred: oxygen.<hook_name>()
    lua_getglobal(state, "oxygen");
    if (lua_istable(state, kLuaStackTop)) {
      lua_rawgetfield(state, kLuaStackTop, std::string(hook_name).c_str());
      if (lua_isfunction(state, kLuaStackTop)) {
        lua_remove(
          state, kLuaStackSecondTop); // remove oxygen table, keep function
        return true;
      }
      lua_pop(state, kLuaSingleValueCount); // pop non-function field
    }
    lua_pop(
      state, kLuaSingleValueCount); // pop oxygen table or non-table global

    // Fallback: global hook function.
    lua_getglobal(state, std::string(hook_name).c_str());
    if (lua_isfunction(state, kLuaStackTop)) {
      return true;
    }

    lua_pop(state, kLuaSingleValueCount);
    return false;
  }

  //! `getmetatable` for tables only. All scripts share the metatables of the
  //! handles, so for a handle, and for any other value, there is none.
  auto GetMetatableOfTable(lua_State* state) -> int
  {
    luaL_checkany(state, 1);
    const bool has_one = lua_istable(state, 1) != 0
      && (luaL_getmetafield(state, 1, "__metatable") != 0
        || lua_getmetatable(state, 1) != 0);
    if (!has_one) {
      lua_pushnil(state);
    }
    return 1;
  }

  //! Keeps scripts from the metatable on the top of the stack, which they
  //! share.
  auto ProtectMetatable(lua_State* state) -> void
  {
    lua_pushboolean(state, 0);
    lua_setfield(state, kLuaStackSecondTop, "__metatable");
  }

  auto CreateRuntimeEnvironment(lua_State* state) -> int
  {
    lua_newtable(state); // env

    for (const auto name : kScriptGlobals) {
      // All names are literals.
      const auto* const global_name = name.data();
      lua_getglobal(state, global_name);
      if (lua_isnil(state, kLuaStackTop)) {
        lua_pop(state, kLuaSingleValueCount);
        continue;
      }
      lua_setfield(state, kLuaStackSecondTop, global_name);
      // Freeze the library (math, table, etc.) if it is a table
      lua_getfield(state, kLuaStackTop, global_name);
      if (lua_istable(state, -1)) {
        lua_setreadonly(state, -1, 1);
      }
      lua_pop(state, 1);
    }

    lua_pushcfunction(state, GetMetatableOfTable, "getmetatable");
    lua_setfield(state, kLuaStackSecondTop, "getmetatable");
    lua_pushvalue(state, kLuaStackTop);
    lua_setfield(state, kLuaStackSecondTop, "_G");
    const auto ref = lua_ref(state, kLuaStackTop);
    lua_settop(state, 0);
    return ref;
  }

  auto TryGetHookFunctionFromEnvironment(
    lua_State* state, const int env_ref, std::string_view hook_name) -> bool
  {
    if (env_ref == LUA_NOREF || env_ref == LUA_REFNIL) {
      return false;
    }

    lua_getref(state, env_ref);
    if (!lua_istable(state, kLuaStackTop)) {
      lua_pop(state, kLuaSingleValueCount);
      return false;
    }

    lua_getfield(state, kLuaStackTop, std::string(hook_name).c_str());
    if (lua_isfunction(state, kLuaStackTop)) {
      lua_remove(state, kLuaStackSecondTop); // keep function
      return true;
    }

    lua_pop(state, 2); // value + env table
    return false;
  }

  //! A slot's private environment; globals fall back to the shared global
  //! environment.
  using NameSet = std::set<std::string, std::less<>>;

  auto AddDeclaredNames(const data::ScriptAsset& script,
    const DeclaredName kind, NameSet& names) -> void
  {
    const auto& declared = script.Declarations();
    switch (kind) {
    case DeclaredName::kHeard:
    case DeclaredName::kSaid:
      for (const auto& message :
        kind == DeclaredName::kHeard ? declared.hears : declared.says) {
        names.insert(message.name);
      }
      break;
    case DeclaredName::kState:
      for (const auto& name : declared.state | std::views::keys) {
        names.insert(name);
      }
      break;
    }
  }

  //! The names that the scripts of a scene declare, and those of the scripts
  //! that are parameters of them.
  auto NamesInScene(scene::Scene& scene, const DeclaredName kind,
    const observer_ptr<content::IAssetLoader> loader) -> NameSet
  {
    auto names = NameSet {};
    auto scripts = std::set<std::shared_ptr<const data::ScriptAsset>> {};
    auto nodes = scene.GetRootNodes();
    while (!nodes.empty()) {
      auto node = std::move(nodes.back());
      nodes.pop_back();
      if (!node.IsAlive()) {
        continue;
      }
      for (const auto& slot : node.GetScripting().Slots()) {
        scripts.insert(slot.Asset());
        for (const auto& entry : slot.Parameters()) {
          const auto* const asset
            = std::get_if<data::ScriptAssetParam>(&entry.value.get());
          if (asset != nullptr && loader != nullptr
            && asset->asset_type == data::AssetType::kScript) {
            scripts.insert(loader->GetScriptAsset(asset->key));
          }
        }
      }
      for (auto child = node.GetFirstChild(); child.has_value();
        child = child->GetNextSibling()) {
        nodes.push_back(*child);
      }
    }
    for (const auto& script : scripts) {
      if (script != nullptr) {
        AddDeclaredNames(*script, kind, names);
      }
    }
    return names;
  }

  //! Why the script of a slot cannot be on its node, because one before it has
  //! the same state.
  auto FindStateClash(
    const scene::SceneNode& node, const scene::ScriptingComponent::Slot& slot)
    -> std::optional<ScriptDiagnostic>
  {
    const auto slots = node.GetScripting().Slots();
    auto names = std::vector<std::string> {};
    names.reserve(slots.size());
    auto scripts = std::vector<ScriptOfNode> {};
    for (const auto& other : slots) {
      names.push_back(SlotSourceName(other));
      auto& script = scripts.emplace_back();
      script.name = names.back();
      if (other.Asset() != nullptr) {
        for (const auto& name :
          other.Asset()->Declarations().state | std::views::keys) {
          script.state.push_back(name);
        }
      }
      if (other.Id() == slot.Id()) {
        break;
      }
    }
    const auto before = std::span(scripts).first(scripts.size() - 1);
    const auto analyzer = ScriptAnalyzer {};
    const auto clashes = analyzer.AnalyzeNode(scripts);
    // A clash between two others is theirs.
    const auto earlier = analyzer.AnalyzeNode(before).size();
    return clashes.size() > earlier ? std::optional { clashes.back() }
                                    : std::nullopt;
  }

  auto CreateInstanceEnvironment(lua_State* state, const int global_env_ref)
    -> int
  {
    lua_newtable(state); // instance_env
    lua_newtable(state); // metatable
    lua_getref(state, global_env_ref);
    lua_setfield(state, kLuaStackSecondTop, "__index");
    ProtectMetatable(state);
    lua_setmetatable(state, kLuaStackSecondTop);
    const auto ref = lua_ref(state, kLuaStackTop);
    lua_pop(state, kLuaSingleValueCount);
    return ref;
  }

} // namespace

ScriptingModule::ScriptingModule(const engine::ModulePriority priority)
  : priority_(priority)
  , monitor_(std::make_unique<ScriptCallMonitor>())
  , api_calls_(std::make_unique<ApiCallWatcher>())
{
}

ScriptingModule::~ScriptingModule() { OnShutdown(); }

auto ScriptingModule::OnAttached(observer_ptr<IAsyncEngine> engine) noexcept
  -> bool
{
  CHECK_NOTNULL_F(engine);
  engine_ = engine;
  attached_ = true;
  (void)engine_->GetScriptCompilationService().RegisterCompiler(
    std::make_shared<LuauScriptCompiler>());

  // Changed script sources recompile into the slots of the observed scene.
  source_reload_
    = std::make_unique<ScriptSourceReload>(engine_->GetPathFinder(),
      observer_ptr { &engine_->GetScriptCompilationService() },
      [this](
        const ScriptDiagnostic& diagnostic) -> void { Announce(diagnostic); });
  engine_->SetScriptSourceChangedHandler(
    [this](const std::filesystem::path& file) -> void {
      (void)source_reload_->OnSourceChanged(observed_scene_.lock(), file);
    });

  if (!CreateRuntime()) {
    OnShutdown();
    return false;
  }
  return true;
}

auto ScriptingModule::CreateRuntime() -> bool
{
  lua_state_ = luaL_newstate();
  if (lua_state_ == nullptr) {
    return false;
  }
  bindings::SetActiveEngine(lua_state_, engine_);
  bindings::SetCallMonitor(lua_state_, observer_ptr { monitor_.get() });
  monitor_->Attach(lua_state_);
  bindings::SetPhaseChecks(lua_state_,
    engine_->GetScriptCompilationService().CompileMode()
      == core::meta::scripting::ScriptCompileMode::kDebug);

  if (binding_packs_.empty() && !RegisterDefaultBindingPacks()) {
    return false;
  }

  const auto sandbox_result = InitializeSandbox();
  if (!sandbox_result.ok) {
    DLOG_F(ERROR, "scripting bootstrap failed: {}", sandbox_result.message);
    return false;
  }
  console_env_ref_ = CreateInstanceEnvironment(lua_state_, global_env_ref_);
  return true;
}

auto ScriptingModule::DestroyRuntime() noexcept -> void
{
  CancelPendingCommands();
  api_calls_->StopTrace();
  if (auto observed_scene = observed_scene_.lock(); observed_scene != nullptr) {
    (void)observed_scene->UnregisterObserver(
      observer_ptr<scene::ISceneObserver> { this });
  }
  observed_scene_.reset();
  step_edges_ = {};

  if (lua_state_ != nullptr) {
    bindings::SetActiveFrameContext(lua_state_, {});
    // Instances end while the engine bindings are still reachable.
    EndAllInstances();
    bindings::SetActiveEngine(lua_state_, {});
    bindings::ShutdownEventsRuntime(lua_state_);

    if (global_env_ref_ != LUA_NOREF) {
      lua_unref(lua_state_, global_env_ref_);
      global_env_ref_ = LUA_NOREF;
    }

    if (runtime_env_ref_ != LUA_NOREF) {
      lua_unref(lua_state_, runtime_env_ref_);
      runtime_env_ref_ = LUA_NOREF;
    }

    // Both go with the state.
    console_env_ref_ = LUA_NOREF;
    console_owner_id_ = 0;
    monitor_->Detach();
    lua_close(lua_state_);
    lua_state_ = nullptr;
  }

  slot_runtimes_.clear();
  active_frame_slots_.clear();
  active_slot_indices_.clear();
  active_slots_sorted_ = true;
  known_names_.clear();
  error_frames_.clear();
  load_queue_.Clear();
}

auto ScriptingModule::OnSessionEnd(
  [[maybe_unused]] observer_ptr<IAsyncEngine> engine) noexcept -> void
{
  // A session leaves no instance, global or pending task behind; diagnostic
  // handlers, binding packs and the compilation caches survive.
  DestroyRuntime();
  try {
    if (attached_ && !CreateRuntime()) {
      LOG_F(ERROR, "scripting runtime could not be recreated after a session");
    }
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "scripting runtime recreation failed: {}", ex.what());
  }
}

auto ScriptingModule::OnShutdown() noexcept -> void
{
  // Instances end while the engine is still attached.
  DestroyRuntime();

  if (attached_) {
    DCHECK_NOTNULL_F(engine_);
    engine_->SetScriptSourceChangedHandler({});
    source_reload_.reset();
    (void)engine_->GetScriptCompilationService().UnregisterCompiler(
      data::pak::scripting::ScriptLanguage::kLuau);
    attached_ = false;
    engine_ = nullptr;
  }
  binding_packs_.clear();
}

auto ScriptingModule::RegisterConsoleBindings(
  const observer_ptr<console::Console> console) noexcept -> void
{
  if (console == nullptr) {
    return;
  }

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarScriptingInputBridgeLogs),
    .help = "Enable/disable ScriptingModule input->events bridge logs",
    .default_value = input_bridge_logs_enabled_,
    .flags = console::CVarFlags::kDevOnly,
    .min_value = {},
    .max_value = {},
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarScriptingInputBridgeLogVerbosity),
    .help = "ScriptingModule input->events bridge log verbosity [0..9]",
    .default_value = static_cast<int64_t>(input_bridge_log_verbosity_),
    .flags = console::CVarFlags::kDevOnly,
    .min_value = static_cast<double>(kMinInputBridgeLogVerbosity),
    .max_value = static_cast<double>(kMaxInputBridgeLogVerbosity),
  });

  (void)console->RegisterCVar(console::CVarDefinition {
    .name = std::string(kCVarScriptingTimeLimit),
    .help = "How long one call into a script may take, in milliseconds, before "
            "it is stopped with an error. Zero is without a limit",
    .unit = std::string(data::units::kMillisecond),
    .default_value = kDefaultTimeLimitMs,
    .flags = console::CVarFlags::kNone,
    .min_value = 0.0,
    .max_value = static_cast<double>(kMaxTimeLimitMs),
  });
}

auto ScriptingModule::ApplyConsoleCVars(
  const observer_ptr<const console::Console> console) noexcept -> void
{
  if (console == nullptr) {
    return;
  }

  bool logs_enabled = input_bridge_logs_enabled_;
  if (console->TryGetCVarValue<bool>(
        kCVarScriptingInputBridgeLogs, logs_enabled)) {
    input_bridge_logs_enabled_ = logs_enabled;
  }

  int64_t log_verbosity = input_bridge_log_verbosity_;
  if (console->TryGetCVarValue<int64_t>(
        kCVarScriptingInputBridgeLogVerbosity, log_verbosity)) {
    input_bridge_log_verbosity_ = static_cast<int>(log_verbosity);
  }

  int64_t time_limit_ms = kDefaultTimeLimitMs;
  if (console->TryGetCVarValue<int64_t>(
        kCVarScriptingTimeLimit, time_limit_ms)) {
    monitor_->SetTimeLimit(std::chrono::milliseconds { time_limit_ms });
  }
}

auto ScriptingModule::RegisterDefaultBindingPacks() -> bool
{
  for (auto& pack : bindings::CreateDefaultBindingPacks()) {
    if (!pack || !RegisterBindingPack(std::move(pack))) {
      DLOG_F(ERROR, "failed to register default scripting pack");
      return false;
    }
  }

  return true;
}

auto ScriptingModule::OnFrameStart(observer_ptr<engine::FrameContext> context)
  -> void
{
  EnsureSceneObservation(context);
  if (lua_state_ != nullptr) {
    const ScopedActiveFrameContext active_context(lua_state_, context);
    bindings::SetActiveEventPhase(lua_state_, "frame_start");
    bindings::QueueEngineEvent(lua_state_, "frame.start", "frame_start");
  }

  const auto result = InvokePhaseHook("on_frame_start", context);
  if (!result.ok) {
    ReportHookError(context, "on_frame_start", result);
  }

  if (lua_state_ != nullptr) {
    const ScopedActiveFrameContext active_context(lua_state_, context);
    DispatchEvents(context, "frame_start");
  }
}

auto ScriptingModule::OnFixedSimulation(
  observer_ptr<engine::FrameContext> context) -> co::Co<>
{
  EnsureSceneObservation(context);
  if (lua_state_ != nullptr) {
    const ScopedActiveFrameContext active_context(lua_state_, context);
    bindings::SetActiveEventPhase(lua_state_, "fixed_simulation");
    step_edges_.Take(*context);
    step_edges_.BeginStep();
    dice_.BeginTick(context->GetTick().random_seed);
    bindings::SetStepEdges(lua_state_, observer_ptr { &step_edges_ });
  }

  const auto result = InvokePhaseHook("on_fixed_simulation", context);
  if (!result.ok) {
    ReportHookError(context, "on_fixed_simulation", result);
  }
  RunInstances(context, InstanceHook::kFixedSimulation);

  if (lua_state_ != nullptr) {
    const ScopedActiveFrameContext active_context(lua_state_, context);
    DispatchEvents(context, "fixed_simulation");
    bindings::SetStepEdges(lua_state_, nullptr);
  }
  co_return;
}

auto ScriptingModule::OnFixedSceneMutation(
  observer_ptr<engine::FrameContext> context) -> co::Co<>
{
  if (lua_state_ != nullptr) {
    const ScopedActiveFrameContext active_context(lua_state_, context);
    bindings::SetActiveEventPhase(lua_state_, "fixed_scene_mutation");
    // What the player has done is seen by both parts of the tick.
    bindings::SetStepEdges(lua_state_, observer_ptr { &step_edges_ });
  }

  const auto result = InvokePhaseHook("on_fixed_scene_mutation", context);
  if (!result.ok) {
    ReportHookError(context, "on_fixed_scene_mutation", result);
  }
  RunInstances(context, InstanceHook::kFixedSceneMutation);

  if (lua_state_ != nullptr) {
    const ScopedActiveFrameContext active_context(lua_state_, context);
    DispatchEvents(context, "fixed_scene_mutation");
    bindings::SetStepEdges(lua_state_, nullptr);
    dice_.EndTick();
  }
  co_return;
}

auto ScriptingModule::OnGameplay(observer_ptr<engine::FrameContext> context)
  -> co::Co<>
{
  EnsureSceneObservation(context);

  if (lua_state_ != nullptr) {
    const ScopedActiveFrameContext active_context(lua_state_, context);
    bindings::SetActiveEventPhase(lua_state_, "gameplay");
    step_edges_.Take(*context);
    input_event_bridge_.QueueActionEdgeEvents(lua_state_, context,
      input_bridge_logs_enabled_, input_bridge_log_verbosity_);
    RunGameplayCommands();
  }

  const auto result = InvokePhaseHook("on_gameplay", context);
  if (!result.ok) {
    ReportHookError(context, "on_gameplay", result);
  }

  RunInstances(context, InstanceHook::kGameplay);

  if (lua_state_ != nullptr) {
    const ScopedActiveFrameContext active_context(lua_state_, context);
    DeliverLoads(context);
    DispatchEvents(context, "gameplay");
  }

  co_return;
}

auto ScriptingModule::OnSceneMutation(
  observer_ptr<engine::FrameContext> context) -> co::Co<>
{
  EnsureSceneObservation(context);
  if (lua_state_ != nullptr) {
    const ScopedActiveFrameContext active_context(lua_state_, context);
    bindings::SetActiveEventPhase(lua_state_, "scene_mutation");
  }

  const auto result = InvokePhaseHook("on_scene_mutation", context);
  if (!result.ok) {
    ReportHookError(context, "on_scene_mutation", result);
  }

  RunInstances(context, InstanceHook::kSceneMutation);

  if (lua_state_ != nullptr) {
    const ScopedActiveFrameContext active_context(lua_state_, context);
    DispatchEvents(context, "scene_mutation");
  }
  co_return;
}

auto ScriptingModule::OnFrameEnd(observer_ptr<engine::FrameContext> context)
  -> void
{
  if (lua_state_ != nullptr) {
    const ScopedActiveFrameContext active_context(lua_state_, context);
    bindings::SetActiveEventPhase(lua_state_, "frame_end");
    bindings::QueueEngineEvent(lua_state_, "frame.end", "frame_end");
  }

  const auto result = InvokePhaseHook("on_frame_end", context);
  if (!result.ok) {
    ReportHookError(context, "on_frame_end", result);
  }

  if (lua_state_ != nullptr) {
    const ScopedActiveFrameContext active_context(lua_state_, context);
    DispatchEvents(context, "frame_end");
    CHECK_F(lua_gettop(lua_state_) == 0,
      "{} values are left on the Luau stack after a frame",
      lua_gettop(lua_state_));
  }
  AdvanceMeasurement();
}

auto ScriptingModule::ExecuteScript(const ScriptExecutionRequest& request)
  -> ScriptExecutionResult
{
  if (lua_state_ == nullptr) {
    return ErrorResult(
      "runtime", "cannot execute script: luau module is not attached");
  }
  const auto stack_guard
    = bindings::StackGuard { lua_state_, "ExecuteScript(request)" };

  const Luau::CompileOptions options {
    .optimizationLevel = 1,
    .debugLevel = 2,
  };
  const std::string bytecode
    = Luau::compile(std::string(request.source_text.get()), options);

  lua_getref(lua_state_, global_env_ref_);
  const auto env_index = lua_gettop(lua_state_);

  const std::string chunk_name_string { request.chunk_name.get() };
  const auto load_status = luau_load(lua_state_, chunk_name_string.c_str(),
    bytecode.data(), bytecode.size(), env_index);
  if (load_status != LUA_OK) {
    const auto error_message = LuaToString(lua_state_, kLuaStackTop);
    lua_pop(lua_state_, 2); // error + global_env
    return ErrorResult("compile_or_load", error_message);
  }
  lua_remove(lua_state_, env_index); // remove global_env
  // stack now contains only the loaded chunk

  const ScriptCallMonitor::Call monitored(observer_ptr { monitor_.get() }, {});
  const auto call_status = lua_pcall(lua_state_, kLuaNoArgs, kLuaNoResults, 0);
  CHECK_F(call_status != LUA_ERRERR,
    "lua_pcall returned LUA_ERRERR in ExecuteScript(request)");
  if (call_status != LUA_OK) {
    const auto error_message = BuildLuaErrorWithTraceback(lua_state_);
    LOG_F(ERROR, "ExecuteScript failed at runtime: {}", error_message);
    lua_pop(lua_state_, 1); // original error object
    return ErrorResult("runtime", error_message);
  }

  return OkResult();
}

auto ScriptingModule::InitializeSandbox() -> ScriptExecutionResult
{
  if (lua_state_ == nullptr) {
    return ErrorResult("bootstrap", "lua state is null");
  }

  luaL_openlibs(lua_state_);
  dice_.Attach(lua_state_);
  luaL_sandbox(lua_state_);
  runtime_env_ref_ = CreateRuntimeEnvironment(lua_state_);

  load_queue_.StartSession();

  for (const auto& pack : binding_packs_) {
    if (!pack
      || !pack->Register(bindings::contracts::ScriptBindingPackContext {
        .lua_state = lua_state_,
        .runtime_env_ref = runtime_env_ref_,
      })) {
      return ErrorResult("bootstrap",
        std::string("failed to register lua engine bindings pack: ")
          .append(pack ? pack->Name() : "<null>"));
    }
  }

  lua_getref(lua_state_, runtime_env_ref_);
  lua_getfield(lua_state_, -1, "oxygen");
  if (lua_istable(lua_state_, -1)) {
    bindings::bridge::CloseTables(lua_state_, -1, "oxygen");
  }
  lua_pop(lua_state_, 1);

  // Finally freeze the entire environment table
  lua_setreadonly(lua_state_, -1, 1);
  lua_pop(lua_state_, 1);

  // Create the shared Global Environment for ExecuteScript and as base for
  // slots
  lua_newtable(lua_state_); // global_env
  lua_newtable(lua_state_); // mt
  lua_getref(lua_state_, runtime_env_ref_);
  lua_setfield(lua_state_, -2, "__index");
  ProtectMetatable(lua_state_);
  lua_setmetatable(lua_state_, -2);

  lua_pushvalue(lua_state_, -1);
  lua_setfield(lua_state_, -2, "_G"); // global_env._G = global_env

  global_env_ref_ = lua_ref(lua_state_, -1);
  lua_settop(lua_state_, 0);

  return OkResult();
}

auto ScriptingModule::RegisterBindingPack(
  bindings::contracts::ScriptBindingPackPtr pack) -> bool
{
  const bool is_closed = runtime_env_ref_ != LUA_NOREF;
  if (!pack || is_closed) {
    return false;
  }

  const auto already_registered = std::ranges::any_of(
    binding_packs_, [&pack](const auto& existing) -> bool {
      return existing && existing->Name() == pack->Name();
    });
  if (already_registered) {
    return false;
  }

  binding_packs_.push_back(std::move(pack));
  return true;
}

auto ScriptingModule::UnregisterBindingPack(std::string_view pack_name) -> bool
{
  const auto old_size = binding_packs_.size();
  std::erase_if(binding_packs_, [pack_name](const auto& pack) -> bool {
    return pack && pack->Name() == pack_name;
  });
  return old_size != binding_packs_.size();
}

auto ScriptingModule::SubmitLoad(
  ScriptLoadCallback load, const ScriptingSessionId session_id) -> void
{
  load_queue_.Submit(std::move(load), session_id);
}

auto ScriptingModule::AddDiagnosticHandler(ScriptDiagnosticHandler handler)
  -> ScriptDiagnosticHandlerId
{
  const auto id = ScriptDiagnosticHandlerId { next_diagnostic_handler_id_++ };
  diagnostic_handlers_.emplace_back(id, std::move(handler));
  return id;
}

auto ScriptingModule::RemoveDiagnosticHandler(
  const ScriptDiagnosticHandlerId id) -> bool
{
  return std::erase_if(diagnostic_handlers_, [id](const auto& entry) -> bool {
    return entry.first == id;
  }) > 0;
}

auto ScriptingModule::SetDiagnosticSources(
  std::shared_ptr<const SourceProvider> sources) -> void
{
  diagnostic_sources_ = std::move(sources);
}

auto ScriptingModule::GetSessionId() const -> ScriptingSessionId
{
  return load_queue_.GetSessionId();
}

auto ScriptingModule::ProvideCode(
  scene::SceneNode& node, const scene::ScriptingComponent::Slot& slot) -> void
{
  auto why = std::string("there is no content to take it from");
  if (const auto loader = engine_->GetAssetLoader()) {
    const auto resolver = ScriptSourceResolver(engine_->GetPathFinder());
    const auto code = SlotCodeProvider(*loader, resolver,
      observer_ptr { &engine_->GetScriptCompilationService() },
      [this](
        const ScriptDiagnostic& diagnostic) -> void { Announce(diagnostic); });
    const auto provided
      = code.Provide(node, slot, slot.Asset(), SlotCodeProvider::When::kNow);
    if (provided) {
      return;
    }
    why = provided.error();
  }
  auto scripting = node.GetScripting();
  const auto slots = scripting.Slots();
  auto diagnostic = SlotDiagnostic(DiagnosticCode::kAttachFailed,
    std::move(why), { fmt::format("script: {}", SlotSourceName(slot)) });
  diagnostic.slot = SlotContext {
    .node = std::string(node.GetName()),
    .slot_index = static_cast<uint32_t>(std::distance(slots.begin(),
      std::ranges::find(
        slots, slot.Id(), &scene::ScriptingComponent::Slot::Id))),
    .hook = "attach",
  };
  scripting.MarkSlotCompilationFailed(slot, diagnostic.message);
  Announce(diagnostic);
}

auto ScriptingModule::WillHear(
  const scene::SceneNode& node, const std::string_view message) const -> bool
{
  return std::ranges::any_of(node.GetScripting().Slots(),
    [this, &node, message](const auto& slot) -> bool {
      const auto hears = slot.Asset() != nullptr
        && std::ranges::contains(slot.Asset()->Declarations().hears, message,
          &data::ScriptMessage::name);
      if (!hears || !slot.IsEnabled() || slot.HasFailed()) {
        return false;
      }
      const auto runtime = slot_runtimes_.find(
        { .node_handle = node.GetHandle(), .slot_id = slot.Id() });
      return runtime == slot_runtimes_.end()
        || (!runtime->second.started && !runtime->second.faulted);
    });
}

auto ScriptingModule::WarnIfUnknown(
  const DeclaredName kind, const std::string_view name) -> void
{
  const auto scene = observed_scene_.lock();
  if (!scene || !known_names_.emplace(kind, name).second) {
    return;
  }
  const auto names = NamesInScene(*scene, kind, engine_->GetAssetLoader());
  if (names.contains(name)) {
    return;
  }
  const auto what = [kind] -> std::string_view {
    switch (kind) {
    case DeclaredName::kHeard:
      return "hears";
    case DeclaredName::kSaid:
      return "says";
    case DeclaredName::kState:
      return "has the state";
    }
    return {};
  }();
  auto diagnostic = ScriptDiagnostic {
    .severity = DiagnosticSeverity::kWarning,
    .code = DiagnosticCode::kUnknownDeclaredName,
    .message = fmt::format("no script of the game {} `{}`", what, name),
    .labels = {},
    .notes = {},
    .help = std::nullopt,
    .slot = std::nullopt,
  };
  if (auto place = detail::PlaceOfCall(lua_state_)) {
    diagnostic.labels.push_back({
      .span = std::move(*place),
      .message = "is it misspelled?",
      .primary = true,
    });
  }
  const auto meant = FindSimilarName(
    name, std::vector<std::string_view> { names.begin(), names.end() });
  if (!meant.empty()) {
    diagnostic.help = Suggestion {
      .message = fmt::format("did you mean `{}`?", meant),
      .span = std::nullopt,
      .replacement = std::nullopt,
    };
  }
  Announce(diagnostic);
}

auto ScriptingModule::DeliverLoads(
  const observer_ptr<engine::FrameContext> context) -> void
{
  // Outside of instances there is nobody to stop, only an error to report.
  auto no_instance = SlotRuntimeState {};
  for (const auto& load : load_queue_.Take()) {
    const auto instance = load.owner == 0 ? observer_ptr { &no_instance }
                                          : FindInstance(load.owner);
    if (instance != nullptr) {
      if (auto failure = CallLoadFunction(*instance, load)) {
        FaultInstance(
          *instance, context, load.binding_name, std::move(*failure));
      }
    }
    lua_unref(lua_state_, load.function_ref);
  }
}

auto ScriptingModule::CallLoadFunction(const SlotRuntimeState& state,
  const ScriptLoadCallback& load) -> std::optional<ScriptDiagnostic>
{
  const auto stack_guard
    = bindings::StackGuard { lua_state_, "CallLoadFunction" };
  const bindings::ScopedEventListenerOwner owner_scope(lua_state_, load.owner);
  const ScriptCallMonitor::Call monitored(observer_ptr { monitor_.get() },
    { .owner = load.owner, .memory_category = state.memory_category });
  detail::PushErrorFrameCollector(lua_state_, &error_frames_);
  const auto handler_index = lua_gettop(lua_state_);
  lua_getref(lua_state_, load.function_ref);
  load.push_result(lua_state_);
  const auto call_status
    = lua_pcall(lua_state_, 1, kLuaNoResults, handler_index);
  CHECK_F(call_status != LUA_ERRERR,
    "lua_pcall returned LUA_ERRERR in CallLoadFunction");
  if (call_status != LUA_OK) {
    auto diagnostic = RuntimeDiagnostic(state, load.binding_name);
    lua_pop(lua_state_, 2); // error object and handler
    return diagnostic;
  }
  lua_pop(lua_state_, 1); // handler
  return std::nullopt;
}

auto ScriptingModule::InstanceOf(const uint64_t event_owner_id)
  -> observer_ptr<SlotRuntimeState>
{
  const auto found
    = std::ranges::find_if(slot_runtimes_, [&](const auto& entry) -> bool {
        return entry.second.event_owner_id == event_owner_id;
      });
  return event_owner_id == 0 || found == slot_runtimes_.end()
    ? nullptr
    : observer_ptr { &found->second };
}

auto ScriptingModule::FindInstance(const uint64_t event_owner_id)
  -> observer_ptr<SlotRuntimeState>
{
  for (auto& [key, state] : slot_runtimes_) {
    if (state.event_owner_id == event_owner_id) {
      return !state.faulted && IsCurrentSlotRuntime(key, state)
        ? observer_ptr { &state }
        : nullptr;
    }
  }
  return nullptr;
}

auto ScriptingModule::InvokePhaseHook(const std::string_view hook_name,
  observer_ptr<engine::FrameContext> context) -> ScriptExecutionResult
{
  if (lua_state_ == nullptr) {
    return ErrorResult("runtime", "lua state is null");
  }
  const auto stack_guard
    = bindings::StackGuard { lua_state_, "InvokePhaseHook" };
  const int hook_entry_top = lua_gettop(lua_state_);

  const bool found_env_hook
    = TryGetHookFunctionFromEnvironment(lua_state_, global_env_ref_, hook_name);
  if (found_env_hook) {
    CHECK_F(lua_gettop(lua_state_) == hook_entry_top + 1,
      "InvokePhaseHook stack contract violated after env hook lookup "
      "(hook={}, entry_top={}, current_top={})",
      hook_name, hook_entry_top, lua_gettop(lua_state_));
  } else {
    CHECK_F(lua_gettop(lua_state_) == hook_entry_top,
      "InvokePhaseHook stack contract violated after env miss "
      "(hook={}, entry_top={}, current_top={})",
      hook_name, hook_entry_top, lua_gettop(lua_state_));

    const bool found_global_hook = TryGetHookFunction(lua_state_, hook_name);
    if (!found_global_hook) {
      CHECK_F(lua_gettop(lua_state_) == hook_entry_top,
        "InvokePhaseHook stack contract violated after global miss "
        "(hook={}, entry_top={}, current_top={})",
        hook_name, hook_entry_top, lua_gettop(lua_state_));
      return OkResult();
    }
    CHECK_F(lua_gettop(lua_state_) == hook_entry_top + 1,
      "InvokePhaseHook stack contract violated after global hook lookup "
      "(hook={}, entry_top={}, current_top={})",
      hook_name, hook_entry_top, lua_gettop(lua_state_));
  }
  const ScopedActiveFrameContext active_context(lua_state_, context);

  int arg_count = 0;
  if (context != nullptr) {
    using seconds_f = std::chrono::duration<float>;
    if (hook_name == "on_fixed_simulation"
      || hook_name == "on_fixed_scene_mutation") {
      const auto dt_seconds = std::chrono::duration_cast<seconds_f>(
        context->GetFixedDeltaTime().get())
                                .count();
      lua_pushnumber(lua_state_, dt_seconds);
      ++arg_count;
    } else if (hook_name == "on_gameplay") {
      const auto dt_seconds = std::chrono::duration_cast<seconds_f>(
        context->GetGameDeltaTime().get())
                                .count();
      lua_pushnumber(lua_state_, dt_seconds);
      ++arg_count;
    }
  }

  CHECK_F(lua_gettop(lua_state_) == hook_entry_top + 1 + arg_count,
    "InvokePhaseHook pre-pcall stack mismatch (hook={}, entry_top={}, "
    "arg_count={}, current_top={})",
    hook_name, hook_entry_top, arg_count, lua_gettop(lua_state_));

  const ScriptCallMonitor::Call monitored(observer_ptr { monitor_.get() }, {});
  const auto call_status = lua_pcall(lua_state_, arg_count, kLuaNoResults, 0);
  CHECK_F(call_status != LUA_ERRERR,
    "lua_pcall returned LUA_ERRERR in InvokePhaseHook(hook={})", hook_name);
  if (call_status != LUA_OK) {
    CHECK_F(lua_gettop(lua_state_) >= hook_entry_top + 1,
      "InvokePhaseHook error stack missing error object (hook={}, "
      "entry_top={}, "
      "current_top={})",
      hook_name, hook_entry_top, lua_gettop(lua_state_));
    const auto error_message = BuildLuaErrorWithTraceback(lua_state_);
    lua_pop(lua_state_, 1); // original error object
    return ErrorResult("phase_hook", error_message);
  }

  CHECK_F(lua_gettop(lua_state_) == hook_entry_top,
    "InvokePhaseHook post-pcall stack mismatch (hook={}, entry_top={}, "
    "current_top={})",
    hook_name, hook_entry_top, lua_gettop(lua_state_));

  return OkResult();
}

auto ScriptingModule::OnScriptSlotActivated(
  const scene::NodeHandle& node_handle,
  const scene::RuntimeScriptSlotId slot_id,
  const scene::ScriptingComponent::Slot& slot) noexcept -> void
{
  // A seeded runtime may precede the mutation dispatcher's first activation
  // notification. Reconcile its executable now, including old owner retirement.
  UpdateSlot(
    SlotRuntimeKey { .node_handle = node_handle, .slot_id = slot_id }, slot);
}

auto ScriptingModule::OnScriptSlotChanged(const scene::NodeHandle& node_handle,
  const scene::RuntimeScriptSlotId slot_id,
  const scene::ScriptingComponent::Slot& slot) noexcept -> void
{
  UpdateSlot(
    SlotRuntimeKey { .node_handle = node_handle, .slot_id = slot_id }, slot);
}

auto ScriptingModule::OnScriptSlotDeactivated(
  const scene::NodeHandle& node_handle,
  const scene::RuntimeScriptSlotId slot_id) noexcept -> void
{
  DeactivateSlot(
    SlotRuntimeKey { .node_handle = node_handle, .slot_id = slot_id });
}

auto ScriptingModule::EnsureSceneObservation(
  const observer_ptr<engine::FrameContext> context) -> void
{
  const auto scene = (context != nullptr) ? context->GetScene() : nullptr;
  const auto observed_scene = observed_scene_.lock();
  if (scene.get() == observed_scene.get()) {
    return;
  }

  if (observed_scene != nullptr) {
    (void)observed_scene->UnregisterObserver(
      observer_ptr<scene::ISceneObserver> { this });
  }

  observed_scene_.reset();
  if (scene != nullptr) {
    observed_scene_ = scene->weak_from_this();
  }
  active_frame_slots_.clear();
  active_slot_indices_.clear();
  active_slots_sorted_ = true;
  known_names_.clear();
  EndAllInstances();

  if (scene != nullptr) {
    const bool subscribed
      = scene->RegisterObserver(observer_ptr<scene::ISceneObserver> { this },
        scene::SceneMutationMask::kAllScriptSlotMutations);
    LOG_F(INFO, "scene mutation observer {}",
      subscribed ? "subscribed" : "already subscribed");

    // Observer registration receives only future mutations; seed active slots
    // from the current scene snapshot so pre-existing ready slots execute on
    // the next gameplay tick.
    auto nodes_to_visit = scene->GetRootNodes();
    while (!nodes_to_visit.empty()) {
      auto node = std::move(nodes_to_visit.back());
      nodes_to_visit.pop_back();

      if (!node.IsAlive()) {
        continue;
      }

      if (node.HasScripting()) {
        const auto scripting = node.GetScripting();
        for (const auto& slot : scripting.Slots()) {
          if (!slot.IsActive()) {
            continue;
          }

          ActivateSlot(
            SlotRuntimeKey {
              .node_handle = node.GetHandle(),
              .slot_id = slot.Id(),
            },
            slot);
        }
      }

      for (auto child = node.GetFirstChild(); child.has_value();
        child = child->GetNextSibling()) {
        nodes_to_visit.push_back(*child);
      }
    }
  }
}

auto ScriptingModule::ActivateSlot(const SlotRuntimeKey& key,
  const scene::ScriptingComponent::Slot& slot) -> void
{
  if (slot.Executable() == nullptr) {
    return;
  }

  if (const auto it = active_slot_indices_.find(key);
    it != active_slot_indices_.end()) {
    auto& active_slot = active_frame_slots_.at(it->second);
    if (active_slot.execution_order != slot.ExecutionOrder()) {
      active_slot.execution_order = slot.ExecutionOrder();
      active_slots_sorted_ = false;
    }
    return;
  }

  const auto scene = observed_scene_.lock();
  CHECK_NOTNULL_F(scene, "a slot is in the scene that is observed");
  active_slot_indices_.insert_or_assign(key, active_frame_slots_.size());
  active_frame_slots_.push_back(ActiveScriptSlot {
    .key = key,
    .node_birth = scene->GetNodeImplRef(key.node_handle).GetBirthNumber(),
    .execution_order = slot.ExecutionOrder(),
  });
  active_slots_sorted_ = false;
}

auto ScriptingModule::UpdateSlot(const SlotRuntimeKey& key,
  const scene::ScriptingComponent::Slot& slot) -> void
{
  if (slot.Executable() == nullptr) {
    DeactivateSlot(key);
    return;
  }

  ActivateSlot(key, slot);

  if (const auto runtime_it = slot_runtimes_.find(key);
    runtime_it != slot_runtimes_.end()) {
    auto& runtime = runtime_it->second;
    if (runtime.executable != slot.Executable()
      || runtime.last_known_fingerprint
        != ExecutableFingerprint(*slot.Executable())
      || !IsCurrentSlotRuntime(key, runtime)) {
      // The next phase creates a new instance from the new executable.
      EndInstance(runtime);
      slot_runtimes_.erase(runtime_it);
    }
  }
}

auto ScriptingModule::DeactivateSlot(const SlotRuntimeKey& key) -> void
{
  const auto idx_it = active_slot_indices_.find(key);
  if (idx_it != active_slot_indices_.end()) {
    const size_t index = idx_it->second;
    const size_t last_index = active_frame_slots_.size() - 1;
    if (index != last_index) {
      active_frame_slots_.at(index) = active_frame_slots_.at(last_index);
      active_slot_indices_[active_frame_slots_.at(index).key] = index;
      active_slots_sorted_ = false;
    }
    active_frame_slots_.pop_back();
    active_slot_indices_.erase(idx_it);
  }

  const auto runtime_it = slot_runtimes_.find(key);
  if (runtime_it != slot_runtimes_.end()) {
    EndInstance(runtime_it->second);
    slot_runtimes_.erase(runtime_it);
  }
}

auto ScriptingModule::SortActiveSlots() -> void
{
  if (active_slots_sorted_) {
    return;
  }
  // The place of a node in memory is no order: whoever makes nodes for the show
  // takes places as well. Later slots of a node have higher ids, so ids are in
  // the order of slots.
  using Rank = std::tuple<int32_t, uint64_t, uint64_t>;
  const auto order = [](const ActiveScriptSlot& slot) -> Rank {
    return { slot.execution_order, slot.node_birth, slot.key.slot_id.get() };
  };
  std::ranges::sort(
    active_frame_slots_, [&order](const auto& lhs, const auto& rhs) -> auto {
      return order(lhs) < order(rhs);
    });
  for (size_t i = 0; i < active_frame_slots_.size(); ++i) {
    active_slot_indices_[active_frame_slots_.at(i).key] = i;
  }
  active_slots_sorted_ = true;
}

auto ScriptingModule::EndAllInstances() -> void
{
  for (auto& [_, runtime] : slot_runtimes_) {
    EndInstance(runtime);
  }
  slot_runtimes_.clear();
}

auto ScriptingModule::RunInstances(
  const observer_ptr<engine::FrameContext> context, const InstanceHook hook)
  -> void
{
  if (lua_state_ == nullptr || context == nullptr
    || context->GetScene() == nullptr) {
    return;
  }

  SortActiveSlots();
  // Hooks may change the active set; iterate a stable copy of the order.
  std::vector<SlotRuntimeKey> keys;
  keys.reserve(active_frame_slots_.size());
  for (const auto& active_slot : active_frame_slots_) {
    keys.push_back(active_slot.key);
  }

  using seconds_f = std::chrono::duration<float>;
  const auto is_in_tick = hook == InstanceHook::kFixedSimulation
    || hook == InstanceHook::kFixedSceneMutation;
  const auto delta = is_in_tick ? context->GetFixedDeltaTime().get()
                                : context->GetGameDeltaTime().get();
  const float dt_seconds = std::chrono::duration_cast<seconds_f>(delta).count();
  const ScopedActiveFrameContext active_context(lua_state_, context);

  if (hook == InstanceHook::kFixedSimulation) {
    // Every instance that is ready starts before the rules of any run. It is in
    // the tick, so it is the same one however many pictures there are.
    for (const auto& key : keys) {
      const auto runtime = PrepareInstance(key, context);
      if (runtime == nullptr || runtime->started) {
        continue;
      }
      if (auto failure = CallInstanceHook(*runtime, "on_start", std::nullopt)) {
        FaultInstance(*runtime, context, "on_start", std::move(*failure));
      } else {
        runtime->started = true;
      }
    }
  }

  const auto hook_name = [hook] -> std::string_view {
    switch (hook) {
    case InstanceHook::kFixedSimulation:
      return "on_fixed_simulation";
    case InstanceHook::kFixedSceneMutation:
      return "on_fixed_scene_mutation";
    case InstanceHook::kGameplay:
      return "on_gameplay";
    case InstanceHook::kSceneMutation:
      return "on_scene_mutation";
    }
    return {};
  }();
  for (const auto& key : keys) {
    const auto runtime = PrepareInstance(key, context);
    if (runtime == nullptr || !runtime->started) {
      continue;
    }
    if (auto failure = CallInstanceHook(*runtime, hook_name, dt_seconds)) {
      FaultInstance(*runtime, context, hook_name, std::move(*failure));
    }
  }
}

auto ScriptingModule::PrepareInstance(
  const SlotRuntimeKey& key, const observer_ptr<engine::FrameContext> context)
  -> observer_ptr<SlotRuntimeState>
{
  const auto scene = context->GetScene();
  auto node = scene->GetNode(key.node_handle);
  if (!node.has_value() || !node->HasScripting()) {
    return nullptr;
  }
  const auto slots = node->GetScripting().Slots();
  const auto slot_it
    = std::ranges::find_if(slots, [&key](const auto& candidate) -> bool {
        return candidate.Id() == key.slot_id;
      });
  if (slot_it == slots.end()) {
    return nullptr;
  }
  const auto& slot = *slot_it;
  if (!slot.IsActive() || !slot.IsEnabled()) {
    return nullptr;
  }

  // In-place reloads and same-hash executable replacements need not emit
  // scene slot mutations. Reconcile against the attached slot every phase.
  auto& runtime = slot_runtimes_[key];
  runtime.slot_index = static_cast<uint32_t>(slot_it - slots.begin());
  if (runtime.executable != slot.Executable()
    || runtime.last_known_fingerprint
      != ExecutableFingerprint(*slot.Executable())
    || !IsCurrentSlotRuntime(key, runtime)) {
    const auto slot_index = runtime.slot_index;
    EndInstance(runtime); // Resets the state.
    runtime.slot_index = slot_index;
    if (auto failure = CreateInstance(key, runtime, *node, slot)) {
      FaultInstance(runtime, context, "load", std::move(*failure));
    }
  }
  return runtime.faulted ? nullptr : observer_ptr { &runtime };
}

auto ScriptingModule::CreateInstance(const SlotRuntimeKey& key,
  SlotRuntimeState& state, scene::SceneNode& node,
  const scene::ScriptingComponent::Slot& slot)
  -> std::optional<ScriptDiagnostic>
{
  const auto stack_guard
    = bindings::StackGuard { lua_state_, "CreateInstance" };

  state.executable = slot.Executable();
  state.last_known_fingerprint = ExecutableFingerprint(*state.executable);
  state.asset_key
    = slot.Asset() ? slot.Asset()->GetAssetKey() : data::AssetKey {};
  state.source_name = SlotSourceName(slot);
  state.node_name = std::string(node.GetName());
  state.slot = slot;
  state.node = node;
  const auto owner_impl = node.GetImpl();
  if (!owner_impl) {
    return SlotDiagnostic(
      DiagnosticCode::kLoadFailed, "the node that owns the slot is destroyed");
  }
  const auto incarnation = owner_impl->get()
                             .GetComponent<scene::ScriptingComponent>()
                             .IncarnationId();
  state.component_incarnation = incarnation;
  if (auto clash = FindStateClash(node, slot)) {
    return clash;
  }
  // What an instance before it has shown is over.
  node.GetScripting().ResetState(slot);
  state.event_owner_id = bindings::CreateEventListenerOwner(lua_state_,
    [scene = observed_scene_, key, incarnation,
      executable = std::weak_ptr<const ScriptExecutable>(state.executable),
      fingerprint = state.last_known_fingerprint] -> EventOwnerState {
      const auto owner_scene = scene.lock();
      const auto expected_executable = executable.lock();
      if (!owner_scene || !expected_executable) {
        return EventOwnerState::kGone;
      }
      auto owner = owner_scene->GetNode(key.node_handle);
      if (!owner || !owner->HasScripting()) {
        return EventOwnerState::kGone;
      }
      const auto impl = owner->GetImpl();
      if (!impl) {
        return EventOwnerState::kGone;
      }
      const auto& component
        = impl->get().GetComponent<scene::ScriptingComponent>();
      const auto current = component.IncarnationId() == incarnation
        ? component.TryGetSlot(key.slot_id)
        : nullptr;
      const auto runs_the_same = current != nullptr && !current->HasFailed()
        && current->Executable() == expected_executable
        && ExecutableFingerprint(*current->Executable()) == fingerprint;
      if (!runs_the_same) {
        return EventOwnerState::kGone;
      }
      return current->IsEnabled() ? EventOwnerState::kListening
                                  : EventOwnerState::kSilent;
    });
  const bindings::ScopedEventListenerOwner owner_scope(
    lua_state_, state.event_owner_id);

  state.memory_category = monitor_->MemoryCategoryOf(state.source_name);
  const ScriptCallMonitor::Call monitored(observer_ptr { monitor_.get() },
    {
      .owner = state.event_owner_id,
      .memory_category = state.memory_category,
    });

  state.instance_env_ref
    = CreateInstanceEnvironment(lua_state_, global_env_ref_);
  const auto bytecode = state.executable->BytecodeView();
  if (bytecode.empty()) {
    return SlotDiagnostic(DiagnosticCode::kLoadFailed,
      "the slot's executable has no bytecode",
      { fmt::format("script: {}", state.source_name) });
  }

  detail::PushErrorFrameCollector(lua_state_, &error_frames_);
  const auto handler_index = lua_gettop(lua_state_);
  lua_getref(lua_state_, state.instance_env_ref);
  const auto env_index = lua_gettop(lua_state_);
  const auto chunk_name = "@" + state.source_name;
  const auto load_status = luau_load(lua_state_, chunk_name.c_str(),
    // NOLINTNEXTLINE(*-reinterpret-cast)
    reinterpret_cast<const char*>(bytecode.data()), bytecode.size(), env_index);
  if (load_status != LUA_OK) {
    auto error_message = LuaToString(lua_state_, kLuaStackTop);
    lua_settop(lua_state_, handler_index - 1); // drop handler, env and error
    return SlotDiagnostic(DiagnosticCode::kLoadFailed,
      "the script bytecode could not be loaded",
      {
        std::move(error_message),
        fmt::format("script: {}", state.source_name),
      });
  }
  lua_remove(lua_state_, env_index); // keep chunk only

  const auto call_status = lua_pcall(lua_state_, kLuaNoArgs, 1, handler_index);
  CHECK_F(call_status != LUA_ERRERR,
    "lua_pcall returned LUA_ERRERR in CreateInstance");
  if (call_status != LUA_OK) {
    auto diagnostic = RuntimeDiagnostic(state, "load");
    lua_pop(lua_state_, 2); // error object and handler
    return diagnostic;
  }
  lua_remove(lua_state_, handler_index); // keep the returned value
  if (!bindings::IsScriptTable(lua_state_, kLuaStackTop)) {
    lua_pop(lua_state_, 1); // returned value
    auto diagnostic = SlotDiagnostic(DiagnosticCode::kNotAScript,
      "the script does not return its `oxygen.script` table",
      { fmt::format("script: {}", state.source_name) });
    diagnostic.help = Suggestion {
      .message = "end the script with `return` of the table created by "
                 "`oxygen.script`",
      .span = std::nullopt,
      .replacement = std::nullopt,
    };
    return diagnostic;
  }
  state.script_ref = lua_ref(lua_state_, kLuaStackTop);
  lua_pop(lua_state_, 1); // script table

  lua_newtable(lua_state_); // self
  bindings::PushSceneNode(lua_state_, node);
  lua_setfield(lua_state_, kLuaStackSecondTop, "node");
  using ScriptHandle = bindings::bridge::Conversion<api::scene::NodeScript>;
  const auto script = api::scene::NodeScript { node, slot };
  ScriptHandle::Write(lua_state_, script);
  lua_setfield(lua_state_, kLuaStackSecondTop, "script");
  bindings::PushOwnParams(lua_state_, slot, observed_scene_);
  lua_setfield(lua_state_, kLuaStackSecondTop, "params");
  bindings::PushOwnState(lua_state_, script);
  lua_setfield(lua_state_, kLuaStackSecondTop, "state");
  bindings::PushSay(lua_state_, script);
  lua_setfield(lua_state_, kLuaStackSecondTop, "say");
  lua_newtable(lua_state_); // metatable: methods resolve on the script
  lua_getref(lua_state_, state.script_ref);
  lua_setfield(lua_state_, kLuaStackSecondTop, "__index");
  lua_setmetatable(lua_state_, kLuaStackSecondTop);
  state.self_ref = lua_ref(lua_state_, kLuaStackTop);
  bindings::ListenToWhatItHears(lua_state_, script, kLuaStackTop);
  lua_pop(lua_state_, 1); // self
  return std::nullopt;
}

auto ScriptingModule::CallInstanceHook(SlotRuntimeState& state,
  const std::string_view hook_name, const std::optional<float> dt_seconds)
  -> std::optional<ScriptDiagnostic>
{
  const auto stack_guard
    = bindings::StackGuard { lua_state_, "CallInstanceHook" };
  if (!IsValidLuaRef(state.script_ref) || !IsValidLuaRef(state.self_ref)) {
    return SlotDiagnostic(
      DiagnosticCode::kLoadFailed, "the script instance is not loaded");
  }

  const bindings::ScopedEventListenerOwner owner_scope(
    lua_state_, state.event_owner_id);
  detail::PushErrorFrameCollector(lua_state_, &error_frames_);
  const auto handler_index = lua_gettop(lua_state_);
  const ScriptCallMonitor::Call monitored(observer_ptr { monitor_.get() },
    {
      .owner = state.event_owner_id,
      .memory_category = state.memory_category,
    });
  lua_getref(lua_state_, state.script_ref);
  if (!LookUpHook(lua_state_, hook_name, handler_index)) {
    auto diagnostic = RuntimeDiagnostic(state, hook_name);
    lua_pop(lua_state_, 2); // error object and handler
    return diagnostic;
  }
  if (!lua_isfunction(lua_state_, kLuaStackTop)) {
    lua_pop(lua_state_, 2); // non-function and handler
    return std::nullopt; // hooks are optional
  }

  lua_getref(lua_state_, state.self_ref);
  int arg_count = 1;
  if (dt_seconds.has_value()) {
    lua_pushnumber(lua_state_, *dt_seconds);
    ++arg_count;
  }
  const auto call_status
    = lua_pcall(lua_state_, arg_count, kLuaNoResults, handler_index);
  CHECK_F(call_status != LUA_ERRERR,
    "lua_pcall returned LUA_ERRERR in CallInstanceHook");
  if (call_status != LUA_OK) {
    auto diagnostic = RuntimeDiagnostic(state, hook_name);
    lua_pop(lua_state_, 2); // error object and handler
    return diagnostic;
  }
  lua_pop(lua_state_, 1); // handler
  return std::nullopt;
}

auto ScriptingModule::RuntimeDiagnostic(const SlotRuntimeState& state,
  const std::string_view hook_name) const -> ScriptDiagnostic
{
  return DiagnosticOf(
    state, hook_name, LuaToString(lua_state_, kLuaStackTop), error_frames_);
}

auto ScriptingModule::DiagnosticOf(const SlotRuntimeState& state,
  const std::string_view hook_name, const std::string_view error,
  const std::span<const detail::ScriptFrame> frames) const -> ScriptDiagnostic
{
  return detail::MakeRuntimeDiagnostic(detail::RuntimeErrorInput {
    .error_message = error,
    .frames = frames,
    .entry_name = hook_name,
    .sources = diagnostic_sources_.get(),
    .is_unset_reference = [&state](const std::string_view name) -> bool {
      return state.slot.has_value() && IsUnsetReference(*state.slot, name);
    },
  });
}

auto ScriptingModule::FaultInstance(SlotRuntimeState& state,
  const observer_ptr<engine::FrameContext> context,
  const std::string_view hook_name, ScriptDiagnostic diagnostic) -> void
{
  state.faulted = true;
  bindings::RetireEventListenerOwner(lua_state_, state.event_owner_id);
  if (state.node && state.slot) {
    state.node->GetScripting().EndState(*state.slot);
  }
  PublishDiagnostic(state, hook_name, std::move(diagnostic), context);
}

auto ScriptingModule::PublishDiagnostic(const SlotRuntimeState& state,
  const std::string_view hook_name, ScriptDiagnostic diagnostic,
  const observer_ptr<engine::FrameContext> context) -> void
{
  const bool has_slot = !state.source_name.empty();
  if (has_slot) {
    diagnostic.slot = SlotContext {
      .node = state.node_name,
      .slot_index = state.slot_index,
      .hook = std::string(hook_name),
    };
  } else {
    diagnostic.notes.push_back(fmt::format("in {}", hook_name));
  }
  if (context) {
    ReportContentError(context, FormatSummary(diagnostic));
  }
  Announce(diagnostic);
}

auto ScriptingModule::Announce(const ScriptDiagnostic& diagnostic) -> void
{
  static const auto kNoSources = SourceTextCache {};
  auto text = RenderText(
    diagnostic, diagnostic_sources_ ? *diagnostic_sources_ : kNoSources);
  if (text.ends_with('\n')) {
    text.pop_back();
  }
  if (diagnostic.severity == DiagnosticSeverity::kError) {
    LOG_F(ERROR, "{}", text);
  } else {
    LOG_F(WARNING, "{}", text);
  }
  // A handler may add or remove handlers.
  const auto handlers = diagnostic_handlers_;
  for (const auto& handler : handlers | std::views::values) {
    handler(diagnostic);
  }
}

auto ScriptingModule::EndInstance(SlotRuntimeState& state) -> void
{
  if (lua_state_ != nullptr) {
    if (state.started && !state.faulted) {
      // The node may already be gone; on_destroy sees self.node as it is.
      if (auto failure = CallInstanceHook(state, "on_destroy", std::nullopt)) {
        PublishDiagnostic(state, "on_destroy", std::move(*failure), nullptr);
      }
    }
    // Listeners registered by the instance, on_destroy included, end here.
    bindings::RetireEventListenerOwner(lua_state_, state.event_owner_id);
    for (const auto ref :
      { state.self_ref, state.script_ref, state.instance_env_ref }) {
      if (IsValidLuaRef(ref)) {
        lua_unref(lua_state_, ref);
      }
    }
  }
  state = SlotRuntimeState {};
}

auto ScriptingModule::IsCurrentSlotRuntime(
  const SlotRuntimeKey& key, const SlotRuntimeState& state) const -> bool
{
  if (state.component_incarnation.IsNil()) {
    return false;
  }
  const auto scene = observed_scene_.lock();
  if (!scene) {
    return false;
  }
  auto node = scene->GetNode(key.node_handle);
  if (!node || !node->HasScripting()) {
    return false;
  }
  const auto impl = node->GetImpl();
  if (!impl) {
    return false;
  }
  const auto& component = impl->get().GetComponent<scene::ScriptingComponent>();
  return component.IncarnationId() == state.component_incarnation
    && component.TryGetSlot(key.slot_id) != nullptr;
}

auto ScriptingModule::DispatchEvents(
  const observer_ptr<engine::FrameContext> context,
  const std::string_view phase) -> void
{
  const auto failures = bindings::DispatchEventsForPhase(lua_state_, phase);
  for (const auto& failure : failures) {
    ReportListenerFailure(context, failure);
  }
}

auto ScriptingModule::ReportListenerFailure(
  const observer_ptr<engine::FrameContext> context,
  const bindings::EventListenerFailure& failure) -> void
{
  const auto hook = failure.kind == bindings::EventKind::kTold
    ? "on_" + failure.event_name
    : fmt::format(
        "listener of {}", input_event_bridge_.EventText(failure.event_name));
  if (const auto instance = InstanceOf(failure.owner)) {
    FaultInstance(*instance, context, hook,
      DiagnosticOf(*instance, hook, failure.error, failure.frames));
    return;
  }
  const auto no_instance = SlotRuntimeState {};
  auto diagnostic
    = DiagnosticOf(no_instance, hook, failure.error, failure.frames);
  if (failure.owner != 0) {
    // An instance that has just ended, or the console, which gets a new owner.
    if (failure.owner == console_owner_id_) {
      console_owner_id_ = 0;
    }
    PublishDiagnostic(no_instance, hook, std::move(diagnostic), context);
    return;
  }
  // Nobody can be stopped, so it is a failure of the module.
  diagnostic.notes.push_back(fmt::format("in {}", hook));
  Announce(diagnostic);
  if (context != nullptr) {
    ReportError(context, FormatSummary(diagnostic));
  }
}

auto ScriptingModule::ReportHookError(
  observer_ptr<engine::FrameContext> context, const std::string_view hook_name,
  const ScriptExecutionResult& result) const -> void
{
  if (context == nullptr) {
    return;
  }

  const auto msg = std::string("script phase hook '")
                     .append(hook_name)
                     .append("' failed [")
                     .append(result.stage)
                     .append("]: ")
                     .append(result.message);

  LOG_SCOPE_F(ERROR, "Script Hook Error");
  LOG_F(ERROR, "hook_name: {}", hook_name);
  LOG_F(ERROR, "    stage: {}", result.stage);
  LOG_F(ERROR, "  message: {}", result.message);

  ReportError(context, msg);
}

} // namespace oxygen::scripting
