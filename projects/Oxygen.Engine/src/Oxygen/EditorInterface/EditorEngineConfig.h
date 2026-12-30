//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Config/EngineConfig.h>
#include <Oxygen/Config/PathFinderConfig.h>
#include <Oxygen/Config/PlatformConfig.h>
#include <Oxygen/Config/RendererConfig.h>

namespace oxygen::engine::interop {

//! What the engine is started with.
/*!
 The engine has no window of its own and draws with Direct3D 12, whatever
 `platform.headless` and `engine.graphics.headless` say.
*/
struct EditorEngineConfig {
  PlatformConfig platform;
  //! Where the files of the engine and of the program are. It must name the
  //! workspace of the program.
  PathFinderConfig paths;
  EngineConfig engine;
  RendererConfig renderer;
  //! Lets other programs of this user run commands in the engine, on any free
  //! port. They find it under the name of the application.
  bool remote_control { false };
};

} // namespace oxygen::engine::interop
