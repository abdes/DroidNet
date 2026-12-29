//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <tuple>
#include <utility>
#include <vector>

#include <Oxygen/Data/GeometryAsset.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/SceneTraversal.h>
#include <Oxygen/Scene/Types/Traversal.h>
#include <Oxygen/Scripting/Api/Scene/AssetChoices.h>
#include <Oxygen/Scripting/Api/Scene/ShownNodes.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::scene {

using oxygen::scene::SceneNode;

auto NodesThatShow(const EngineAccess& engine, const SceneNode& thing)
  -> std::vector<SceneNode>
{
  auto shown = std::vector<SceneNode> {};
  const auto scene = engine.Scene();
  // A script can keep a node for longer than its scene runs.
  if (scene == nullptr || !scene->Contains(thing)) {
    return shown;
  }
  const auto collect = [&](const oxygen::scene::ConstVisitedNode& visited,
                         const bool /*dry_run*/) {
    auto node = scene->GetNode(visited.handle);
    if (node && node->GetRenderable().HasGeometry()) {
      shown.push_back(*std::move(node));
    }
    return oxygen::scene::VisitResult::kContinue;
  };
  std::ignore = scene->Traverse().TraverseHierarchy(thing, collect);
  return shown;
}

auto Dress(const EngineAccess& engine, const SceneNode& thing,
  const MaterialPtr& material) -> void
{
  for (const auto& node : NodesThatShow(engine, thing)) {
    auto renderable = node.GetRenderable();
    const auto geometry = renderable.GetGeometry();
    for (const auto& surface : geometry->Surfaces().surfaces) {
      std::ignore
        = renderable.SetMaterialOverride(surface.surface_id, material);
    }
  }
}

} // namespace oxygen::scripting::api::scene
