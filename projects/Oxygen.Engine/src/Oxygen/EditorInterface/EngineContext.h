//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/EditorInterface/EditorEngineConfig.h>
#include <Oxygen/EditorInterface/api_export.h>

namespace oxygen {
class AsyncEngine;
} // namespace oxygen

namespace oxygen::engine::interop {

//! One run of the engine: what it is started with, how it is stopped, and the
//! engine itself while it runs.
/*!
 The thread that calls `RunEngine` creates and releases the engine. Every other
 thread reaches it with `AccessEngine` only.
*/
class EngineContext {
public:
  //! What the functions of this interface know about the run.
  struct State;

  OXGN_EI_API explicit EngineContext(EditorEngineConfig config);
  OXGN_EI_API ~EngineContext();

  OXYGEN_MAKE_NON_COPYABLE(EngineContext)
  OXYGEN_MAKE_NON_MOVABLE(EngineContext)

  //! Returns the engine, or null when it does not run.
  /*!
   The engine is not released before the returned pointer is gone. So keep it
   for one call only, and never wait for the engine while you have it.
  */
  OXGN_EI_NDAPI auto AccessEngine() const -> std::shared_ptr<AsyncEngine>;

  [[nodiscard]] auto GetState() const noexcept -> State& { return *state_; }

private:
  std::unique_ptr<State> state_;
};

} // namespace oxygen::engine::interop
