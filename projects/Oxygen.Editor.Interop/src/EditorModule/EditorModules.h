//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once
#pragma managed(push, off)

#include <memory>

#include <Oxygen/EditorInterface/Api.h>

namespace oxygen::interop::module {

  class SurfaceRegistry;

  //! What the editor adds to the engine: the scene observers, the renderer with
  //! all its capabilities, and the editor's own module, which shows its views
  //! on the surfaces of `registry`.
  auto MakeEditorModules(std::shared_ptr<SurfaceRegistry> registry)
    -> oxygen::engine::interop::RegisterModules;

} // namespace oxygen::interop::module

#pragma managed(pop)
