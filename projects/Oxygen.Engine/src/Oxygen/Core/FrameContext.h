//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

//------------------------------------------------------------------------------
// Encapsulated frame context for the AsyncEngine example with strict access
// control and phase-dependent mutation restrictions. This implementation
// enforces the AsyncEngine execution model through capability tokens and
// compile-time access restrictions.
//
// ROLES & CAPABILITIES:
//
// - EngineTag methods are engine-only and may assume main-thread execution in
//   non-parallel phases.
// - Typed data is keyed by strong TypeId (T::ClassTypeId()); no RTTI.
//
// CONCURRENCY & PHASES:
//
// - ParallelTasks never access FrameContext; they operate on a passed
//   UnifiedSnapshot only.
// - PublishSnapshots runs on the main thread and is not concurrent.
// - Phase checks gate all mutators. PhaseCanMutateGameState governs module data
//   staging; staging is also allowed during kSnapshot.
// - Shape changes to surfaces_/views_/staged_module_data_ occur on the main
//   thread; readers may take shared locks for clarity.
// - presentable_flags_: elements updated atomically; container shape updated
//   only on the main thread by the engine coordinator.
//
// SNAPSHOT CONTRACT:
// - Parallel Tasks only consume the UnifiedSnapshot passed to them by the
//   engine. They do not see the FrameContext and cannot read from it or write
//   to it. This is a base contract for the safety of the engine's snapshot
//   publishing.
// - UnifiedSnapshot is double-buffered; engine updates visible index and
//   snapshot_version_ at publish time.
// - snapshot_version_ is monotonic and intended for tracing/validation.
// - Input snapshot pointer is published via atomic shared_ptr (release-store /
//   acquire-load).
//------------------------------------------------------------------------------

#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <concepts>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <shared_mutex>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <variant>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/Named.h>
#include <Oxygen/Composition/TypeErased.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Core/EngineTag.h>
#include <Oxygen/Core/Phase.h>
#include <Oxygen/Core/Tick.h>
#include <Oxygen/Core/Time/Types.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Core/Types/Frame.h>
#include <Oxygen/Core/Types/MainPicture.h>
#include <Oxygen/Core/Types/Scissors.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Core/Types/ViewPort.h>
#include <Oxygen/Core/api_export.h>

namespace oxygen::scene {
class Scene;
}

namespace oxygen {
class Graphics;
struct EngineConfig;
namespace graphics {
  class Surface;
  class Framebuffer;
} // namespace graphics
} // namespace oxygen

// Forward declaration for ThreadPool from the OxCo module
namespace oxygen::co {
class ThreadPool;
}

namespace oxygen::engine {

struct AssetRegistry;
struct ShaderCompilationDb;

struct ResourceIntegrationData; // FIXME: placeholder for future
struct FrameProfiler; // FIXME: placeholder for future

//=== Timing data ===---------------------------------------------------------//

//! Module-accessible timing data.
struct ModuleTimingData {
  //! Variable timestep delta time, affected by time scaling and pause state
  /*!
   Time elapsed since the last frame for variable timestep systems like
   rendering, UI, and effects. This value is scaled by time_scale and becomes
   zero when the game is paused. What the fixed steps lose in a very long
   frame is left out here too, so both advance by the same time.
  */
  time::CanonicalDuration game_delta_time { std::chrono::nanoseconds(0) };

  //! Physical (wall-clock) time elapsed since the last frame
  /*!
   Real time from the physical clock, unaffected by time scaling and pause.
   For player-facing durations that must keep running in pause menus and must
   not stretch in slow motion, such as input hold and tap windows.
  */
  time::CanonicalDuration physical_delta_time { std::chrono::nanoseconds(0) };

  //! Fixed timestep delta time for deterministic simulation systems
  /*!
   Constant time step used for physics, networking, and other systems requiring
   deterministic behavior. Typically, 16.67ms (60Hz). This value is never
   affected by time scaling or pause state.
  */
  time::CanonicalDuration fixed_delta_time { std::chrono::nanoseconds(
    16'666'667) };

  //! Current time scaling factor applied to game_delta_time
  /*!
   Multiplier for game time progression. Values > 1.0 speed up time,
   values < 1.0 slow down time, and 0.0 effectively pauses game time.
   Does not affect fixed_delta_time.
  */
  float time_scale { 1.0F };

  //! Whether game time progression is currently paused
  /*!
   When true, game_delta_time is zero regardless of actual frame time, and no
   fixed step runs.
  */
  bool is_paused { false };

  //! Interpolation factor for smooth rendering between fixed timestep updates
  /*!
   Value in range [0,1] indicating how far between the last and next fixed
   timestep update the current frame represents. Used for smooth visual
   interpolation of physics objects and other fixed-timestep data.
  */
  float interpolation_alpha { 0.0F };

  //! Current measured frame rate for adaptive quality control
  /*!
   Smoothed frame rate measurement used by systems for adaptive quality
   decisions. Systems can reduce visual fidelity when FPS drops below
   target thresholds.
  */
  float current_fps { 0.0F };

  //! Number of fixed timestep updates of this frame
  /*!
   How many fixed timestep iterations the current frame has. It is known, and
   stays the same, from the first iteration on. Values > 1 mean that the frame
   took longer than a step. A module can spread work over the iterations with
   it.
  */
  uint32_t fixed_steps_this_frame { 0 };
};

//=== Error Reporting System ===----------------------------------------------//

//! Whether a failure affects the module itself or content it was processing.
enum class FrameErrorKind : uint8_t {
  kModuleFailure,
  kContentFailure,
};

//! Frame error information for module and content error reporting.
/*!
 Error information containing source module identity, failure kind and a
 human-readable message. Module failures participate in module removal policy;
 content failures remain available for diagnostics without removing the module.
 ### Usage Examples

 ```cpp
 // Report error from typed module
 context.ReportError<MyModule>("Failed to initialize graphics");

 // Clear errors from specific module type
 context.ClearErrorsFromSource<MyModule>();
 ```
 @see FrameContext::ReportError, FrameContext::HasErrors
*/
struct FrameError {
  TypeId source_type_id { kInvalidTypeId }; //!< Source module type identifier
  std::string message; //!< Human-readable error message
  //!< Optional unique identifier for error source
  std::optional<std::string> source_key;
  //! Content failures remain diagnostic; they do not unload their owner module.
  FrameErrorKind kind { FrameErrorKind::kModuleFailure };
};

struct ViewMetadata {
  std::string name;
  std::string purpose; // e.g. "primary", "shadow", "reflection"
  bool is_scene_view { false };
  bool with_atmosphere { false };
  bool with_height_fog { false };
  bool with_local_fog { false };
  ViewId exposure_view_id { kInvalidViewId };
};

// Complete context for a view, including its render output target.
struct ViewContext {
  ViewId id {}; // Unique identifier assigned by FrameContext::AddView
  View view;
  ViewMetadata metadata;

  // Per-view render target framebuffer used while executing render passes.
  observer_ptr<graphics::Framebuffer> render_target;

  // Per-view compositing source framebuffer sampled during composition.
  observer_ptr<graphics::Framebuffer> composite_source;
};

//=== ModuleData Facade Architecture ===--------------------------------------//

//! What a module can leave in the data of a frame. One can stage it and look at
//! it as constant too.
template <typename T>
concept ModulePayload = IsTyped<std::remove_const_t<T>>;

/*!
 Type-safe module data storage with mutation policy facade pattern.

 Provides strict access control and type safety for module-specific data
 contributions to the frame context. Uses template policies to control
 mutability and enforce proper phase-based access patterns.

 ### Invariants

 - Keys are `TypeId` values obtained from `T::ClassTypeId()`.
 - If `Has<T>()` is true, the stored pointer is non-null and points to a
   value of exactly `std::decay_t<T>`.
 - `Keys()` returns the exact set of staged type ids; order is unspecified.

 ### Usage Examples

 ```cpp
 // Stage typed data into FrameContext (see StageModuleData)
 context.StageModuleData<MyType>(MyType{});

 // Read during allowed phases
 auto view = context.GetStagingModuleData().Get<MyType>();
 if (view) {
   // Access via reference_wrapper
   auto& value = view->get();
   // ...
 }
 ```

 @see FrameContext::StageModuleData, ModuleDataImmutable, ModuleDataMutable
*/
template <typename MutationPolicy> class ModuleData {
public:
  //! Default constructor
  ModuleData() = default;

  OXYGEN_MAKE_NON_COPYABLE(ModuleData)
  OXYGEN_MAKE_NON_MOVABLE(ModuleData)

  ~ModuleData() = default;

  //! Move constructor from mutable to immutable (one-way conversion)
  template <typename OtherPolicy>
    requires(!MutationPolicy::is_mutable && OtherPolicy::is_mutable)
  explicit ModuleData(ModuleData<OtherPolicy>&& other) noexcept
    : data_(std::move(other.data_))
  {
    (void)std::move(other);
  }

  //! Check if data of type T exists
  template <ModulePayload T> [[nodiscard]] auto Has() const noexcept -> bool
  {
    return data_.contains(T::ClassTypeId());
  }

  //! Get list of all type IDs that have staged data
  [[nodiscard]] auto Keys() const noexcept -> std::vector<TypeId>
  {
    std::vector<TypeId> keys;
    keys.reserve(data_.size());
    for (const auto& type_id : data_ | std::views::keys) {
      keys.push_back(type_id);
    }
    return keys;
  }

  //! Get typed data with mutation policy enforcement
  template <ModulePayload T>
  [[nodiscard]] auto Get() const noexcept
    -> MutationPolicy::template ViewType<T>
  {
    const auto iter = data_.find(T::ClassTypeId());
    if (iter == data_.end()) {
      return MutationPolicy::template GetDefault<T>();
    }

    // The store keeps the value alive, and the view only refers to it.
    const auto value = As<std::remove_const_t<T>>(iter->second);

    // Single call: policy decides mutability (const or non-const view) based on
    // MutationPolicy. Passing a non-const reference allows ImmutablePolicy to
    // bind to const&, and MutablePolicy to return a mutable reference wrapper.
    return MutationPolicy::template CreateView<T>(*value);
  }

private:
  template <typename OtherPolicy> friend class ModuleData;
  friend class FrameContext;

  // Each value is under the number of its own type.
  std::unordered_map<TypeId, TypeErased> data_;
};

//! Mutation policies for data access control
struct MutablePolicy {
  template <typename T>
  using ViewType = std::optional<std::reference_wrapper<T>>;

  template <typename T>
  static auto CreateView(T& data) noexcept
    -> std::optional<std::reference_wrapper<T>>
  {
    return std::ref(data);
  }

  template <typename T>
  static auto GetDefault() noexcept -> std::optional<std::reference_wrapper<T>>
  {
    return std::nullopt;
  }

  static constexpr bool is_mutable = true;
};

struct ImmutablePolicy {
  template <typename T>
  using ViewType = std::optional<std::reference_wrapper<const T>>;

  template <typename T>
  static auto CreateView(const T& data) noexcept
    -> std::optional<std::reference_wrapper<const T>>
  {
    return std::cref(data);
  }

  template <typename T>
  static auto GetDefault() noexcept
    -> std::optional<std::reference_wrapper<const T>>
  {
    return std::nullopt;
  }

  static constexpr bool is_mutable = false;
};

//! Type aliases for module data
using ModuleDataMutable = ModuleData<MutablePolicy>;
using ModuleDataImmutable = ModuleData<ImmutablePolicy>;

//=== FrameSnapshot ==========================================================//

//! Per-frame snapshot passed to parallel tasks. Contains engine-level
//! coordination data and efficient read-only views into heavy data structures
//! organized for parallel task consumption. Additional data can be contributed
//! to ModuleData specifically for snapshot, but **only** during PhaseSnapshot.
struct FrameSnapshot {
  // Basic frame identification and timing
  frame::SequenceNumber frame_index { 0 };
  uint64_t epoch { 0 };
  std::chrono::steady_clock::time_point frame_start_time;
  std::chrono::microseconds frame_budget { 16667 }; // ~60 FPS default

  // Module-accessible timing data for parallel tasks
  ModuleTimingData timing;

  // Engine coordination context for adaptive scheduling
  struct BudgetContext {
    std::chrono::microseconds cpu_budget { 16000 };
    std::chrono::microseconds gpu_budget { 16000 };
    bool is_over_budget { false };
    bool should_degrade_quality { false };
  } budget;

  // Module coordination hints for quality vs performance tradeoffs
  struct ExecutionHints {
    bool skip_expensive_tasks { false };
    bool prefer_quality_over_speed { false };
    uint32_t max_parallel_tasks { 0 }; // 0 = use default
    uint32_t lod_bias { 0 }; // LOD adjustment hint
  } hints;

  // Task group coordination (for structured concurrency)
  struct TaskGroupInfo {
    uint32_t expected_task_count { 0 };
    std::chrono::microseconds timeout { 10000 }; // 10ms default timeout
    bool cancellation_requested { false };
  } task_group;

  // Version/generation tracking for async pipeline validation
  struct ValidationContext {
    uint64_t snapshot_version { 0 };
    uint64_t resource_generation { 0 };
    bool allow_stale_resources { false };
  } validation;
};

//------------------------------------------------------------------------------
// Template-based common data structures to eliminate duplication between
// GameState and GameStateSnapshot
//------------------------------------------------------------------------------

// Common game data structure template with SAME mutation policies as ModuleData
template <typename MutationPolicy> struct GameData {
  // TODO: figure out what common game data we have
  // FUTURE (authoritative, cross-module data captured in the snapshot):
  // - World/environment state (sky/atmosphere, exposure, weather, time-of-day)
  // - Physics/global settings (e.g., gravity, solver params, debug toggles)
  // - Animation pose state (final sampled/retargeted poses per entity)
  // - Terrain/heightfields and water state (streaming tiles, LOD, materials)

  // Default constructor
  GameData() = default;

  OXYGEN_MAKE_NON_COPYABLE(GameData)
  OXYGEN_MAKE_NON_MOVABLE(GameData)

  ~GameData() = default;

  // Move constructor from mutable to immutable (one-way conversion)
  template <typename OtherPolicy>
    requires(!MutationPolicy::is_mutable && OtherPolicy::is_mutable)
  explicit GameData(GameData<OtherPolicy>&& other) noexcept
  {
    // TODO: When we have actual data members, convert them here For now, no
    // conversion needed since struct is empty
    (void)std::move(other);
  }
};

// Type aliases - SAME pattern as ModuleData
using GameDataMutable = GameData<MutablePolicy>;
using GameDataImmutable = GameData<ImmutablePolicy>;

// Opaque input snapshot pointer (type-erased). Published once per frame
// by the engine coordinator during PhaseId::kInput.
// Thread-safety: stored/retrieved via atomic shared_ptr with
// release-store/acquire-load semantics.
using InputBlobPtr = std::shared_ptr<const void>;

//! Read-only immutable snapshot of authoritative game state.
/*!
 Contains heavy application data that forms the DATA STORAGE LAYER. Owns actual
 game data containers and provides thread-safe access via shared_ptr. Used by
 modules needing access to heavy game/scene data.

 ### Architecture Notes

 This is the authoritative snapshot of all game state at a specific frame.
 GameStateSnapshot owns the data, while FrameSnapshot provides efficient views
 into this data for parallel task consumption.

 @see FrameSnapshot, FrameContext::GetGameStateSnapshot
*/
struct GameStateSnapshot {
  std::vector<ViewContext> views;
  InputBlobPtr input; // input snapshot at capture time (type-erased)

  // Cross-module game data using immutable policy
  GameDataImmutable gameData;

  // Typed opaque handle for optional per-frame user/context data.
  struct UserContextHandle {
    std::shared_ptr<const void> ptr;
  };
  UserContextHandle userContext; // optional, read-only opaque data
  // per-frame surfaces (frozen at FrameStart)
  std::vector<observer_ptr<graphics::Surface>> surfaces;
  // per-surface presentable flags (1:1 with surfaces)
  std::vector<uint8_t> presentable_flags;

  // Monotonic version assigned at PublishSnapshots() time. Useful for
  // debugging, tracing and ensuring workers observe increasing versions.
  uint64_t version = 0;

  // Additional items include: scripting or UI interactions
};

// Atomic snapshot publication using private unified structure RATIONALE: Keep
// GameStateSnapshot and FrameSnapshot separate for clean APIs but publish them
// together atomically for consistent lock-free access
struct UnifiedSnapshot {
  GameStateSnapshot gameSnapshot; // Value type for proper immutability
  FrameSnapshot frameSnapshot;
  ModuleDataImmutable moduleData;
};

class FrameContext final {
public:
  //! Immutable: read-only for app lifetime.
  struct Immutable {
    const EngineConfig* config = nullptr;
    const AssetRegistry* assets = nullptr;
    const ShaderCompilationDb* shaderDatabase = nullptr;
  };

  //! Default constructor initializing empty snapshot buffers.
  OXGN_CORE_API FrameContext();

  //! Construct with immutable dependencies that live for application lifetime.
  OXGN_CORE_API explicit FrameContext(const Immutable& imm);

  OXYGEN_MAKE_NON_COPYABLE(FrameContext)
  OXYGEN_MAKE_NON_MOVABLE(FrameContext)

  ~FrameContext() = default;

  // Per-frame metadata (access via getters). Use engine-only Advance* to move
  // these values forward monotonically.

  //! Get the current frame index (monotonic counter).
  auto GetFrameSequenceNumber() const noexcept { return frame_index_; }

  //! Get the current frame slot (for multi-buffered resources).
  auto GetFrameSlot() const noexcept { return frame_slot_; }

  //! Get the current epoch value (for resource lifecycle management).
  auto GetEpoch() const noexcept { return engine_state_.epoch; }

  auto SetFrameSequenceNumber(
    frame::SequenceNumber frameNumber, EngineTag /*unused*/) noexcept -> void
  {
    frame_index_ = frameNumber;
  }

  //! Engine-only: Set the current frame slot. Requires EngineTag capability.
  auto SetFrameSlot(frame::Slot slot, EngineTag /*unused*/) noexcept -> void
  {
    frame_slot_ = slot;
  }

  //! Engine-only: Advance epoch by one. Requires EngineTag capability.
  auto AdvanceEpoch(EngineTag /*unused*/) noexcept -> void
  {
    ++engine_state_.epoch;
  }

  // Convenience getters for individual immutable members
  //! Get the engine configuration pointer.
  auto GetEngineConfig() const noexcept { return immutable_.config; }

  //! Get the asset registry pointer.
  auto GetAssetRegistry() const noexcept { return immutable_.assets; }

  //! Get the shader compilation database pointer.
  auto GetShaderCompilationDb() const noexcept
  {
    return immutable_.shaderDatabase;
  }

  //! Engine-only: Set graphics backend reference. Requires EngineTag
  //! capability.
  auto SetGraphicsBackend(
    std::weak_ptr<Graphics> graphics, EngineTag /*unused*/) noexcept -> void
  {
    engine_state_.graphics = std::move(graphics);
  }

  //! Thread-safe fence value access (atomic read).
  auto GetFrameFenceValue() const noexcept
  {
    return engine_state_.frame_fence_value.load(std::memory_order_acquire);
  }

  //! Engine-only: Update fence value after GPU submission.
  auto SetFrameFenceValue(uint64_t value, EngineTag /*unused*/) noexcept -> void
  {
    engine_state_.frame_fence_value.store(value, std::memory_order_release);
  }

  // Engine-only resource integration data management RATIONALE: AsyncUploads
  // lifecycle is tied to engine GPU scheduling
  auto SetAsyncUploads(observer_ptr<ResourceIntegrationData> uploads,
    EngineTag /*unused*/) noexcept -> void
  {
    engine_state_.async_uploads = uploads;
  }

  auto GetAsyncUploads() const noexcept { return engine_state_.async_uploads; }

  // Engine-only profiler management
  auto SetProfiler(
    observer_ptr<FrameProfiler> profiler, EngineTag /*unused*/) noexcept -> void
  {
    engine_state_.profiler = profiler;
  }

  auto GetProfiler() const noexcept { return engine_state_.profiler; }

  // Scene pointer (engine-managed). Provided for modules like TransformsModule
  // and ScenePrep. Lifetime is owned by the engine; FrameContext observes it.
  // Scene is module-managed (not EngineState); no EngineTag required.
  OXGN_CORE_API auto SetScene(observer_ptr<scene::Scene> s) noexcept -> void;

  [[nodiscard]] auto GetScene() const noexcept -> observer_ptr<scene::Scene>
  {
    return scene_;
  }

  // Engine-only thread pool management RATIONALE: Thread pool lifecycle is
  // engine-managed to ensure proper shutdown sequencing and worker thread
  // coordination
  auto SetThreadPool(co::ThreadPool* pool, EngineTag /*unused*/) noexcept
    -> void
  {
    engine_state_.thread_pool = observer_ptr { pool };
  }

  auto GetThreadPool() const noexcept { return engine_state_.thread_pool; }

  // Render graph builder is no longer exposed via FrameContext.
  // PublishSnapshots now returns a reference to the freshly populated
  // UnifiedSnapshot (engine-only). Consumers should not access snapshots via
  // global getters; the engine passes the snapshot reference to parallel tasks
  // directly.
  OXGN_CORE_API auto PublishSnapshots(EngineTag /*unused*/) noexcept
    -> UnifiedSnapshot&;

  //! Stage typed module data for inclusion in next snapshot
  /*!
   Stage a typed value for the upcoming snapshot using the project's
   `TypeId` system. The value is stored under `T::ClassTypeId()` with exact
   type `std::decay_t<T>`; no RTTI is used.

   @tparam T Typed payload; must satisfy `ModulePayload` and be movable.
   @param data The value to move into the staging store.
   @return void

   ### Behavior

   - Allowed phases: any phase that can mutate GameState, and
     `PhaseId::kSnapshot`.
   - Misuse: aborts the process via `CHECK_F` when called in a disallowed
     phase.
   - Duplicate key: throws `std::invalid_argument` if the `TypeId` is already
     staged for this frame.

   @see GetStagingModuleData, StageModuleDataErased
  */
  template <ModulePayload T>
    requires std::movable<std::decay_t<T>>
  // The value is moved into the store, so it is taken by value. Only a `const
  // T` is copied, and the check judges all types by it.
  // NOLINTNEXTLINE(performance-unnecessary-value-param)
  auto StageModuleData(T data) -> void
  {
    using StoredT = std::decay_t<T>;
    // Allocate concrete object and delegate to type-erased helper implemented
    // in the .cpp to hide synchronization, phase checks, and duplicate logic.
    StageModuleDataErased(std::make_shared<StoredT>(std::move(data)));
  }

  //! Get mutable facade for staging module data during mutation phases. The
  //! ModuleDataMutable only has non-mutating APIs, and can still be mutated
  //! only through `StageModuleData`.
  OXGN_CORE_API auto GetStagingModuleData() noexcept -> ModuleDataMutable&;

  OXGN_CORE_API auto SetInputSnapshot(
    InputBlobPtr inp, EngineTag /*unused*/) noexcept -> void;

  //! The input of the present tick while one runs, and otherwise that of the
  //! frame.
  /*!
   A frame can have no tick, or several. So a tick has a snapshot of its own, in
   which each press is seen by one tick, whenever that comes.
  */
  auto GetInputSnapshot() const noexcept -> InputBlobPtr
  {
    return IsInTick() ? tick_input_snapshot_
                      : atomic_input_snapshot_.load(std::memory_order_acquire);
  }

  //! Says what the present tick gets as its input. Whoever has something else
  //! for it than the devices of this machine says so after the input system.
  //! Phase: `kFixedSimulation`.
  OXGN_CORE_API auto SetTickInputSnapshot(InputBlobPtr snapshot) noexcept
    -> void;

  //! Says that the rules of the game have looked at an input action. Outside a
  //! tick, it does nothing: a camera is not a rule.
  OXGN_CORE_API auto NoteActionOfRules(const data::AssetKey& action) -> void;

  //! All actions that the rules have looked at since the program began, in the
  //! order in which they did so first.
  [[nodiscard]] auto GetActionsOfRules() const noexcept
    -> const std::vector<data::AssetKey>&
  {
    return actions_of_rules_;
  }

  auto GetViews() const noexcept
  {
    return std::ranges::views::transform(
      views_, [](const auto& pair) -> auto { return std::cref(pair.second); });
  }

  // Register a new view and allocate a stable ViewId
  // Returns the ViewId that should be used for subsequent updates/removal
  // Phase: Must be called before kSnapshot
  OXGN_CORE_API auto RegisterView(ViewContext view) noexcept -> ViewId;

  // Update an existing view's data
  // Phase: Must be called before kSnapshot
  OXGN_CORE_API auto UpdateView(ViewId id, ViewContext view) noexcept -> void;

  // Remove a view from the frame context
  // Phase: Must be called before kSnapshot
  OXGN_CORE_API auto RemoveView(ViewId id) noexcept -> void;

  // Set the render target framebuffer for a view (Renderer/pipeline only)
  OXGN_CORE_API auto SetViewRenderTarget(ViewId id,
    observer_ptr<graphics::Framebuffer> render_target) noexcept -> void;

  // Get the full context for a view
  OXGN_CORE_API auto GetViewContext(ViewId id) const -> const ViewContext&;

  //! Says where the picture of the main view is in its window, in pixels, or
  //! that there is none. It stays from frame to frame, so in gameplay it is
  //! that of the last picture. Phase: must be called before kSnapshot.
  OXGN_CORE_API auto SetMainPicture(std::optional<MainPicture> picture) noexcept
    -> void;

  [[nodiscard]] auto GetMainPicture() const noexcept
    -> const std::optional<MainPicture>&
  {
    return main_picture_;
  }

  // Clear all views with phase validation (Engine only)
  OXGN_CORE_API auto ClearViews(EngineTag /*unused*/) noexcept -> void;

  OXGN_CORE_API auto SetCurrentPhase(
    core::PhaseId p, EngineTag /*unused*/) noexcept -> void;

  auto GetCurrentPhase() const noexcept { return engine_state_.current_phase; }

  //! Whether the rules run, or what follows from them in the same tick.
  [[nodiscard]] auto IsInTick() const noexcept -> bool
  {
    const auto phase = engine_state_.current_phase;
    return phase == core::PhaseId::kFixedSimulation
      || phase == core::PhaseId::kFixedSceneMutation
      || phase == core::PhaseId::kPhysicsStep;
  }

  // Public lightweight timing and surface lists used by subsystems
  struct FrameTiming {
    std::chrono::microseconds frame_duration { 0 };
    std::chrono::microseconds pacing_duration { 0 };
    EnumIndexedArray<core::PhaseId, std::chrono::microseconds> stage_timings {};
  };

  // Minimal budget stats used by PhaseBudgetAdapt
  struct BudgetStats {
    std::chrono::microseconds cpu_budget { 0 };
    std::chrono::microseconds gpu_budget { 0 };
    // other adaptive counters may be added as needed
  };

  // Combined metrics for performance tracking and adaptive scheduling
  struct Metrics {
    FrameTiming timing;
    BudgetStats budget;
  };

  // Engine-only: timing is managed by the engine coordinator. Require an
  // EngineTag to make accidental external mutation harder. RATIONALE: Frame
  // timing affects adaptive scheduling and budget decisions that must be
  // coordinated by the engine to maintain frame rate targets
  OXGN_CORE_API auto SetFrameTiming(
    const FrameTiming& t, EngineTag /*unused*/) noexcept -> void;

  auto GetFrameTiming() const noexcept { return metrics_.timing; }

  // Engine-only: set/get the recorded frame start time (used for snapshot
  // coordination). Setter requires EngineTag to prevent accidental updates from
  // modules.
  OXGN_CORE_API auto SetFrameStartTime(std::chrono::steady_clock::time_point t,
    EngineTag /*unused*/) noexcept -> void;

  auto GetFrameStartTime() const noexcept { return frame_start_time_; }

  //=== Professional Timing System Access ===-------------------------------//

  // Engine-only: set module timing data for current frame
  OXGN_CORE_API auto SetModuleTimingData(
    const ModuleTimingData& timing, EngineTag /*unused*/) noexcept -> void;

  // Engine-only: a tick begins.
  auto SetTick(const Tick& tick, EngineTag /*unused*/) noexcept -> void
  {
    tick_ = tick;
  }

  //! The tick that runs, or the last one that ran.
  [[nodiscard]] auto GetTick() const noexcept -> const Tick& { return tick_; }

  // Module access to timing data - clean, focused API
  OXGN_CORE_NDAPI auto GetModuleTimingData() const noexcept
    -> const ModuleTimingData&;
  OXGN_CORE_NDAPI auto GetGameDeltaTime() const noexcept
    -> time::CanonicalDuration;
  OXGN_CORE_NDAPI auto GetFixedDeltaTime() const noexcept
    -> time::CanonicalDuration;
  OXGN_CORE_NDAPI auto GetInterpolationAlpha() const noexcept -> float;
  OXGN_CORE_NDAPI auto GetTimeScale() const noexcept -> float;
  OXGN_CORE_NDAPI auto IsGamePaused() const noexcept -> bool;
  OXGN_CORE_NDAPI auto GetCurrentFPS() const noexcept -> float;

  // Engine-only budget statistics for adaptive scheduling RATIONALE: Budget
  // management is part of engine performance control and should not be modified
  // by application modules directly
  OXGN_CORE_API auto SetBudgetStats(
    const BudgetStats& stats, EngineTag /*unused*/) noexcept -> void;

  auto GetBudgetStats() const noexcept { return metrics_.budget; }

  // Combined metrics access for unified performance monitoring RATIONALE:
  // Provides consolidated access to all performance-related data for monitoring
  // and adaptive scheduling decisions
  OXGN_CORE_API auto SetMetrics(
    const Metrics& metrics, EngineTag /*unused*/) noexcept -> void;

  auto GetMetrics() const noexcept { return metrics_; }

  // Return a thread-safe copy of the surface list. Coordinator callers may
  // prefer to call AddSurface/RemoveSurfaceAt/ClearSurfaces instead of mutating
  // the vector directly. RATIONALE: Surface list access is always safe via
  // copy, but direct modification requires phase validation to ensure snapshot
  // consistency.
  auto GetSurfaces() const noexcept
    -> std::vector<observer_ptr<graphics::Surface>>
  {
    std::shared_lock lock(surfaces_mutex_);
    return surfaces_;
  }

  // Coordinator-safe surface mutation APIs. These acquire the snapshot lock and
  // update the list; game modules should use these during ordered phases
  // (FrameStart / SceneMutation) only. PHASE RESTRICTION: Surface modifications
  // are only allowed during early setup phases when the frame structure is
  // being established. Surface lifetime must be guaranteed for the frame cycle.
  // Remove the surface if it is no longer valid.
  OXGN_CORE_API auto AddSurface(observer_ptr<graphics::Surface> s) noexcept
    -> void;

  // TODO: think if we want to allow removing surfaces directly using the
  // original pointer, or if we want to manage surface changesets and only allow
  // removal by index.
  OXGN_CORE_API auto RemoveSurfaceAt(size_t index) noexcept -> bool;

  OXGN_CORE_API auto ClearSurfaces(EngineTag /*unused*/) noexcept -> void;

  OXGN_CORE_API auto SetSurfacePresentable(
    size_t index, bool presentable) noexcept -> void;

  OXGN_CORE_API auto IsSurfacePresentable(size_t index) const noexcept -> bool;

  auto GetPresentableFlags() const noexcept -> std::vector<uint8_t>
  {
    return presentable_flags_;
  }

  OXGN_CORE_API auto GetPresentableSurfaces() const noexcept
    -> std::vector<observer_ptr<graphics::Surface>>;

  OXGN_CORE_API auto ClearPresentableFlags(EngineTag /*unused*/) noexcept
    -> void;

  // Acquire a shared_ptr to the graphics backend if still available.
  // Coordinator or recording code should call this and check for null.
  // RATIONALE: Graphics backend may be swapped at runtime, so we use weak_ptr
  // to avoid extending lifetime and provide safe access via lock()
  auto AcquireGraphics() const noexcept
  {
    return engine_state_.graphics.lock();
  }

  //=== Error Reporting Interface ===-----------------------------------------//

  //! Report an error from a typed module source.
  /*!
   Reports an error with compile-time type safety. The source module type is
   automatically determined from the template parameter.

   @tparam SourceType Module type reporting the error (must satisfy IsTyped)
   @param message Human-readable error description
   @param source_key Optional unique identifier for the error source
   @note Thread-safe for concurrent access
   @see HasErrors, GetErrors, ClearErrorsFromSource
  */
  template <IsTyped SourceType>
  auto ReportError(const std::string& message,
    const std::optional<std::string>& source_key = std::nullopt) noexcept
    -> void
  {
    std::unique_lock lock { error_mutex_ };
    frame_errors_.emplace_back(FrameError {
      .source_type_id = SourceType::ClassTypeId(),
      .message = std::move(message),
      .source_key = std::move(source_key),
    });
  }

  //! Report an error using a TypeId directly.
  OXGN_CORE_API auto ReportError(TypeId source_type_id, std::string message,
    std::optional<std::string> source_key = std::nullopt,
    FrameErrorKind kind = FrameErrorKind::kModuleFailure) noexcept -> void;

  //! Check if any errors have been reported this frame.
  OXGN_CORE_NDAPI auto HasErrors() const noexcept -> bool;

  //! Get a thread-safe copy of all reported errors.
  OXGN_CORE_NDAPI auto GetErrors() const noexcept -> std::vector<FrameError>;

  //! Clear errors from a specific typed module source.
  template <IsTyped SourceType> auto ClearErrorsFromSource() noexcept -> void
  {
    ClearErrorsFromSource(SourceType::ClassTypeId());
  }

  //! Clear errors from a specific module source by TypeId.
  OXGN_CORE_API auto ClearErrorsFromSource(TypeId source_type_id) noexcept
    -> void;

  //! Clear errors from a specific module source by TypeId and source key.
  OXGN_CORE_API auto ClearErrorsFromSource(TypeId source_type_id,
    const std::optional<std::string>& source_key) noexcept -> void;

  //! Clear all reported errors.
  OXGN_CORE_API auto ClearAllErrors() noexcept -> void;

private:
  //------------------------------------------------------------------------
  // Private helper methods
  //------------------------------------------------------------------------
  //! Type-erased staging entry point used by the template wrapper.
  OXGN_CORE_API auto StageModuleDataErased(TypeErased data) -> void;

  // Create and populate both GameStateSnapshot and FrameSnapshot into target
  OXGN_CORE_API auto CreateUnifiedSnapshot(
    UnifiedSnapshot& out, uint64_t version) noexcept -> void;

  // Populate FrameSnapshot within a GameStateSnapshot with coordination
  // context and views. Caller is the engine during kSnapshot on the main
  // thread; phase gating guarantees no concurrent mutation.
  OXGN_CORE_API auto PopulateFrameSnapshot(FrameSnapshot& frame_snapshot,
    const GameStateSnapshot& game_snapshot) const noexcept -> void;

  // (one-off buffer index computation is inlined at call site)

  // Populate the immutable GameStateSnapshot value (capture + convert +
  // version). Called by the engine during publish; non-concurrent by
  // invariant, so no extra locks required beyond phase checks.
  OXGN_CORE_API auto PopulateGameStateSnapshot(
    GameStateSnapshot& out, uint64_t version) noexcept -> void;

  //------------------------------------------------------------------------
  // Private data members with controlled access
  //------------------------------------------------------------------------

  frame::SequenceNumber frame_index_ { 0 };
  frame::Slot frame_slot_ { 0 };
  std::chrono::steady_clock::time_point frame_start_time_;

  // Module-accessible timing data (clean interface)
  ModuleTimingData module_timing_ {};
  Tick tick_;
  InputBlobPtr tick_input_snapshot_;
  std::vector<data::AssetKey> actions_of_rules_;

  // Immutable dependencies provided at construction and valid for app lifetime
  Immutable immutable_;

  // Cross-module common game data. Mutation allowed only in phases that allow
  // game state mutation.
  GameDataMutable game_data_;

  // Staged opaque module data. Mutation allowed only in phases that allow game
  // state mutation, or in PhaseId::kSnapshot, where Modules can augment the
  // snapshot. Contributions are merged into the next snapshot at
  // PublishSnapshots() time by the engine at the end of the PhaseId::kSnapshot.
  ModuleDataMutable staged_module_data_;

  // Engine-owned per-frame state. Mutation requires EngineTag capability.
  struct EngineState {
    // Graphics backend handle (maybe swapped at runtime). Keep a weak_ptr to
    // avoid extending the backend lifetime from the FrameContext.
    std::weak_ptr<Graphics> graphics;

    std::atomic<uint64_t> frame_fence_value { 0 };
    observer_ptr<ResourceIntegrationData> async_uploads = nullptr;
    observer_ptr<FrameProfiler> profiler = nullptr;

    // Frame execution state (use centralized PhaseId)
    core::PhaseId current_phase = core::PhaseId::kFrameStart;

    // Thread pool pointer for spawning coroutine-aware parallel work
    observer_ptr<co::ThreadPool> thread_pool = nullptr;

    // Monotonic epoch for resource lifecycle management
    uint64_t epoch = 0;
  } engine_state_;

  // Per-frame performance metrics (timing and budget stats). Can be freely
  // mutated at any phase. Not part of snapshot.
  Metrics metrics_ {};

  // Active surfaces. Can be mutated until the PhaseId::kSnapshot phase (not
  // included). Surface destruction must be deferred until frame completes using
  // the Graphics DeferredReclaimer.
  std::vector<observer_ptr<graphics::Surface>> surfaces_;

  // Per-surface presentable flags (1:1 correspondence with surfaces vector)
  // uint8_t used for atomic operations and consistency with parallel workers.
  // Can be mutated until PhaseId::kPresent (not included).
  // NOTE on std::atomic_ref<uint8_t> usage:
  // - Only individual element stores/loads are done atomically by
  //   SetSurfacePresentable/IsSurfacePresentable.
  // - Container shape (size/capacity) is mutated only on the engine main
  //   thread in allowed phases; workers never touch FrameContext.
  // - Do not perform non-atomic reads/writes to these elements in contexts
  //   where atomic writes may occur; use the provided APIs.
  std::vector<uint8_t> presentable_flags_;

  // Active rendering views, in multi-view rendering. There is no 1:1 mapping
  // between views and surfaces. Can be mutated until the PhaseId::kSnapshot
  // phase (not included)
  std::unordered_map<ViewId, ViewContext> views_;

  // Where the picture of the main view is in its window.
  std::optional<MainPicture> main_picture_;

  // Active scene (non-owning, may be null). Not part of GameData because the
  // high level scene is manipulated early in the frame render cycle, uses its
  // own optimized component storage, and is too different from what will be
  // snapshot and finally passed for rendering. Can be mutated until
  // PhaseId::KSceneMutation (not included).
  observer_ptr<scene::Scene> scene_; // active scene (observed)

  // protects staged_module_data_
  mutable std::shared_mutex staged_module_mutex_;
  // protects surfaces_ + presentable_flags_
  mutable std::shared_mutex surfaces_mutex_;
  // protects views_
  mutable std::shared_mutex views_mutex_;

  // Double-buffered unified snapshot for lock-free atomic publication
  std::array<UnifiedSnapshot, 2> snapshot_buffers_;
  // Visible snapshot index: _not_ atomic because only the engine thread writes
  // it during PublishSnapshots and workers never read it directly.
  uint32_t visible_snapshot_index_ { 0 };
  // Snapshot version monotonic counter. Not atomic for the same reason as
  // index: only written by engine thread and not read concurrently by workers.
  uint64_t snapshot_version_ { 0 };

  // Lock-free input snapshot pointer (written once per frame by coordinator)
  std::atomic<InputBlobPtr> atomic_input_snapshot_;

  // Error reporting system state
  mutable std::shared_mutex error_mutex_;
  std::vector<FrameError> frame_errors_;
};

} // namespace oxygen::engine
