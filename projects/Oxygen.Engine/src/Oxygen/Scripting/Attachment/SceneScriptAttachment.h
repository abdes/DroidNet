//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/SceneIds.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/Attachment/SlotCodeProvider.h>
#include <Oxygen/Scripting/api_export.h>

namespace oxygen::content {
class IAssetLoader;
} // namespace oxygen::content

namespace oxygen::data {
struct ComposedScene;
} // namespace oxygen::data

namespace oxygen::scene {
class Scene;
} // namespace oxygen::scene

namespace oxygen::scripting {

class IScriptCompilationService;
class IScriptSourceResolver;

//! Where one attached script slot stands when Attach() returns.
struct SceneScriptSlotOutcome {
  enum class State : uint8_t {
    //! Embedded bytecode: the slot runs from the next frame.
    kReady,
    //! Source submitted to the compilation service, which marks the slot
    //! ready or failed when it finishes.
    kCompiling,
    //! The slot is in CompilationFailed; `diagnostics` says why.
    kFailed,
  };

  uint32_t node_index { 0 };
  //! Position of the slot on its node.
  uint32_t slot_index { 0 };
  data::AssetKey script;
  State state { State::kFailed };
  //! Rejected overrides (the slot still runs) and the failure, if any.
  std::vector<ScriptDiagnostic> diagnostics;
};

struct SceneScriptAttachmentResult {
  std::vector<SceneScriptSlotOutcome> slots;
};

//! Attaches the scripts of a composed scene to the nodes created for it.
/*!
 For each composed slot of one occurrence, in record order, the slot is added
 to its node with its execution order. Its effective parameters are checked
 against the script's declarations: one that is undeclared, of another type
 or asset kind, or names a node its scene does not have is rejected with a
 diagnostic and the declared default stays. A node parameter is bound to the
 node created for it in the scene that supplied the value, found through
 instance roots for a node an instance brings in. The executable comes from
 embedded bytecode at once, or from source through the compilation service. A
 slot whose script asset is missing, whose source cannot be resolved or whose
 compilation fails is left in CompilationFailed with its diagnostic; the
 rest of the scene runs.
*/
class SceneScriptAttachment final {
public:
  //! `on_late_diagnostic` may be empty; it outlives the attachment in the
  //! pending compilations.
  OXGN_SCRP_API SceneScriptAttachment(content::IAssetLoader& loader,
    const IScriptSourceResolver& resolver,
    observer_ptr<IScriptCompilationService> compiler,
    LateScriptDiagnosticHandler on_late_diagnostic = {});
  OXGN_SCRP_API ~SceneScriptAttachment() = default;

  OXYGEN_MAKE_NON_COPYABLE(SceneScriptAttachment)
  OXYGEN_MAKE_NON_MOVABLE(SceneScriptAttachment)

  //! Attach the slots of occurrence `occurrence` of `composed`;
  //! `nodes[o][i]` is the node created for node index i of occurrence o, and
  //! `requester_nodes[i]` the node a value the requester of an instance
  //! composition supplies (`data::kRequester`) names by index i.
  OXGN_SCRP_NDAPI auto Attach(const data::ComposedScene& composed,
    std::size_t occurrence,
    std::span<const std::vector<scene::SceneNode>> nodes,
    std::span<const scene::SceneNode> requester_nodes = {}) const
    -> SceneScriptAttachmentResult;

  //! Applies parameter `key` of slot `slot_id` of node `node_index` of
  //! occurrence `occurrence` again, after a change of it: the attached slot
  //! takes the composed slot's effective value, checked and bound as Attach()
  //! does, or its declared default when the composed slot has none. The
  //! result holds the slot's outcome; none when the node has no such slot.
  OXGN_SCRP_NDAPI auto ApplyParameter(const data::ComposedScene& composed,
    std::size_t occurrence,
    std::span<const std::vector<scene::SceneNode>> nodes,
    std::span<const scene::SceneNode> requester_nodes, uint32_t node_index,
    const data::ScriptSlotId& slot_id, std::string_view key) const
    -> SceneScriptAttachmentResult;

private:
  observer_ptr<content::IAssetLoader> loader_;
  SlotCodeProvider code_;
};

//! Whether a script of the scene is still being compiled. One that has failed
//! is not: nobody has to wait for it.
/*!
 A scene that plays before that begins differently on each machine: a script
 would start in the tick in which its code happens to be there.
*/
OXGN_SCRP_NDAPI auto HasScriptsInCompilation(const scene::Scene& scene) -> bool;

} // namespace oxygen::scripting
