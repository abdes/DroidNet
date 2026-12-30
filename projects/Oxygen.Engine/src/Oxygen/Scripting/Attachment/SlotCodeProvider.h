//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/api_export.h>

namespace oxygen::content {
class IAssetLoader;
} // namespace oxygen::content

namespace oxygen::scripting {

class IScriptCompilationService;
class IScriptSourceResolver;

//! Receives the diagnostics of a slot whose code was still being compiled when
//! it was asked for. Called on the thread that completes compilations.
using LateScriptDiagnosticHandler
  = std::function<void(const ScriptDiagnostic&)>;

//! Gives script slots their code: that of a scene, and those that are added
//! while it runs.
/*!
 Bytecode makes the slot ready at once. A text goes to the compilation service.
 While a scene is loaded, that works in the background, and makes the slot ready
 or failed when it has finished. It touches the node only while this one lives.
 In a game that runs, the code is there before the call returns. Otherwise the
 script would begin with another tick on a slower machine.
*/
class SlotCodeProvider final {
public:
  using Slot = scene::SceneNode::Scripting::Slot;

  enum class When : std::uint8_t {
    kInTheBackground,
    kNow,
  };

  enum class Provided : std::uint8_t {
    kReady,
    kCompiling,
    kFailed, //!< The slot says why.
  };

  //! `compiler` may be null. Then only bytecode can be had.
  OXGN_SCRP_API SlotCodeProvider(content::IAssetLoader& loader,
    const IScriptSourceResolver& resolver,
    observer_ptr<IScriptCompilationService> compiler,
    LateScriptDiagnosticHandler on_late_diagnostic);

  //! Gives a slot of the node the code of its script. Otherwise says why there
  //! is none, and leaves the slot as it is.
  OXGN_SCRP_NDAPI auto Provide(const scene::SceneNode& node, const Slot& slot,
    const std::shared_ptr<const data::ScriptAsset>& script, When when) const
    -> Result<Provided, std::string>;

private:
  observer_ptr<content::IAssetLoader> loader_;
  observer_ptr<const IScriptSourceResolver> resolver_;
  observer_ptr<IScriptCompilationService> compiler_;
  LateScriptDiagnosticHandler on_late_diagnostic_;
};

} // namespace oxygen::scripting
