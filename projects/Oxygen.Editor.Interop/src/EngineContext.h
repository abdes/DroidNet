//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#pragma managed(push, off)
#include <memory>

#include <Oxygen/EditorInterface/EngineContext.h>

namespace oxygen::interop::module {
  class EditorModule;
} // namespace oxygen::interop::module
#pragma managed(pop)

#pragma managed(push, on)

namespace Oxygen::Interop {

  public
  ref class EngineContext {
  private:
    using NativeEngineContext = oxygen::engine::interop::EngineContext;
    std::shared_ptr<NativeEngineContext>* native_ctx_;

  public:
    EngineContext(std::shared_ptr<NativeEngineContext> ctx)
      : native_ctx_(nullptr) {
      if (ctx) {
        native_ctx_ = new std::shared_ptr<NativeEngineContext>(std::move(ctx));
      }
    }

  public:
    // Copy-like constructor (managed semantic “copy” = share underlying native)
    EngineContext(const EngineContext% other) : native_ctx_(nullptr) {
      if (other.native_ctx_ != nullptr) {
        native_ctx_ =
          new std::shared_ptr<NativeEngineContext>(*other.native_ctx_);
      }
    }

    // Destructor (deterministic)
    ~EngineContext() { this->!EngineContext(); }

    // Finalizer (fallback)
    !EngineContext() {
      if (native_ctx_ != nullptr) {
        delete native_ctx_;
        native_ctx_ = nullptr;
      }
    }

    property bool IsValid {
      bool get() {
        return native_ctx_ != nullptr && native_ctx_->get() != nullptr;
      }
    }

  internal:
    // Internal accessors for other interop code
    std::shared_ptr<NativeEngineContext>& NativeShared() {
      if (native_ctx_ == nullptr) {
        throw gcnew System::ObjectDisposedException("EngineContext");
      }
      return *native_ctx_;
    }

    /// <summary>
    /// Gets the editor module, or an empty pointer when the engine does not run.
    /// The engine is not released before the pointer is gone, so keep it for one
    /// call only, and never wait for the engine while you have it.
    /// </summary>
    std::shared_ptr<oxygen::interop::module::EditorModule> AccessEditorModule();
  };

} // namespace Oxygen::Interop

#pragma managed(pop)
