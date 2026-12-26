//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause.
//===----------------------------------------------------------------------===//

#pragma once
#pragma managed(push, off)

#include <algorithm>
#include <utility>
#include <vector>

#include <Oxygen/Core/PhaseRegistry.h>
#include <Oxygen/Scene/Types/NodeHandle.h>

#include <EditorModule/EditorCommand.h>

namespace oxygen::interop::module {

  class UpdateTransformsForNodesCommand : public EditorCommand {
  public:
    explicit UpdateTransformsForNodesCommand(
      std::vector<oxygen::scene::NodeHandle> nodes);

    void Execute(CommandContext& context) override;

  private:
    std::vector<oxygen::scene::NodeHandle> nodes_;
  };

  inline UpdateTransformsForNodesCommand::UpdateTransformsForNodesCommand(
    std::vector<oxygen::scene::NodeHandle> nodes)
    : EditorCommand(oxygen::core::PhaseId::kSceneMutation),
    nodes_(std::move(nodes)) {
  }

  inline void UpdateTransformsForNodesCommand::Execute(CommandContext& context) {
    if (!context.Scene)
      return;

    // Only the update of the scene computes places in the world.
    if (std::ranges::any_of(nodes_, [&context](const auto& handle) -> bool {
          return context.Scene->GetNode(handle).has_value();
        })) {
      context.Scene->Update();
    }
  }

} // namespace oxygen::interop::module

#pragma managed(pop)
