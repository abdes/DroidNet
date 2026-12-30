//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <Oxygen/Base/Detail/NamedType_skills.h>
#include <Oxygen/Base/Hash.h>
#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/NamedType.h>
#include <Oxygen/Base/Sha256.h>
#include <Oxygen/Base/Uuid.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/Scripting/ScriptExecutable.h>
#include <Oxygen/Engine/Scripting/ScriptSourceBlob.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Scripting/ScriptingComponent.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Scripting/Analysis/DiagnosticRenderer.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/Bindings/Contracts/IScriptBindingPack.h>
#include <Oxygen/Scripting/Input/ActionEdges.h>
#include <Oxygen/Scripting/Input/InputScriptEventBridge.h>
#include <Oxygen/Scripting/Module/DeclaredName.h>
#include <Oxygen/Scripting/Module/Dice.h>
#include <Oxygen/Scripting/Module/RuntimeDiagnostics.h>
#include <Oxygen/Scripting/Module/ScriptSourceReload.h>
#include <Oxygen/Scripting/api_export.h>

struct lua_State;

namespace oxygen {
class IAsyncEngine;
}

namespace oxygen::commands {
class CommandArgs;
struct CommandResult;
}

namespace oxygen::scripting {

namespace bindings {
  struct EventListenerFailure;
}

class ApiCallWatcher;
class ScriptCallMonitor;

struct ScriptExecutionResult {
  bool ok { false };
  std::string stage;
  std::string message;
};

using ScriptSourceText
  = NamedType<std::string_view, struct ScriptSourceTextTag>;
using ScriptChunkName = NamedType<std::string_view, struct ScriptChunkNameTag>;

struct ScriptExecutionRequest {
  ScriptSourceText source_text;
  ScriptChunkName chunk_name { std::string_view { "runtime" } };
};

using ScriptingSessionId
  = NamedType<uint64_t, struct ScriptingSessionIdTag, Comparable>;
constexpr ScriptingSessionId kInvalidScriptingSessionId { 0 };

//! The function that a script gave with a request to load something.
struct ScriptLoadCallback {
  //! The event owner of the instance that asked; zero outside of instances.
  uint64_t owner { 0 };
  int function_ref { -1 };
  //! The binding that took the request, for diagnostics.
  std::string binding_name;
  //! Pushes what was loaded, or nil.
  std::function<void(lua_State*)> push_result;
};

//! Receives the script diagnostics published by the scripting module.
using ScriptDiagnosticHandler = std::function<void(const ScriptDiagnostic&)>;
using ScriptDiagnosticHandlerId
  = NamedType<uint64_t, struct ScriptDiagnosticHandlerIdTag, Comparable>;

//! Finished loads that wait for the gameplay phase; fed from any thread.
/*!
 Loads of a session that is no longer current are dropped: their functions
 went with its Lua state.
*/
class ScriptLoadQueue {
public:
  ScriptLoadQueue() = default;
  ~ScriptLoadQueue() = default;

  OXYGEN_MAKE_NON_COPYABLE(ScriptLoadQueue)
  OXYGEN_MAKE_NON_MOVABLE(ScriptLoadQueue)

  auto StartSession() -> void
  {
    current_session_id_.fetch_add(1, std::memory_order_acq_rel);
    Clear();
  }

  auto Clear() -> void { static_cast<void>(Take()); }

  auto Submit(ScriptLoadCallback load, ScriptingSessionId session_id) -> void
  {
    const std::scoped_lock lock(mutex_);
    if (session_id == GetSessionId()) {
      finished_.push_back(std::move(load));
    }
  }

  //! The loads that finished since the last call, in order.
  [[nodiscard]] auto Take() -> std::vector<ScriptLoadCallback>
  {
    const std::scoped_lock lock(mutex_);
    return std::exchange(finished_, {});
  }

  [[nodiscard]] auto GetSessionId() const -> ScriptingSessionId
  {
    return ScriptingSessionId { current_session_id_.load(
      std::memory_order_acquire) };
  }

private:
  std::atomic<uint64_t> current_session_id_ {
    kInvalidScriptingSessionId.get()
  };
  std::mutex mutex_;
  std::vector<ScriptLoadCallback> finished_;
};

/*!
  Primary engine module for Lua/Luau script execution and lifetime management.

  The ScriptingModule manages the global Lua state, initializes the sandboxed
  environment, and executes scripts attached to SceneNodes via the
  ScriptingComponent.

  Each ready slot is one script instance. Its chunk returns the table made by
  `oxygen.script`; the instance `self` indexes that table and carries
  `self.node` and the read-only `self.params`. Hooks are optional methods:
  `on_start(self)` runs once in the rules of the first tick after the slot is
  ready, before any `on_fixed_simulation` of that tick, and no other hook runs
  before it; `on_fixed_simulation`, `on_fixed_scene_mutation`, `on_gameplay` and
  `on_scene_mutation` receive `(self, dt)`; and
  `on_destroy(self)` runs when a started instance ends (slot removed, node
  destroyed, scene changed, executable changed or module shut down). Within a
  phase, instances run by execution order, then node order, then slot
  position. Event and input listeners registered by an instance are released
  after its `on_destroy`.

  ### Key Responsibilities
  - **Environment Sandboxing**: Ensures scripts run in isolated environments
    with restricted access to dangerous Lua globals.
  - **Hot-Reload Integration**: Subscribes to AssetLoader events to
    automatically update running script instances when disk files change.
  - **Lifecycle Management**: Starts, runs and ends script instances during
    the engine phases.
  - **Binding Pack Registration**: Serves as the registry for C++ engine
    bindings exposed to Lua.

  ### Design Contracts
  - **Thread-Safety**: All Lua execution occurs on the
  main engine thread.
    Finished loads may come from any thread, through `SubmitLoad`.
  - **Instance Isolation**: Each script instance
  (Slot) has its own private
    global table, preventing side-effects between
  different game objects.
    Slot initialization and execution failures are content errors. A faulted
    slot stops executing until its executable changes; healthy slots and the
    compiler remain available.
  - **Diagnostics**: Each load, binding or hook failure of an instance is
    published once as a `ScriptDiagnostic` (S06xx, S07xx) with its slot
    context: logged as rendered text and passed to the diagnostic handlers.
    Slot chunks are named `@<source>`, the script asset's source path or
    name, so runtime errors map back to source lines.
  - **Priority Contract**: Runs before the modules of the game, so that these
  see what scripts have done. Use `engine::kScriptingModulePriority`.
*/
class ScriptingModule final : public engine::EngineModule,
                              public scene::ISceneObserver {
  OXYGEN_TYPED(ScriptingModule)

public:
  OXGN_SCRP_API explicit ScriptingModule(engine::ModulePriority priority);
  OXGN_SCRP_API ~ScriptingModule() override;

  OXYGEN_MAKE_NON_COPYABLE(ScriptingModule)
  OXYGEN_DEFAULT_MOVABLE(ScriptingModule)

  [[nodiscard]] auto GetName() const noexcept -> std::string_view override
  {
    return "ScriptingModule";
  }

  [[nodiscard]] auto GetPriority() const noexcept
    -> engine::ModulePriority override
  {
    return priority_;
  }

  [[nodiscard]] auto GetSupportedPhases() const noexcept
    -> engine::ModulePhaseMask override
  {
    return engine::MakeModuleMask<core::PhaseId::kFrameStart,
      core::PhaseId::kFixedSimulation, core::PhaseId::kFixedSceneMutation,
      core::PhaseId::kGameplay, core::PhaseId::kSceneMutation,
      core::PhaseId::kFrameEnd>();
  }

  OXGN_SCRP_NDAPI auto OnAttached(observer_ptr<IAsyncEngine> engine) noexcept
    -> bool override;
  OXGN_SCRP_API auto OnShutdown() noexcept -> void override;
  //! Ends every instance and replaces the Lua state, so no script global or
  //! pending task outlives the session.
  OXGN_SCRP_API auto OnSessionEnd(observer_ptr<IAsyncEngine> engine) noexcept
    -> void override;
  OXGN_SCRP_API auto RegisterConsoleBindings(
    observer_ptr<console::Console> console) noexcept -> void override;
  OXGN_SCRP_API auto RegisterCommands(
    observer_ptr<commands::CommandRegistry> registry) noexcept -> void override;
  OXGN_SCRP_API auto ApplyConsoleCVars(
    observer_ptr<const console::Console> console) noexcept -> void override;

  OXGN_SCRP_API auto OnFrameStart(observer_ptr<engine::FrameContext> context)
    -> void override;
  OXGN_SCRP_API auto OnFixedSimulation(
    observer_ptr<engine::FrameContext> context) -> co::Co<> override;
  OXGN_SCRP_API auto OnFixedSceneMutation(
    observer_ptr<engine::FrameContext> context) -> co::Co<> override;
  OXGN_SCRP_API auto OnGameplay(observer_ptr<engine::FrameContext> context)
    -> co::Co<> override;
  OXGN_SCRP_API auto OnSceneMutation(observer_ptr<engine::FrameContext> context)
    -> co::Co<> override;
  OXGN_SCRP_API auto OnFrameEnd(observer_ptr<engine::FrameContext> context)
    -> void override;

  OXGN_SCRP_API auto OnScriptSlotActivated(const scene::NodeHandle& node_handle,
    scene::RuntimeScriptSlotId slot_id,
    const scene::ScriptingComponent::Slot& slot) noexcept -> void override;
  OXGN_SCRP_API auto OnScriptSlotChanged(const scene::NodeHandle& node_handle,
    scene::RuntimeScriptSlotId slot_id,
    const scene::ScriptingComponent::Slot& slot) noexcept -> void override;
  OXGN_SCRP_API auto OnScriptSlotDeactivated(
    const scene::NodeHandle& node_handle,
    scene::RuntimeScriptSlotId slot_id) noexcept -> void override;

  //! For testing only. Should never be used for engine runtime.
  OXGN_SCRP_NDAPI auto ExecuteScript(const ScriptExecutionRequest& request)
    -> ScriptExecutionResult;
  //! Adds functions to what scripts can call. False once the module is
  //! attached: all scripts share the API, so it is closed when it starts. The
  //! default packs are only added when there is no other, so whoever adds one
  //! adds those as well.
  OXGN_SCRP_NDAPI auto RegisterBindingPack(
    bindings::contracts::ScriptBindingPackPtr pack) -> bool;
  OXGN_SCRP_NDAPI auto UnregisterBindingPack(std::string_view pack_name)
    -> bool;

  //! Gives a slot that was added while the scene runs its code, as the slots
  //! of a scene get it. When there is none, the slot fails with a diagnostic.
  OXGN_SCRP_API auto ProvideCode(scene::SceneNode& node,
    const scene::ScriptingComponent::Slot& slot) -> void;

  //! Whether a script of the node declares that it hears this message, and has
  //! still to start. A message for it waits.
  OXGN_SCRP_NDAPI auto WillHear(
    const scene::SceneNode& node, std::string_view message) const -> bool;

  //! Reports a name that no script of the game declares, once. It looks at the
  //! scripts of the scene, and at those that they have as parameters.
  OXGN_SCRP_API auto WarnIfUnknown(DeclaredName kind, std::string_view name)
    -> void;

  //! Hands a finished load to the script that asked for it, in the gameplay
  //! phase after the hooks. Safe from any thread.
  /*!
   Its function runs as part of the instance that asked: listeners that it
   makes belong to the instance, and an error in it stops the instance. It is
   not called when the instance or the session has ended.
  */
  OXGN_SCRP_API auto SubmitLoad(
    ScriptLoadCallback load, ScriptingSessionId session_id) -> void;

  [[nodiscard]] OXGN_SCRP_API auto GetSessionId() const -> ScriptingSessionId;

  //! Adds a receiver of every published script diagnostic.
  /*!
   Handlers run on the main thread, in the order they were added, when an
   instance fails to load or a hook raises an error.
  */
  OXGN_SCRP_NDAPI auto AddDiagnosticHandler(ScriptDiagnosticHandler handler)
    -> ScriptDiagnosticHandlerId;
  //! Removes a handler; returns false when `id` is not registered.
  OXGN_SCRP_API auto RemoveDiagnosticHandler(ScriptDiagnosticHandlerId id)
    -> bool;
  //! Sets the sources used to render diagnostics and locate their causes.
  /*!
   Without sources, diagnostics name the line but show no excerpt, and
   unset-parameter help cannot be given.
  */
  OXGN_SCRP_API auto SetDiagnosticSources(
    std::shared_ptr<const SourceProvider> sources) -> void;

private:
  struct SlotRuntimeKey {
    scene::NodeHandle node_handle;
    scene::RuntimeScriptSlotId slot_id;

    [[nodiscard]] auto operator==(const SlotRuntimeKey&) const noexcept -> bool
      = default;
  };

  struct SlotRuntimeKeyHash {
    [[nodiscard]] auto operator()(const SlotRuntimeKey& key) const noexcept
      -> std::size_t
    {
      std::size_t seed = std::hash<scene::NodeHandle> {}(key.node_handle);
      HashCombine(seed, key.slot_id);
      return seed;
    }
  };

  struct ActiveScriptSlot {
    SlotRuntimeKey key;
    //! Lower for an older node.
    uint64_t node_birth { 0 };
    int32_t execution_order { 0 };
  };

  //! One script instance: the slot's script table and its `self`.
  struct SlotRuntimeState {
    std::shared_ptr<const ScriptExecutable> executable;
    data::AssetKey asset_key;
    //! Chunk name without `@`: the script's source path or asset name.
    std::string source_name;
    //! Slot context of the instance's diagnostics.
    std::string node_name;
    //! Where the slot is on its node now; it moves up when one before it is
    //! removed.
    uint32_t slot_index { 0 };
    base::Sha256Digest last_known_fingerprint {};
    int instance_env_ref { -1 };
    int script_ref { -1 };
    int self_ref { -1 };
    //! `on_start` completed; only started instances receive other hooks.
    bool started { false };
    //! Loading or a hook failed; no further hooks until the executable
    //! changes.
    bool faulted { false };
    uint64_t event_owner_id { 0 };
    //! Where Luau counts the memory of its script.
    uint8_t memory_category { 0 };
    Uuid component_incarnation;
    //! The slot of the instance, for diagnostics. It has the present values.
    std::optional<scene::ScriptingComponent::Slot> slot;
    std::optional<scene::SceneNode> node;
  };

  //! Per-frame instance hooks, each run in instance order.
  enum class InstanceHook : uint8_t {
    kFixedSimulation,
    kFixedSceneMutation,
    kGameplay,
    kSceneMutation,
  };

  //! A command that waits for a frame, and those who wait for its result.
  struct PendingCommand;
  using PendingCommandPtr = std::shared_ptr<PendingCommand>;
  using InstanceMap
    = std::unordered_map<SlotRuntimeKey, SlotRuntimeState, SlotRuntimeKeyHash>;

  // The commands are in ScriptingModuleCommands.cpp.
  auto RegisterMaintenanceCommands(commands::CommandRegistry& registry) -> void;
  auto RegisterInstanceCommands(commands::CommandRegistry& registry) -> void;
  auto RegisterApiCommands(commands::CommandRegistry& registry) -> void;
  auto RegisterMeasuringCommands(commands::CommandRegistry& registry) -> void;
  //! Runs \p command in the next gameplay phase, where scripts may do most.
  auto InGameplay(std::function<commands::CommandResult()> command)
    -> co::Co<commands::CommandResult>;
  //! Calls \p finish after some frames. Only one can measure at a time.
  auto AfterFrames(int64_t frames, const std::function<void()>& start,
    std::function<commands::CommandResult()> finish)
    -> co::Co<commands::CommandResult>;
  static auto ResultOf(PendingCommandPtr command)
    -> co::Co<commands::CommandResult>;
  auto RunGameplayCommands() -> void;
  auto AdvanceMeasurement() -> void;
  auto CancelPendingCommands() -> void;
  //! The instances whose node has this name, or else those whose node or script
  //! has it as a part. An empty text is for all of them.
  [[nodiscard]] auto FindInstances(std::string_view text) const
    -> std::vector<SlotRuntimeKey>;
  [[nodiscard]] auto NoInstance(std::string_view text) const
    -> commands::CommandResult;
  auto RunText(const std::string& text) -> commands::CommandResult;
  auto RestartInstances(std::string_view text) -> commands::CommandResult;
  //! Whether the slot is there, and not switched off.
  [[nodiscard]] auto IsEnabled(const SlotRuntimeKey& key) const -> bool;
  //! Ends the measuring of so many frames, and tells what each script took.
  [[nodiscard]] auto ListInstances(int64_t frames) -> commands::CommandResult;
  [[nodiscard]] auto InstanceText(const SlotRuntimeState& state) -> std::string;
  [[nodiscard]] auto EventsText(std::string_view name) const -> std::string;
  [[nodiscard]] auto TellMemory(bool collect) const -> commands::CommandResult;
  //! Ends the profiling of so many frames, and tells where the time went.
  [[nodiscard]] auto TellProfile(int64_t frames) -> commands::CommandResult;

  auto InitializeSandbox() -> ScriptExecutionResult;
  //! Creates the Lua state, registers the binding packs and builds the
  //! sandbox; false on failure.
  auto CreateRuntime() -> bool;
  //! Ends every instance, then closes the Lua state and forgets all
  //! per-state data and the observed scene.
  auto DestroyRuntime() noexcept -> void;
  auto InvokePhaseHook(std::string_view hook_name,
    observer_ptr<engine::FrameContext> context) -> ScriptExecutionResult;
  auto RunInstances(
    observer_ptr<engine::FrameContext> context, InstanceHook hook) -> void;
  auto PrepareInstance(
    const SlotRuntimeKey& key, observer_ptr<engine::FrameContext> context)
    -> observer_ptr<SlotRuntimeState>;
  //! Loads the slot's chunk and creates `self`; returns why it failed.
  auto CreateInstance(const SlotRuntimeKey& key, SlotRuntimeState& state,
    scene::SceneNode& node, const scene::ScriptingComponent::Slot& slot)
    -> std::optional<ScriptDiagnostic>;
  //! Calls an optional hook; returns the diagnostic of an error it raised.
  auto CallInstanceHook(SlotRuntimeState& state, std::string_view hook_name,
    std::optional<float> dt_seconds) -> std::optional<ScriptDiagnostic>;
  //! The diagnostic of the error on the top of the Lua stack.
  auto RuntimeDiagnostic(const SlotRuntimeState& state,
    std::string_view hook_name) const -> ScriptDiagnostic;
  [[nodiscard]] auto DiagnosticOf(const SlotRuntimeState& state,
    std::string_view hook_name, std::string_view error,
    std::span<const detail::ScriptFrame> frames) const -> ScriptDiagnostic;
  auto FaultInstance(SlotRuntimeState& state,
    observer_ptr<engine::FrameContext> context, std::string_view hook_name,
    ScriptDiagnostic diagnostic) -> void;
  //! Writes a diagnostic to the log, and tells the handlers.
  auto Announce(const ScriptDiagnostic& diagnostic) -> void;
  auto PublishDiagnostic(const SlotRuntimeState& state,
    std::string_view hook_name, ScriptDiagnostic diagnostic,
    observer_ptr<engine::FrameContext> context) -> void;
  auto EndInstance(SlotRuntimeState& state) -> void;
  [[nodiscard]] auto IsCurrentSlotRuntime(
    const SlotRuntimeKey& key, const SlotRuntimeState& state) const -> bool;
  auto EnsureSceneObservation(observer_ptr<engine::FrameContext> context)
    -> void;
  auto ActivateSlot(const SlotRuntimeKey& key,
    const scene::ScriptingComponent::Slot& slot) -> void;
  auto DeactivateSlot(const SlotRuntimeKey& key) -> void;
  auto UpdateSlot(const SlotRuntimeKey& key,
    const scene::ScriptingComponent::Slot& slot) -> void;
  auto SortActiveSlots() -> void;
  auto EndAllInstances() -> void;
  //! Calls the functions of the loads that have finished.
  auto DeliverLoads(observer_ptr<engine::FrameContext> context) -> void;
  auto CallLoadFunction(const SlotRuntimeState& state,
    const ScriptLoadCallback& load) -> std::optional<ScriptDiagnostic>;
  //! The instance with this event owner, or null. It may have failed.
  [[nodiscard]] auto InstanceOf(uint64_t event_owner_id)
    -> observer_ptr<SlotRuntimeState>;
  //! The running instance with this event owner, or null.
  [[nodiscard]] auto FindInstance(uint64_t event_owner_id)
    -> observer_ptr<SlotRuntimeState>;
  auto RegisterDefaultBindingPacks() -> bool;
  auto ReportHookError(observer_ptr<engine::FrameContext> context,
    std::string_view hook_name, const ScriptExecutionResult& result) const
    -> void;
  //! Calls the listeners that wait for a phase, and reports those that fail.
  auto DispatchEvents(
    observer_ptr<engine::FrameContext> context, std::string_view phase) -> void;
  auto ReportListenerFailure(observer_ptr<engine::FrameContext> context,
    const bindings::EventListenerFailure& failure) -> void;

  lua_State* lua_state_ { nullptr };
  int runtime_env_ref_ { -1 };
  int global_env_ref_ { -1 };
  engine::ModulePriority priority_;
  observer_ptr<IAsyncEngine> engine_;
  bool attached_ { false };
  bool input_bridge_logs_enabled_ { false };
  int input_bridge_log_verbosity_ { 2 };
  std::vector<bindings::contracts::ScriptBindingPackPtr> binding_packs_;
  input::InputScriptEventBridge input_event_bridge_ {};
  input::StepEdges step_edges_;
  Dice dice_;
  std::unique_ptr<ScriptSourceReload> source_reload_;
  InstanceMap slot_runtimes_;
  //! Active slots in instance order once sorted: execution order, then the
  //! older node, then slot position.
  std::vector<ActiveScriptSlot> active_frame_slots_;
  std::unordered_map<SlotRuntimeKey, size_t, SlotRuntimeKeyHash>
    active_slot_indices_;
  bool active_slots_sorted_ { true };
  std::weak_ptr<scene::Scene> observed_scene_;
  //! Script frames of the last error raised in an instance.
  std::vector<detail::ScriptFrame> error_frames_;
  std::shared_ptr<const SourceProvider> diagnostic_sources_;
  std::vector<std::pair<ScriptDiagnosticHandlerId, ScriptDiagnosticHandler>>
    diagnostic_handlers_;
  uint64_t next_diagnostic_handler_id_ { 1 };

  ScriptLoadQueue load_queue_;

  //! The names that `WarnIfUnknown` has looked for in the present scene.
  std::set<std::pair<DeclaredName, std::string>, std::less<>> known_names_;

  std::unique_ptr<ScriptCallMonitor> monitor_;
  std::unique_ptr<ApiCallWatcher> api_calls_;
  //! What the console has defined. The globals of the scripts are behind it.
  int console_env_ref_ { -1 };
  //! Who has the listeners that the console makes. Without one of its own, a
  //! mistake in such a listener would count as a failure of this module.
  uint64_t console_owner_id_ { 0 };
  std::vector<PendingCommandPtr> gameplay_commands_;
  PendingCommandPtr measurement_;
};

} // namespace oxygen::scripting
