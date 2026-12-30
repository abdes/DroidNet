//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "pch_clr.h"

#pragma managed(push, off)
#include <memory>

#include <Oxygen/EditorInterface/EngineContext.h>
#include <Oxygen/Engine/AsyncEngine.h>

#include <EditorModule/EditorModule.h>

namespace {

  auto FindEditorModule(const oxygen::engine::interop::EngineContext& context)
    -> std::shared_ptr<oxygen::interop::module::EditorModule>
  {
    const auto engine = context.AccessEngine();
    if (!engine) {
      return {};
    }
    const auto module = engine->GetModule<oxygen::interop::module::EditorModule>();
    if (!module) {
      return {};
    }
    // Who has the module also has the engine that owns it.
    return { engine, &module->get() };
  }

} // namespace
#pragma managed(pop)

#pragma managed

#include <EngineContext.h>

namespace Oxygen::Interop {

  std::shared_ptr<oxygen::interop::module::EditorModule>
    EngineContext::AccessEditorModule() {
    if (!IsValid) {
      return std::shared_ptr<oxygen::interop::module::EditorModule>();
    }
    return FindEditorModule(**native_ctx_);
  }

} // namespace Oxygen::Interop
