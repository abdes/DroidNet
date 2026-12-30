//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

//
// ModuleManager - Module Execution and Error Handling
//
// BEHAVIOR:
// 1. Synchronous phases (FrameStart, Snapshot, FrameEnd):
//    - Errors are handled immediately as each module executes
//    - Failed modules are processed right after the exception is caught
//
// 2. Concurrent phases (Input, Gameplay, FrameGraph, etc.):
//    - Module execution happens in parallel using AllOf()
//    - Errors are collected during execution but NOT processed immediately
//    - After AllOf() completes, all errors get processed together
//    - This ensures we don't modify the module list while coroutines are
//    running
//
// 3. Module failure handling:
//    - Non-critical modules: Removed from ModuleManager, errors cleared
//    - Critical modules: Kept in ModuleManager, errors remain for engine
//    handling
//    - Phase cache is rebuilt when modules are removed
//
// 4. Module handlers are NOT noexcept:
//    - Handlers can throw exceptions which are caught by RunHandlerImpl
//    - Exceptions are converted to error reports in FrameContext
//    - This allows modules to use standard exception handling patterns
//

#include <algorithm>
#include <array>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <fmt/format.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Core/EngineModule.h>
#include <Oxygen/Core/FrameContext.h>
#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Engine/IAsyncEngine.h>
#include <Oxygen/Engine/ModuleEvent.h>
#include <Oxygen/Engine/ModuleManager.h>
#include <Oxygen/OxCo/Algorithms.h>
#include <Oxygen/OxCo/Co.h>
#include <Oxygen/OxCo/Coroutine.h>
#include <Oxygen/Profiling/CpuProfileScope.h>
using oxygen::observer_ptr;
using oxygen::core::ExecutionModel;
using oxygen::core::kPhaseRegistry;
using oxygen::core::PhaseId;
using oxygen::core::PhaseIndex;
using oxygen::core::PhaseTurns;
using oxygen::engine::EngineModule;
using oxygen::engine::FrameContext;
using oxygen::engine::ModuleManager;
using oxygen::engine::UnifiedSnapshot;

namespace {
struct ReservedPriorityBinding {
  oxygen::engine::ModulePriority priority;
  std::string_view module_name;
};

constexpr std::array kReservedPriorityBindings {
  ReservedPriorityBinding {
    .priority = oxygen::engine::kImGuiModulePriority,
    .module_name = "ImGuiModule",
  },
  ReservedPriorityBinding {
    .priority = oxygen::engine::kScriptingModulePriority,
    .module_name = "ScriptingModule",
  },
  ReservedPriorityBinding {
    .priority = oxygen::engine::kRuntimeMotionProducerModulePriority,
    .module_name = "RuntimeMotionProducerModule",
  },
};

auto FindReservedOwnerByPriority(const std::uint32_t priority)
  -> std::string_view
{
  if (priority == oxygen::engine::kRendererModulePriority.get()) {
    return "RendererModule";
  }

  for (const auto& binding : kReservedPriorityBindings) {
    if (binding.priority.get() == priority) {
      return binding.module_name;
    }
  }
  return {};
}

auto FindReservedPriorityByModuleName(
  const std::string_view module_name, std::uint32_t& out_priority) -> bool
{
  for (const auto& binding : kReservedPriorityBindings) {
    if (binding.module_name == module_name) {
      out_priority = binding.priority.get();
      return true;
    }
  }
  return false;
}
} // namespace

ModuleManager::ModuleManager(const observer_ptr<AsyncEngine> engine)
  : engine_(engine)
  , alive_token_(std::make_shared<int>(0))
{
}

// Subscription helpers (move/dtor/Cancel)
ModuleManager::Subscription::Subscription(Subscription&& other) noexcept
  : id_(other.id_)
  , owner_(other.owner_)
  , alive_token_(std::move(other.alive_token_))
{
  other.id_ = 0;
  other.owner_ = nullptr;
  other.alive_token_.reset();
}

auto ModuleManager::Subscription::operator=(Subscription&& other) noexcept
  -> ModuleManager::Subscription&
{
  if (this != &other) {
    Cancel();
    id_ = other.id_;
    owner_ = other.owner_;
    alive_token_ = std::move(other.alive_token_);
    other.id_ = 0;
    other.owner_ = nullptr;
    other.alive_token_.reset();
  }
  return *this;
}

ModuleManager::Subscription::~Subscription() noexcept { Cancel(); }

void ModuleManager::Subscription::Cancel() noexcept
{
  if (id_ == 0 || !owner_) {
    return;
  }
  if (alive_token_.expired()) {
    id_ = 0;
    owner_ = nullptr;
    return;
  }
  // owner_->UnsubscribeSubscription is private; Subscription is a friend.
  owner_->UnsubscribeSubscription(id_);
  id_ = 0;
  owner_ = nullptr;
}

// Subscribe and unsubscribe implementations
auto ModuleManager::SubscribeModuleAttached(
  ModuleAttachedCallback cb, const bool replay_existing) -> Subscription
{
  // Insert the subscriber and obtain id under lock.
  uint64_t id { 0 };
  {
    std::scoped_lock lock(subscribers_mutex_);
    id = next_subscriber_id_++;
    attached_subscribers_.emplace(id, std::move(cb));
  }

  Subscription s;
  s.id_ = id;
  s.owner_ = observer_ptr<ModuleManager> { this };
  s.alive_token_ = alive_token_;

  if (replay_existing) {
    // Capture a snapshot of existing modules in attach order and invoke the
    // newly-registered callback synchronously. We deliberately copy the
    // callback so it remains valid even if the subscriber cancels itself
    // during replay.
    ModuleAttachedCallback callback_copy;
    {
      std::scoped_lock lock(subscribers_mutex_);
      auto it = attached_subscribers_.find(id);
      if (it == attached_subscribers_.end()) {
        // Subscription removed in-between (should be rare)
        return s;
      }
      callback_copy = it->second;
    }

    // Build snapshot and invoke
    for (const auto& up : modules_) {
      if (!up) {
        continue;
      }
      ModuleEvent ev {
        .name = std::string { up->GetName() },
        .module = observer_ptr<EngineModule> { up.get() },
      };

      try {
        callback_copy(ev);
      } catch (const std::exception& e) {
        LOG_F(ERROR, "Subscriber callback threw during replay: {}", e.what());
      } catch (...) {
        LOG_F(
          ERROR, "Subscriber callback threw unknown exception during replay");
      }
    }
  }

  return s;
}

void ModuleManager::UnsubscribeSubscription(uint64_t id) noexcept
{
  std::scoped_lock lock(subscribers_mutex_);
  attached_subscribers_.erase(id);
}

ModuleManager::~ModuleManager()
{
  LOG_SCOPE_FUNCTION(INFO);

  {
    std::scoped_lock lock(subscribers_mutex_);
    attached_subscribers_.clear();
  }
  alive_token_.reset();

  // Reverse-order shutdown with immediate destruction: remove each module
  // from the container before shutting it down, so resources are released
  // right after OnShutdown returns.
  while (!modules_.empty()) {
    auto up = std::move(modules_.back());
    modules_.pop_back();
    if (up) {
      const auto name = up->GetName();
      LOG_SCOPE_F(INFO, "Module Shutdown");
      LOG_F(INFO, "module: '{}'", name);
      WithdrawCommands(*up);
      // Protect against exceptions in OnShutdown() so we can continue
      // shutting down remaining modules. We also protect the actual
      // destruction (unique_ptr reset) in case a destructor throws.
      try {
        up->OnShutdown();
      } catch (const std::exception& e) {
        LOG_F(ERROR, "Module '{}' OnShutdown() threw exception: {}", name,
          e.what());
      } catch (...) {
        LOG_F(ERROR, "Module '{}' OnShutdown() threw unknown exception", name);
      }

      try {
        up.reset();
      } catch (const std::exception& e) {
        LOG_F(
          ERROR, "Module '{}' destructor threw exception: {}", name, e.what());
      } catch (...) {
        LOG_F(ERROR, "Module '{}' destructor threw unknown exception", name);
      }
    }
  }

  LOG_F(
    INFO, "ModuleManager::~ModuleManager finished shutting down all modules");
}

auto ModuleManager::RegisterModule(
  std::unique_ptr<EngineModule> module) noexcept -> bool
{
  if (!module) {
    LOG_F(WARNING, "Attempted to register null module");
    return false;
  }

  const auto name = module->GetName();
  const auto priority = module->GetPriority().get();
  const bool is_renderer_module
    = priority == oxygen::engine::kRendererModulePriority.get();

  if (is_renderer_module) {
    if (std::ranges::any_of(modules_, [](const auto& existing) -> bool {
          return existing != nullptr
            && existing->GetPriority().get()
            == oxygen::engine::kRendererModulePriority.get();
        })) {
      ABORT_F("Renderer module '{}' attempted to register, but a renderer "
              "module is already registered",
        name);
    }
  } else if (priority == oxygen::engine::kRendererModulePriority.get()) {
    ABORT_F("Module '{}' attempted to register with reserved priority {} "
            "owned by 'RendererModule'",
      name, priority);
  }

  if (!is_renderer_module) {
    if (const auto reserved_owner = FindReservedOwnerByPriority(priority);
      !reserved_owner.empty() && reserved_owner != name) {
      ABORT_F("Module '{}' attempted to register with reserved priority {} "
              "owned by '{}'",
        name, priority, reserved_owner);
    }
  }

  std::uint32_t required_priority = 0;
  if (FindReservedPriorityByModuleName(name, required_priority)
    && required_priority != priority) {
    ABORT_F("Module '{}' must use reserved priority {}, but got {}", name,
      required_priority, priority);
  }

  LOG_F(INFO, "Registering module '{}' with priority {}", name, priority);

  auto result = module->OnAttached(engine_);
  if (!result) {
    LOG_F(ERROR, "Module '{}' failed to initialize, and will not be registered",
      name);
    return false;
  }

  if (engine_ != nullptr) {
    auto& commands = engine_->GetCommands();
    module_commands_[module.get()]
      = commands.TrackRegistrations([this, &module, &commands] -> void {
          module->RegisterConsoleBindings(
            observer_ptr { &engine_->GetConsole() });
          module->RegisterCommands(observer_ptr { &commands });
        });
  }

  // Insert module and rebuild caches before notifying subscribers
  modules_.push_back(std::move(module));

  RebuildPhaseCache();

  // Notify any synchronous subscribers about this new module. Create a
  // lightweight ModuleEvent and call subscribers without holding the
  // subscribers_mutex_ to avoid deadlocks or reentrancy issues.
  {
    ModuleEvent ev {
      .name = std::string { modules_.back()->GetName() },
      .module = observer_ptr<EngineModule> { modules_.back().get() },
    };

    // Snapshot callbacks under lock
    std::vector<ModuleAttachedCallback> cbs;
    {
      std::scoped_lock lock(subscribers_mutex_);
      cbs.reserve(attached_subscribers_.size());
      for (auto const& kv : attached_subscribers_) {
        cbs.push_back(kv.second);
      }
    }

    for (auto const& cb : cbs) {
      try {
        cb(ev);
      } catch (const std::exception& e) {
        LOG_F(ERROR, "Subscriber callback threw during module attach: {}",
          e.what());
      } catch (...) {
        LOG_F(ERROR,
          "Subscriber callback threw unknown exception during module attach");
      }
    }
  }
  return true;
}

auto ModuleManager::UnregisterModule(std::string_view name) noexcept -> void
{
  auto it = std::ranges::find_if(
    modules_, [&](const auto& e) -> auto { return e->GetName() == name; });
  if (it == modules_.end()) {
    return;
  }

  // Extract and erase first so destruction happens immediately after
  // OnShutdown returns and to avoid leaving the module in the list during
  // shutdown.
  std::unique_ptr<EngineModule> victim = std::move(*it);
  modules_.erase(it);

  // Not allowed to fail
  if (victim) {
    const auto module_name = victim->GetName();
    WithdrawCommands(*victim);
    try {
      victim->OnShutdown();
    } catch (const std::exception& e) {
      LOG_F(ERROR, "Module '{}' OnShutdown threw exception: {}", module_name,
        e.what());
    } catch (...) {
      LOG_F(
        ERROR, "Module '{}' OnShutdown threw unknown exception", module_name);
    }

    try {
      // Explicitly destroy while guarded to catch destructor exceptions.
      victim.reset();
    } catch (const std::exception& e) {
      LOG_F(ERROR, "Module '{}' destructor threw exception: {}", module_name,
        e.what());
    } catch (...) {
      LOG_F(
        ERROR, "Module '{}' destructor threw unknown exception", module_name);
    }
  }
  RebuildPhaseCache();
}

auto ModuleManager::WithdrawCommands(const EngineModule& module) noexcept
  -> void
{
  const auto registered = module_commands_.extract(&module);
  if (registered.empty()) {
    return;
  }
  for (const auto handle : registered.mapped()) {
    // The module may have taken some of them back itself.
    static_cast<void>(engine_->GetCommands().Unregister(handle));
  }
}

auto ModuleManager::GetModule(std::string_view name) const noexcept
  -> std::optional<std::reference_wrapper<EngineModule>>
{
  auto it = std::ranges::find_if(
    modules_, [&](const auto& e) -> auto { return e->GetName() == name; });
  if (it == modules_.end()) {
    return std::nullopt;
  }
  // `it` is an iterator to std::unique_ptr<EngineModule>. Get the raw
  // EngineModule pointer and construct an optional reference_wrapper to the
  // const EngineModule to match the function return type.
  EngineModule* ptr = it->get();
  DCHECK_NOTNULL_F(ptr);
  return std::ref(*ptr);
}

auto ModuleManager::ApplyConsoleCVars(
  const observer_ptr<const oxygen::console::Console> console) noexcept -> void
{
  if (console == nullptr) {
    return;
  }

  // Deterministic order: ascending priority, stable for equal priorities.
  std::vector<EngineModule*> ordered_modules;
  ordered_modules.reserve(modules_.size());
  for (const auto& module : modules_) {
    ordered_modules.push_back(module.get());
  }

  std::ranges::stable_sort(ordered_modules,
    [](const EngineModule* lhs, const EngineModule* rhs) -> bool {
      return lhs->GetPriority().get() < rhs->GetPriority().get();
    });

  for (auto* module : ordered_modules) {
    DCHECK_NOTNULL_F(module);
    try {
      module->ApplyConsoleCVars(console);
    } catch (const std::exception& e) {
      LOG_F(ERROR, "Module '{}' ApplyConsoleCVars threw: {}", module->GetName(),
        e.what());
    } catch (...) {
      LOG_F(ERROR, "Module '{}' ApplyConsoleCVars threw unknown exception",
        module->GetName());
    }
  }
}

auto ModuleManager::RebuildPhaseCache() noexcept -> void
{
  DLOG_F(2, "RebuildPhaseCache: modules_.size() = {}", modules_.size());
  for (size_t i = 0; i < modules_.size(); ++i) {
    DLOG_F(2, "  module[{}] = {} (ptr={})", i, modules_[i]->GetName(),
      static_cast<const void*>(modules_[i].get()));
  }
  // Clear each phase bucket by index. Avoid range-for because the
  // EnumIndexedArray iterator may return elements by value; indexing guarantees
  // we clear the actual stored vectors.
  for (auto p = PhaseIndex::begin(); p < PhaseIndex::end(); ++p) {
    phase_cache_[p].clear();
  }

  for (auto& m : modules_) {
    const auto mask = m->GetSupportedPhases();
    for (auto p = PhaseIndex::begin(); p < PhaseIndex::end(); ++p) {
      if ((mask & MakePhaseMask(p.to_enum())) != 0) {
        DLOG_F(2, "RebuildPhaseCache: adding {} to phase {}", m->GetName(),
          static_cast<int>(p.to_enum()));
        phase_cache_[p].push_back(m.get());
      }
    }
  }

  // Sort each phase bucket by ascending priority for execution ordering,
  // leaving 'modules_' untouched to preserve attach order for shutdown.
  // Stable sort preserves registration order for equal priorities.
  for (auto p = PhaseIndex::begin(); p < PhaseIndex::end(); ++p) {
    auto& bucket = phase_cache_[p];
    std::ranges::stable_sort(
      bucket, [](const EngineModule* a, const EngineModule* b) -> bool {
        return a->GetPriority().get() < b->GetPriority().get();
      });
  }
}

auto ModuleManager::ModulesByPriority() const -> std::vector<EngineModule*>
{
  auto ordered = std::vector<EngineModule*> {};
  ordered.reserve(modules_.size());
  for (const auto& module : modules_) {
    ordered.push_back(module.get());
  }
  std::ranges::stable_sort(
    ordered, [](const EngineModule* a, const EngineModule* b) -> bool {
      return a->GetPriority().get() < b->GetPriority().get();
    });
  return ordered;
}

auto ModuleManager::BeginSession(
  const observer_ptr<IAsyncEngine> engine) noexcept -> bool
{
  try {
    const auto ordered = ModulesByPriority();
    for (auto it = ordered.begin(); it != ordered.end(); ++it) {
      if ((*it)->OnSessionBegin(engine)) {
        continue;
      }
      LOG_F(WARNING, "Module '{}' refused the play session", (*it)->GetName());
      for (auto began = std::make_reverse_iterator(it); began != ordered.rend();
        ++began) {
        (*began)->OnSessionEnd(engine);
      }
      return false;
    }
    return true;
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "Play session could not begin: {}", ex.what());
  }
  return false;
}

auto ModuleManager::EndSession(const observer_ptr<IAsyncEngine> engine) noexcept
  -> void
{
  try {
    const auto ordered = ModulesByPriority();
    for (auto* module : std::views::reverse(ordered)) {
      module->OnSessionEnd(engine);
    }
  } catch (const std::exception& ex) {
    LOG_F(ERROR, "Play session end failed: {}", ex.what());
  }
}

auto ModuleManager::FindModuleByTypeId(TypeId type_id) const noexcept
  -> EngineModule*
{
  auto it
    = std::ranges::find_if(modules_, [type_id](const auto& module) -> auto {
        return module->GetTypeId() == type_id;
      });
  return (it != modules_.end()) ? it->get() : nullptr;
}

auto ModuleManager::HandleModuleErrors(
  observer_ptr<FrameContext> ctx, PhaseId /*phase*/) noexcept -> void
{
  const auto& errors = ctx->GetErrors();
  if (errors.empty()) {
    return;
  }

  // Normalize module errors: find modules by key or type_id and set proper
  // source_key
  auto normalized_errors = errors
    | std::views::filter([](const auto& error) -> auto {
        return error.kind == FrameErrorKind::kModuleFailure;
      })
    | std::views::transform(
      [this](auto error) -> auto { // Copy error to modify it
        EngineModule* module { nullptr };

        if (error.source_key.has_value()) {
          // Has key - find module by name
          auto module_opt = GetModule(*error.source_key);
          module = module_opt.has_value() ? &module_opt->get() : nullptr;
        } else {
          // No key - try to find by type_id and normalize as bad module
          module = FindModuleByTypeId(error.source_type_id);
          if (module) {
            // Normalize bad module with special key
            error.source_key = "__bad_module__";
            error.message = fmt::format("CRITICAL: Module '{}' reported error "
                                        "without proper attribution: {}",
              module->GetName(), error.message);
          }
        }

        return std::make_pair(error, module);
      })
    | std::views::filter([](const auto& pair) -> auto {
        return pair.second != nullptr; // Only process module errors
      })
    | std::ranges::to<std::vector>();

  // Handle bad module errors: clear original and report as critical
  std::ranges::for_each(normalized_errors, [ctx](const auto& pair) -> auto {
    const auto& [error, module] = pair;
    if (error.source_key.has_value() && *error.source_key == "__bad_module__") {
      // Clear the original badly reported error
      ctx->ClearErrorsFromSource(error.source_type_id);
      // Report normalized critical error
      ctx->ReportError(
        TypeId {}, error.message); // Already formatted as critical
    }
  });

  // Single pipeline: collect non-critical modules to remove (exclude bad
  // modules)
  auto modules_to_remove = normalized_errors
    | std::views::filter([](const auto& pair) -> auto {
        const auto& [error, module] = pair;
        // Bad modules are reported, never removed.
        return error.source_key.has_value()
          && *error.source_key != "__bad_module__" && !module->IsCritical();
      })
    | std::ranges::to<std::vector>();

  // Remove non-critical modules and clear their errors
  std::ranges::for_each(
    modules_to_remove, [this, ctx](const auto& pair) -> auto {
      const auto& [error, module] = pair;
      const auto& module_name = *error.source_key;
      const auto module_type_id = error.source_type_id;
      UnregisterModule(module_name);

      // Clear only errors from this specific module (by TypeId AND source_key)
      ctx->ClearErrorsFromSource(module_type_id, error.source_key);
    });
}

// Lightweight RunHandler: accept a callable that either returns co::Co<> or is
// synchronous void. We adapt synchronous calls into coroutines.
namespace {

auto RunHandlerImpl(oxygen::co::Co<> awaitable, const EngineModule* module,
  observer_ptr<FrameContext> ctx) -> oxygen::co::Co<>
{
  try {
    co_await std::move(awaitable);
  } catch (const std::exception& e) {
    const auto error_message = fmt::format(
      "Module '{}' handler threw: {}", module->GetName(), e.what());
    LOG_F(ERROR, "{}", error_message);
    ctx->ReportError(
      module->GetTypeId(), error_message, std::string { module->GetName() });
  } catch (...) {
    const auto error_message = fmt::format(
      "Module '{}' handler threw unknown exception", module->GetName());
    LOG_F(ERROR, "{}", error_message);
    ctx->ReportError(
      module->GetTypeId(), error_message, std::string { module->GetName() });
  }
  co_return;
}

// Overload that accepts a callable and its arguments. If the callable returns
// an awaitable, invoke it and forward the resulting awaitable to the awaitable
// overload above; otherwise just invoke it (synchronous handlers).
//
// Only a synchronous handler is a profiling scope. The scopes of a thread must
// close in reverse order, and the coroutine of one handler resumes after that
// of the next one has started.
template <typename F, typename... Args>
  requires std::invocable<F, Args...>
auto RunHandlerImpl(F&& f, EngineModule* module, observer_ptr<FrameContext> ctx,
  Args&&... args) -> oxygen::co::Co<>
{
  using Ret = std::invoke_result_t<F, Args...>;
  static_assert(!oxygen::co::Awaitable<Ret>,
    "This overload should not be used for coroutines");

  try {
    const oxygen::profiling::CpuProfileScope module_scope(module->GetName());
    if constexpr (std::same_as<Ret, void>) {
      std::invoke(std::forward<F>(f), std::forward<Args>(args)...);
    } else {
      // Non-awaitable return value is ignored; keep signature uniform.
      (void)std::invoke(std::forward<F>(f), std::forward<Args>(args)...);
    }
  } catch (const std::exception& e) {
    const auto error_message = fmt::format(
      "Module '{}' handler threw: {}", module->GetName(), e.what());
    LOG_F(ERROR, "{}", error_message);
    ctx->ReportError(
      module->GetTypeId(), error_message, std::string { module->GetName() });
  } catch (...) {
    const auto error_message = fmt::format(
      "Module '{}' handler threw unknown exception", module->GetName());
    LOG_F(ERROR, "{}", error_message);
    ctx->ReportError(
      module->GetTypeId(), error_message, std::string { module->GetName() });
  }
  co_return;
}

// Helpers that execute a phase for a given list of modules. These are kept in
// the anonymous namespace so they can be co_awaited from
// ModuleManager::ExecutePhase and keep the top-level switch on PhaseId.
auto ExecuteSynchronousPhase(const std::vector<EngineModule*>& list,
  const PhaseId phase, observer_ptr<FrameContext> ctx) -> oxygen::co::Co<>
{
  for (auto* m : list) {
    switch (phase) { // NOLINT(clang-diagnostic-switch-enum)
    case PhaseId::kFrameStart:
      co_await RunHandlerImpl(
        [](EngineModule& mm, observer_ptr<FrameContext> c) -> void {
          mm.OnFrameStart(c);
        },
        m, ctx, std::ref(*m), std::ref(ctx));
      break;
    case PhaseId::kSnapshot:
      co_await RunHandlerImpl(
        [](EngineModule& mm, observer_ptr<FrameContext> c) -> void {
          mm.OnSnapshot(c);
        },
        m, ctx, std::ref(*m), std::ref(ctx));
      break;
    case PhaseId::kPublishViews:
      co_await RunHandlerImpl(m->OnPublishViews(ctx), m, ctx);
      break;
    case PhaseId::kCompositing:
      co_await RunHandlerImpl(m->OnCompositing(ctx), m, ctx);
      break;
    case PhaseId::kFrameEnd:
      co_await RunHandlerImpl(
        [](EngineModule& mm, observer_ptr<FrameContext> c) -> void {
          mm.OnFrameEnd(c);
        },
        m, ctx, std::ref(*m), std::ref(ctx));
      break;
    default:
      ABORT_F("Check consistency with ExecutePhase() implementation");
    }
    // Note: Synchronous handlers report errors immediately, so no deferred
    // processing needed
  }
  co_return;
}

//! The turn of a module in a phase in which it may wait.
auto TurnOf(EngineModule& module, const PhaseId phase,
  const observer_ptr<FrameContext> ctx) -> oxygen::co::Co<>
{
  switch (phase) { // NOLINT(clang-diagnostic-switch-enum)
  case PhaseId::kInput:
    return module.OnInput(ctx);
  case PhaseId::kFixedSimulation:
    return module.OnFixedSimulation(ctx);
  case PhaseId::kFixedSceneMutation:
    return module.OnFixedSceneMutation(ctx);
  case PhaseId::kPhysicsStep:
    return module.OnPhysicsStep(ctx);
  case PhaseId::kGameplay:
    return module.OnGameplay(ctx);
  case PhaseId::kSceneMutation:
    return module.OnSceneMutation(ctx);
  case PhaseId::kTransformPropagation:
    return module.OnTransformPropagation(ctx);
  case PhaseId::kPostParallel:
    return module.OnPostParallel(ctx);
  case PhaseId::kGuiUpdate:
    return module.OnGuiUpdate(ctx);
  case PhaseId::kPreRender:
    return module.OnPreRender(ctx);
  case PhaseId::kRender:
    return module.OnRender(ctx);
  case PhaseId::kCompositing:
    return module.OnCompositing(ctx);
  case PhaseId::kAsyncPoll:
    return module.OnAsyncPoll(ctx);
  default:
    ABORT_F("Check consistency with ExecutePhase() implementation");
  }
}

//! Gives the modules their turns one by one, in the order of their priorities.
/*!
 This is for phases in which the world is changed. A module has it for its whole
 turn, also while it waits for a file: no other module finds it half changed.
 The tasks of the engine go on meanwhile, such as loading.

 So a module must not wait for something that another one does in the same
 phase. It would wait for ever.
*/
auto TakeTurns(const std::vector<EngineModule*>& list, const PhaseId phase,
  const observer_ptr<FrameContext> ctx) -> oxygen::co::Co<>
{
  constexpr auto kLongTurn = std::chrono::milliseconds { 100 };
  for (auto* const module : list) {
    const auto begin = std::chrono::steady_clock::now();
    co_await RunHandlerImpl(TurnOf(*module, phase, ctx), module, ctx);
    const auto taken = std::chrono::steady_clock::now() - begin;
    if (taken > kLongTurn) {
      LOG_F(INFO, "Module '{}' held up the frame for {} ms in {}",
        module->GetName(),
        std::chrono::duration_cast<std::chrono::milliseconds>(taken).count(),
        kPhaseRegistry[PhaseIndex { phase }].Name());
    }
  }
}

auto ExecuteBarrieredConcurrencyPhase(const std::vector<EngineModule*>& list,
  PhaseId phase, observer_ptr<FrameContext> ctx) -> oxygen::co::Co<>
{
  // Special ordering contract for PreRender:
  // run all non-renderer modules first (in parallel), then run Renderer last.
  // This guarantees renderer pre-render consumes fully published per-frame
  // view/graph state from other modules.
  //
  // Why this exists:
  // - kPreRender is a barriered-concurrency phase, so priority sorting alone
  //   does not guarantee the Renderer coroutine starts after other modules.
  // - Pipelines publish/register per-view render graph state during
  //   OnPreRender.
  // - Renderer::OnPreRender requires that state to be ready before it builds
  //   render contexts and scene prep.
  //
  // Therefore we enforce a two-step execution order in this phase:
  // 1) all non-renderer modules complete, 2) renderer runs, if there is one.
  if (phase == PhaseId::kPreRender) {
    EngineModule* renderer_module = nullptr;
    std::vector<EngineModule*> non_renderer_modules;
    non_renderer_modules.reserve(list.size());

    for (auto* m : list) {
      if (m == nullptr) {
        continue;
      }
      if (m->GetPriority().get()
        == oxygen::engine::kRendererModulePriority.get()) {
        renderer_module = m;
        continue;
      }
      non_renderer_modules.push_back(m);
    }

    std::vector<oxygen::co::Co<>> tasks;
    tasks.reserve(non_renderer_modules.size());
    for (auto* m : non_renderer_modules) {
      tasks.emplace_back(RunHandlerImpl(m->OnPreRender(ctx), m, ctx));
    }

    if (!tasks.empty()) {
      co_await oxygen::co::AllOf(std::move(tasks));
    }

    // A program without pictures, such as a server, has no renderer.
    if (renderer_module != nullptr) {
      co_await RunHandlerImpl(
        renderer_module->OnPreRender(ctx), renderer_module, ctx);
    }
    co_return;
  }

  DLOG_F(2, "ExecutePhase (barriered): phase={} list.size()={}",
    static_cast<int>(phase), list.size());
  for (size_t i = 0; i < list.size(); ++i) {
    DLOG_F(2, "  list[{}] = {} (ptr={})", i,
      list[i] ? list[i]->GetName() : std::string_view("(null)"),
      static_cast<const void*>(list[i]));
  }

  if (kPhaseRegistry[phase].turns == PhaseTurns::kOneByOne) {
    co_await TakeTurns(list, phase, ctx);
    co_return;
  }

  // Side by side: the others go on while one of them waits.
  std::vector<oxygen::co::Co<>> tasks;
  tasks.reserve(list.size());
  for (auto* const module : list) {
    tasks.emplace_back(
      RunHandlerImpl(TurnOf(*module, phase, ctx), module, ctx));
  }
  if (!tasks.empty()) {
    co_await oxygen::co::AllOf(std::move(tasks));
  }
  co_return;
}

auto ExecuteDeferredPipelinesPhase(const std::vector<EngineModule*>& list,
  observer_ptr<FrameContext> ctx, const UnifiedSnapshot& snapshot)
  -> oxygen::co::Co<>
{
  std::vector<oxygen::co::Co<>> tasks;
  tasks.reserve(list.size());
  for (auto* m : list) {
    if (!m) {
      continue;
    }
    tasks.emplace_back(RunHandlerImpl(m->OnParallelTasks(snapshot), m, ctx));
  }

  if (!tasks.empty()) {
    // Wait for all tasks to complete
    co_await oxygen::co::AllOf(std::move(tasks));
  }
  co_return;
}
} // namespace

auto ModuleManager::ExecutePhase(
  const PhaseId phase, observer_ptr<FrameContext> ctx) -> co::Co<>
{
  // Copy the module list for this phase so coroutine lambdas can safely capture
  // module pointers without referencing a temporary container. While the game
  // is paused, gameplay runs only for modules that tick when paused.
  auto list = phase_cache_[phase];
  if (phase == PhaseId::kGameplay && ctx->IsGamePaused()) {
    std::erase_if(list, [](const EngineModule* module) -> bool {
      return !module->TicksWhenPaused();
    });
  }

  // First, switch on the phase id so the compiler can check for exhaustiveness
  // of handled phases. For each phase, determine the phase descriptor and
  // dispatch to a helper based on its execution model.
  switch (phase) {
  case PhaseId::kFrameStart:
  case PhaseId::kPublishViews:
  case PhaseId::kSnapshot:
  case PhaseId::kCompositing:
  case PhaseId::kFrameEnd: {
    const auto& desc = kPhaseRegistry[PhaseIndex { phase }];
    if (desc.category == ExecutionModel::kSynchronousOrdered
      || desc.category == ExecutionModel::kEngineInternal) {
      co_await ExecuteSynchronousPhase(list, phase, ctx);
    }
    break;
  }

  case PhaseId::kInput:
  case PhaseId::kFixedSimulation:
  case PhaseId::kFixedSceneMutation:
  case PhaseId::kPhysicsStep:
  case PhaseId::kGameplay:
  case PhaseId::kSceneMutation:
  case PhaseId::kTransformPropagation:
  case PhaseId::kPostParallel:
  case PhaseId::kGuiUpdate:
  case PhaseId::kPreRender:
  case PhaseId::kRender:
  case PhaseId::kAsyncPoll: {
    const auto& desc = kPhaseRegistry[PhaseIndex { phase }];
    if (desc.category == ExecutionModel::kBarrieredConcurrency) {
      co_await ExecuteBarrieredConcurrencyPhase(list, phase, ctx);
    }
    break;
  }

  case PhaseId::kDetachedServices: {
    // Detached services are expected to be started elsewhere.
    break;
  }

  case PhaseId::kNetworkReconciliation:
  case PhaseId::kRandomSeedManagement:
  case PhaseId::kPresent:
  case PhaseId::kBudgetAdapt:
    // No modules participate in these engine-only phases.
    break;

  case PhaseId::kParallelTasks:
    ABORT_F("kParallelTasks must be executed via ExecuteParallelTasks()");

  case PhaseId::kCount:
    ABORT_F(
      "kCount is not supposed to be used as a PhaseId for module execution");
  }

  // Handle module errors - remove non-critical failed modules, report critical
  // failures
  HandleModuleErrors(ctx, phase);

  co_return;
}

auto ModuleManager::ExecuteParallelTasks(
  observer_ptr<FrameContext> ctx, const UnifiedSnapshot& snapshot) -> co::Co<>
{
  // Copy the module list for this phase so coroutine lambdas can safely capture
  // module pointers without referencing a temporary container.
  const auto list = phase_cache_[PhaseId::kParallelTasks];

  co_await ExecuteDeferredPipelinesPhase(list, ctx, snapshot);

  // Handle module errors - remove non-critical failed modules, report critical
  // failures
  HandleModuleErrors(ctx, PhaseId::kParallelTasks);

  co_return;
}
