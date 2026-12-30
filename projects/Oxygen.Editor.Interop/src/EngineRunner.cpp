//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "pch_clr.h"

#pragma managed(push, off)
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <utility>

#include <Oxygen/EditorInterface/Api.h>
#include <Oxygen/EditorInterface/EngineContext.h>

#include <EditorModule/EditorModules.h>
#pragma managed(pop)

#pragma managed

#include <EngineRunner.h>
#include <LogHandler.h>
#include <Utils/TokenHelpers.h>
#include <msclr/gcroot.h>

using namespace System;
using namespace System::Diagnostics;
using namespace System::Threading;
using namespace System::Threading::Tasks;
using namespace Microsoft::Extensions::Logging;
using namespace oxygen::interop::module;

using oxygen::engine::interop::LogInfoMessage;

namespace Oxygen::Interop {

  namespace {

    auto MakeEngineReadyCallback(TaskCompletionSource<bool>^ ready)
      -> std::function<void()>
    {
      msclr::gcroot<TaskCompletionSource<bool>^> owner(ready);
      return [owner]() { owner->TrySetResult(true); };
    }

  } // namespace

  EngineRunner::EngineRunner()
    : log_handler_(nullptr), disposed_(false), surface_registry_(nullptr) {
    log_handler_ = gcnew LogHandler();
    this->ui_dispatcher_ = gcnew UiThreadDispatcher();
    this->render_thread_context_ = gcnew RenderThreadContext();
    this->engine_task_ = nullptr;
    this->engine_completion_source_ = nullptr;
    this->engine_ready_source_ = nullptr;
    this->active_context_ = nullptr;
    this->state_lock_ = gcnew Object();
    // token map is implemented as a native map with managed gcroot values in
    // the implementation file (to allow native callbacks to resolve tokens
    // without capturing managed types in lambdas).
  }

  EngineRunner::~EngineRunner() {
    if (!disposed_) {
      EnsureEngineLoopStopped();
      ResetSurfaceRegistry();
      if (log_handler_ != nullptr) {
        delete log_handler_;
        log_handler_ = nullptr;
      }
      if (surface_registry_ != nullptr) {
        delete surface_registry_;
        surface_registry_ = nullptr;
      }
      ui_dispatcher_ = nullptr;
      render_thread_context_ = nullptr;
      disposed_ = true;
    }
  }

  EngineRunner::!EngineRunner() {
    EnsureEngineLoopStopped();
    ResetSurfaceRegistry();
    if (log_handler_ != nullptr) {
      delete log_handler_;
      log_handler_ = nullptr;
    }
    if (surface_registry_ != nullptr) {
      delete surface_registry_;
      surface_registry_ = nullptr;
    }
    ui_dispatcher_ = nullptr;
    render_thread_context_ = nullptr;
  }

  auto EngineRunner::CreateEngine(EngineConfig^ engine_cfg) -> EngineContext^ {
    auto editor_cfg = ConfigFactory::CreateDefaultEditorEngineConfig();
    editor_cfg->Engine = engine_cfg;
    return CreateEngine(editor_cfg);
  }

  auto EngineRunner::CreateEngine(EditorEngineConfigManaged^ engine_cfg)
    -> EngineContext^ {
    if (engine_cfg == nullptr) {
      throw gcnew ArgumentNullException("engine_cfg");
    }
    if (disposed_) {
      throw gcnew ObjectDisposedException("EngineRunner");
    }

    ui_dispatcher_->CaptureCurrent(gcnew String(L"CreateEngine"));

    EnsureSurfaceRegistry();
    GetSurfaceRegistry()->Clear();

    return gcnew EngineContext(
      std::shared_ptr<oxygen::engine::interop::EngineContext>(
        oxygen::engine::interop::CreateEngine(engine_cfg->ToNative())));
  }

  auto EngineRunner::RunEngineAsync(EngineContext^ ctx) -> Task^ {
    if (ctx == nullptr) {
      throw gcnew ArgumentNullException("ctx");
    }
    if (disposed_) {
      throw gcnew ObjectDisposedException("EngineRunner");
    }

    Task^ started_task = nullptr;

    Monitor::Enter(state_lock_);
    try {
      if ((engine_task_ != nullptr && !engine_task_->IsCompleted)
        || (loop_cleanup_source_ != nullptr && !loop_cleanup_source_->Task->IsCompletedSuccessfully)) {
        throw gcnew InvalidOperationException(
          "The engine loop is already running.");
      }

      active_context_ = ctx;
      loop_cleanup_source_ = gcnew TaskCompletionSource<bool>(
        TaskCreationOptions::RunContinuationsAsynchronously);
      engine_completion_source_ = gcnew TaskCompletionSource<bool>(
        TaskCreationOptions::RunContinuationsAsynchronously);
      engine_ready_source_ = gcnew TaskCompletionSource<bool>(
        TaskCreationOptions::RunContinuationsAsynchronously);
      engine_task_ = engine_completion_source_->Task;
      try {
        render_thread_context_->Start(
          gcnew ParameterizedThreadStart(this, &EngineRunner::EngineLoopAdapter),
          ctx, "OxygenEngineLoop");
      }
      catch (...) {
        // No loop lifetime task was returned, so leave no task that disposal
        // could wait on indefinitely after thread startup failed.
        engine_task_ = nullptr;
        active_context_ = nullptr;
        engine_completion_source_ = nullptr;
        engine_ready_source_->TrySetCanceled();
        engine_ready_source_ = nullptr;
        loop_cleanup_source_->TrySetResult(true);
        throw;
      }
      started_task = engine_task_;
    }
    finally {
      Monitor::Exit(state_lock_);
    }

    return started_task;
  }

  auto EngineRunner::WaitForLoopCleanupAsync() -> Task^ {
    Task^ cleanup = nullptr;
    bool retry = false;
    Monitor::Enter(state_lock_);
    try {
      if (loop_cleanup_source_ != nullptr
        && loop_cleanup_source_->Task->IsFaulted) {
        // Explicit cleanup retry after the previous callback finished failing.
        loop_cleanup_source_ = gcnew TaskCompletionSource<bool>(
          TaskCreationOptions::RunContinuationsAsynchronously);
        retry = true;
      }
      cleanup = loop_cleanup_source_ != nullptr
        ? loop_cleanup_source_->Task : Task::CompletedTask;
    }
    finally {
      Monitor::Exit(state_lock_);
    }
    if (retry) {
      DispatchToUi(gcnew Action(this, &EngineRunner::OnEngineLoopExited));
    }
    return cleanup;
  }

  auto EngineRunner::WaitForEngineReadyAsync() -> Task^ {
    Monitor::Enter(state_lock_);
    try {
      if (engine_ready_source_ == nullptr) {
        throw gcnew InvalidOperationException("The engine loop has not started.");
      }
      return engine_ready_source_->Task;
    }
    finally {
      Monitor::Exit(state_lock_);
    }
  }

  auto EngineRunner::StopEngine(EngineContext^ ctx) -> void {
    if (ctx == nullptr) {
      return;
    }

    // This call will signal the background engine loop to exit.
    oxygen::engine::interop::StopEngine(ctx->NativeShared());
  }

  auto EngineRunner::SetTargetFps(EngineContext^ ctx, System::UInt32 fps)
    -> void {
    if (ctx == nullptr) {
      return;
    }

    oxygen::engine::interop::SetTargetFps(ctx->NativeShared(),
      static_cast<uint32_t>(fps));
  }

  auto EngineRunner::SetVSyncEnabled(EngineContext^ ctx, bool enabled)
    -> void {
    if (ctx == nullptr) {
      return;
    }

    oxygen::engine::interop::SetVSyncEnabled(ctx->NativeShared(), enabled);
  }

  auto EngineRunner::GetEngineConfig(EngineContext^ ctx) -> EngineConfig^ {
    if (ctx == nullptr) {
      throw gcnew ArgumentNullException("ctx");
    }
    auto native_cfg =
      oxygen::engine::interop::GetEngineConfig(ctx->NativeShared());
    return EngineConfig::FromNative(native_cfg);
  }

  void EngineRunner::EngineLoopAdapter(System::Object^ state) {
    auto ctx = safe_cast<EngineContext^>(state);
    TaskCompletionSource<bool>^ completion = nullptr;
    TaskCompletionSource<bool>^ ready = nullptr;

    Monitor::Enter(state_lock_);
    try {
      completion = engine_completion_source_;
      ready = engine_ready_source_;
    }
    finally {
      Monitor::Exit(state_lock_);
    }

    try {
      try {
        auto startMsg =
          fmt::format(
            fmt::runtime(
              "EngineLoopAdapter: starting engine loop for ctx_ptr={}"),
            fmt::ptr(ctx->NativeShared().get()));
        LogInfoMessage(startMsg.c_str());
      }
      catch (...) { /* swallow logging failures */
      }

      oxygen::engine::interop::RunEngine(ctx->NativeShared(),
        MakeEditorModules(GetSurfaceRegistry()),
        MakeEngineReadyCallback(ready));

      try {
        auto endMsg =
          fmt::format(
            fmt::runtime(
              "EngineLoopAdapter: engine loop finished for ctx_ptr={}"),
            fmt::ptr(ctx->NativeShared().get()));
        LogInfoMessage(endMsg.c_str());
      }
      catch (...) { /* swallow logging failures */
      }
      if (completion != nullptr) {
        completion->TrySetResult(true);
      }
      ready->TrySetCanceled();
    }
    catch (const std::exception& ex) {
      auto message = gcnew String(ex.what());
      ready->TrySetException(gcnew InvalidOperationException(message));
#if defined(_DEBUG) || !defined(NDEBUG)
      Debug::WriteLine(message);
#endif
      if (completion != nullptr) {
        completion->TrySetException(gcnew InvalidOperationException(message));
      }
    }
    catch (...) {
#if defined(_DEBUG) || !defined(NDEBUG)
      Debug::WriteLine("Unknown exception in EngineRunner::EngineLoopAdapter");
#endif
      ready->TrySetException(gcnew InvalidOperationException(
        "Native engine startup or execution failed."));
      if (completion != nullptr) {
        completion->TrySetException(gcnew InvalidOperationException(
          "Engine loop terminated due to an unknown native exception."));
      }
    }
    finally {
      DispatchToUi(gcnew Action(this, &EngineRunner::OnEngineLoopExited));
    }
  }

  void EngineRunner::OnEngineLoopExited() {
    auto cleanup = loop_cleanup_source_;
    try {
      LogInfoMessage("OnEngineLoopExited invoked; clearing surface registry.");
      ResetSurfaceRegistry();

      // No managed pending_tokens_ map is defined in this class; we use the
      // native tokens_map for outstanding tokens. Proceed to clear native
      // outstanding entries instead (done below).

      // Also fail any outstanding native tokens_map entries so awaiting callers
      // using the async native APIs do not hang when the engine loop exits.
      {
        std::lock_guard<std::mutex> lg(tokens_mutex);
        try {
          auto msg = fmt::format(
            fmt::runtime(
              "OnEngineLoopExited: failing outstanding "
              "tokens_map entries (count={})"),
            tokens_map.size());
          LogInfoMessage(msg.c_str());
        }
        catch (...) { /* ignore logging failures */
        }

        for (auto& it : tokens_map) {
          void* hv = it.second;
          if (hv != nullptr) {
            try {
              System::IntPtr ip(hv);
              auto gh = System::Runtime::InteropServices::GCHandle::FromIntPtr(ip);
              auto tcs =
                safe_cast<System::Threading::Tasks::TaskCompletionSource<bool>^>(
                  gh.Target);
              if (tcs != nullptr) {
                tcs->TrySetResult(false);
              }
              gh.Free();
            }
            catch (...) { /* swallow */
            }
          }
        }
        tokens_map.clear();
      }

      Monitor::Enter(state_lock_);
      try {
        engine_task_ = nullptr;
        active_context_ = nullptr;
        engine_completion_source_ = nullptr;
        if (render_thread_context_ != nullptr) {
          render_thread_context_->Clear();
        }
      }
      finally {
        Monitor::Exit(state_lock_);
      }
    }
    catch (System::Exception^ exception) {
      if (cleanup != nullptr) {
        cleanup->TrySetException(exception);
      }
      return;
    }
    catch (...) {
      if (cleanup != nullptr) {
        cleanup->TrySetException(gcnew InvalidOperationException(
          "Native loop cleanup failed."));
      }
      return;
    }
    if (cleanup != nullptr) {
      cleanup->TrySetResult(true);
    }
  }

  void EngineRunner::DispatchToUi(Action^ action) {
    if (action == nullptr) {
      return;
    }

    if (ui_dispatcher_ != nullptr && ui_dispatcher_->IsCaptured) {
      ui_dispatcher_->Post(
        gcnew SendOrPostCallback(this, &EngineRunner::InvokeAction), action);
      return;
    }

    action();
  }

  void EngineRunner::DispatchToUi(SendOrPostCallback^ callback, Object^ state) {
    if (callback == nullptr) {
      return;
    }

    if (ui_dispatcher_ != nullptr && ui_dispatcher_->IsCaptured) {
      ui_dispatcher_->Post(callback, state);
      return;
    }

    callback->Invoke(state);
  }

  void EngineRunner::SendToUi(SendOrPostCallback^ callback, Object^ state) {
    if (callback == nullptr) {
      return;
    }

    if (ui_dispatcher_ != nullptr && ui_dispatcher_->IsCaptured) {
      ui_dispatcher_->Send(callback, state);
      return;
    }

    callback->Invoke(state);
  }

  void EngineRunner::InvokeAction(Object^ action) {
    auto callback = dynamic_cast<Action^>(action);
    if (callback != nullptr) {
      callback();
    }
  }

  void EngineRunner::EnsureEngineLoopStopped() {
    Task^ running_task = nullptr;
    EngineContext^ ctx = nullptr;

    Monitor::Enter(state_lock_);
    try {
      running_task = engine_task_;
      ctx = active_context_;
    }
    finally {
      Monitor::Exit(state_lock_);
    }

    if (running_task != nullptr && !running_task->IsCompleted) {
      if (ctx != nullptr) {
        try {
          oxygen::engine::interop::StopEngine(ctx->NativeShared());
        }
        catch (...) {
          // Swallow exceptions during shutdown to avoid tearing down the process.
        }
      }

      try {
        running_task->Wait();
      }
      catch (...) {
        // Ignore exceptions when waiting for shutdown from the finalizer path.
      }

      if (render_thread_context_ != nullptr) {
        render_thread_context_->Join();
        render_thread_context_->Clear();
      }

      DispatchToUi(gcnew Action(this, &EngineRunner::ResetSurfaceRegistry));

      Monitor::Enter(state_lock_);
      try {
        engine_task_ = nullptr;
        engine_completion_source_ = nullptr;
        active_context_ = nullptr;
        engine_ready_source_ = nullptr;
      }
      finally {
        Monitor::Exit(state_lock_);
      }
    }
  }

} // namespace Oxygen::Interop
