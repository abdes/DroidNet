//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>
#include <string>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Scene/Queries.h>
#include <Oxygen/Scripting/Api/Scene/Scene.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>

namespace oxygen::scripting::api {

auto Create(const ChangingTree& now, const Scene& /*self*/,
  const std::string& name, const std::optional<SceneNode>& parent)
  -> std::optional<SceneNode>
{
  const auto scene = now.Scene();
  if (scene == nullptr) {
    return std::nullopt;
  }
  if (!parent) {
    return scene->CreateNode(name);
  }
  auto place = *parent;
  return scene->CreateChildNode(place, name);
}

auto Destroy(const ChangingTree& now, const Scene& /*self*/, SceneNode& node)
  -> bool
{
  const auto scene = now.Scene();
  return scene != nullptr && scene->DestroyNodeHierarchy(node);
}

auto Query(const Asking& /*now*/, const Scene& /*self*/,
  const std::string& pattern) -> scene::SceneQuery
{
  return scene::SceneQuery { pattern };
}

auto GetActiveCamera(const Asking& now, const Scene& /*self*/)
  -> std::optional<SceneNode>
{
  const auto scene = now.Scene();
  return scene != nullptr ? scene->ActiveCamera() : std::nullopt;
}

auto SetActiveCamera(const Changing& now, const Scene& /*self*/,
  SceneNode& node) -> Result<void, Refusal>
{
  const auto scene = now.Scene();
  if (scene == nullptr || !scene->SetActiveCamera(node)) {
    return Err(Refusal {});
  }
  return {};
}

auto GetEnvironment(const Asking& now, const Scene& /*self*/)
  -> SceneEnvironment
{
  return SceneEnvironment { now.Scene() };
}

} // namespace oxygen::scripting::api
