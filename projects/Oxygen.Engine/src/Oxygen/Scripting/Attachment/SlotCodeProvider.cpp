//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <fmt/format.h>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Content/IAssetLoader.h>
#include <Oxygen/Data/AssetReferences.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Data/ScriptResource.h>
#include <Oxygen/Engine/Scripting/IScriptCompilationService.h>
#include <Oxygen/Engine/Scripting/ScriptBytecodeBlob.h>
#include <Oxygen/Engine/Scripting/ScriptSourceBlob.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Analysis/ScriptDiagnostic.h>
#include <Oxygen/Scripting/Attachment/SlotCodeProvider.h>
#include <Oxygen/Scripting/Compilers/ScriptCompileKey.h>
#include <Oxygen/Scripting/Execution/CompiledScriptExecutable.h>
#include <Oxygen/Scripting/IScriptSourceResolver.h>

namespace oxygen::scripting {

namespace {
  using Slot = SlotCodeProvider::Slot;

  auto MakeExecutable(std::shared_ptr<const ScriptBytecodeBlob> bytecode)
    -> std::shared_ptr<const CompiledScriptExecutable>
  {
    return std::make_shared<const CompiledScriptExecutable>(
      std::move(bytecode));
  }

  auto PositionOf(const scene::SceneNode& node, const Slot& slot)
    -> std::uint32_t
  {
    const auto slots = node.GetScripting().Slots();
    return static_cast<std::uint32_t>(std::distance(
      slots.begin(), std::ranges::find(slots, slot.Id(), &Slot::Id)));
  }

  //! The resource of a script. It is in memory while the script is held.
  auto ReadResource(content::IAssetLoader& loader,
    const data::ScriptAsset& script, const data::ResourceReferenceIndex index)
    -> std::shared_ptr<const data::ScriptResource>
  {
    const auto key = loader.MakeScriptResourceKeyForAsset(script, index);
    return key ? loader.GetScriptResource(*key) : nullptr;
  }

  auto Summarize(const std::vector<ScriptDiagnostic>& diagnostics)
    -> std::string
  {
    auto summary = std::string {};
    for (const auto& diagnostic : diagnostics) {
      if (!summary.empty()) {
        summary += '\n';
      }
      summary += FormatSummary(diagnostic);
    }
    return summary;
  }

  //! What the service calls when it has finished. Both share one copy of the
  //! slot.
  auto MakeCallbacks(const scene::SceneNode& node, const Slot& slot,
    LateScriptDiagnosticHandler on_late_diagnostic)
    -> IScriptCompilationService::SlotAcquireCallbacks
  {
    const auto shared_slot = std::make_shared<const Slot>(slot);
    return {
      .on_ready
      = [node = node, slot = shared_slot](
          std::shared_ptr<const ScriptBytecodeBlob> bytecode) mutable -> void {
        if (node.IsAlive()) {
          (void)node.GetScripting().MarkSlotReady(
            *slot, MakeExecutable(std::move(bytecode)));
        }
      },
      .on_failed
      = [node = node, slot = shared_slot, slot_index = PositionOf(node, slot),
          on_late_diagnostic = std::move(on_late_diagnostic)](
          const std::vector<ScriptDiagnostic>& diagnostics) mutable -> void {
        if (!node.IsAlive()) {
          return;
        }
        if (on_late_diagnostic) {
          for (auto diagnostic : diagnostics) {
            if (!diagnostic.slot.has_value()) {
              diagnostic.slot = SlotContext {
                .node = std::string(node.GetName()),
                .slot_index = slot_index,
                .hook = "compile",
              };
            }
            on_late_diagnostic(diagnostic);
          }
        }
        (void)node.GetScripting().MarkSlotCompilationFailed(
          *slot, Summarize(diagnostics));
      },
    };
  }

} // namespace

SlotCodeProvider::SlotCodeProvider(content::IAssetLoader& loader,
  const IScriptSourceResolver& resolver,
  const observer_ptr<IScriptCompilationService> compiler,
  LateScriptDiagnosticHandler on_late_diagnostic)
  : loader_(&loader)
  , resolver_(&resolver)
  , compiler_(compiler)
  , on_late_diagnostic_(std::move(on_late_diagnostic))
{
}

auto SlotCodeProvider::Provide(const scene::SceneNode& node, const Slot& slot,
  const std::shared_ptr<const data::ScriptAsset>& script, const When when) const
  -> Result<Provided, std::string>
{
  auto resolved = resolver_->Resolve(IScriptSourceResolver::ResolveRequest {
    .asset = *script,
    .load_script_resource
    = [loader = loader_, script](const data::ResourceReferenceIndex index)
      -> std::shared_ptr<const data::ScriptResource> {
      return ReadResource(*loader, *script, index);
    },
    .map_resource_origin
    = [loader = loader_, script](const data::ResourceReferenceIndex index)
      -> std::optional<ScriptBlobOrigin> {
      return ReadResource(*loader, *script, index) != nullptr
        ? std::optional { ScriptBlobOrigin::kEmbeddedResource }
        : std::nullopt;
    },
  });
  if (!resolved.ok || !resolved.blob.has_value()) {
    const auto external = script->TryGetExternalSourcePath();
    return Err(fmt::format("the script source could not be resolved: {}{}",
      resolved.error_message,
      external.has_value() ? fmt::format(" (external source '{}')", *external)
                           : std::string {}));
  }

  auto blob = std::move(*resolved.blob);
  if (auto* bytecode = std::get_if<ScriptBytecodeBlob>(&blob)) {
    if (bytecode->Size() == 0) {
      return Err(std::string("the script bytecode is empty"));
    }
    (void)node.GetScripting().MarkSlotReady(slot,
      MakeExecutable(
        std::make_shared<const ScriptBytecodeBlob>(std::move(*bytecode))));
    return Ok(Provided::kReady);
  }

  auto source = std::get<ScriptSourceBlob>(std::move(blob));
  if (source.Size() == 0) {
    return Err(std::string("the script source is empty"));
  }
  if (compiler_ == nullptr) {
    return Err(std::string("no script compilation service is available"));
  }
  const auto compile_key = ComputeScriptCompileKey(
    script->GetAssetKey(), source, compiler_->CompileMode());
  auto request = IScriptCompilationService::Request {
    .compile_key = compile_key,
    .source = std::move(source),
    .compile_mode = compiler_->CompileMode(),
  };
  auto callbacks = MakeCallbacks(node, slot, on_late_diagnostic_);
  if (when == When::kInTheBackground) {
    (void)compiler_->AcquireForSlot(std::move(request), std::move(callbacks));
    return Ok(Provided::kCompiling);
  }

  const auto result = compiler_->CompileNow(std::move(request));
  if (!result.success || !result.HasBytecode()) {
    callbacks.on_failed(result.diagnostics);
    return Ok(Provided::kFailed);
  }
  callbacks.on_ready(result.bytecode);
  return Ok(Provided::kReady);
}

} // namespace oxygen::scripting
