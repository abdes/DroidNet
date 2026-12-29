//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>
#include <string>
#include <utility>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scene/Types/Flags.h>
#include <Oxygen/Scripting/Api/Core/Events.h>
#include <Oxygen/Scripting/Api/Scene/AssetChoices.h>
#include <Oxygen/Scripting/Api/Scene/ListeningTo.h>
#include <Oxygen/Scripting/Api/Scene/Queries.h>
#include <Oxygen/Scripting/Api/Scene/Scene.h>
#include <Oxygen/Scripting/Api/Scene/ShownNodes.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Callback.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/ListenOptions.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>

namespace oxygen::scripting::api {

namespace {

  //! What settings name, once everything in them has been found.
  struct Look {
    scene::GeometryPtr geometry;
    scene::MaterialPtr material;
  };

  auto About(const char* const setting, Mistake mistake) -> Mistake
  {
    mistake.subject = setting;
    return mistake;
  }

  //! Finds the assets before anything is made, so that a mistake makes nothing.
  auto FindLook(const EngineAccess& engine, const scene::NodeSettings& settings)
    -> Result<Look, Mistake>
  {
    auto look = Look {};
    if (settings.geometry) {
      auto found = scene::FindGeometry(engine, *settings.geometry);
      if (!found) {
        return Err(About("geometry", std::move(found).error()));
      }
      look.geometry = *std::move(found);
    }
    if (settings.material) {
      auto found = scene::FindMaterial(engine, *settings.material);
      if (!found) {
        return Err(About("material", std::move(found).error()));
      }
      look.material = *std::move(found);
    }
    return Ok(std::move(look));
  }

  auto Place(SceneNode& node, const scene::NodeSettings& settings) -> void
  {
    auto transform = node.GetTransform();
    if (settings.local_position) {
      transform.SetLocalPosition(*settings.local_position);
    }
    if (settings.local_rotation) {
      transform.SetLocalRotation(*settings.local_rotation);
    }
    if (settings.local_scale) {
      transform.SetLocalScale(*settings.local_scale);
    }
  }

  //! Gives a new node what its settings name.
  auto Apply(const EngineAccess& engine, SceneNode& node, const Look& look,
    const scene::NodeSettings& settings) -> void
  {
    Place(node, settings);
    if (look.geometry != nullptr) {
      node.GetRenderable().SetGeometry(look.geometry);
    }
    if (look.material != nullptr) {
      scene::Dress(engine, node, look.material);
    }
    if (settings.visible) {
      node.GetFlags().SetLocalValue(
        oxygen::scene::SceneNodeFlags::kVisible, *settings.visible);
    }
  }

} // namespace

auto Create(const ChangingTree& now, const Scene& /*self*/,
  const std::string& name, const std::optional<scene::NodeSettings>& settings)
  -> Result<std::optional<SceneNode>, Mistake>
{
  const auto wanted = settings.value_or(scene::NodeSettings {});
  if (wanted.material && !wanted.geometry) {
    return Err(Mistake {
      .subject = "material",
      .message = "needs a geometry that wears it",
    });
  }
  const auto look = FindLook(now, wanted);
  if (!look) {
    return Err(look.error());
  }
  const auto scene = now.Scene();
  if (scene == nullptr) {
    return Ok(std::optional<SceneNode> {});
  }
  auto parent = wanted.parent;
  auto made = parent ? scene->CreateChildNode(*parent, name)
                     : std::optional { scene->CreateNode(name) };
  if (made) {
    Apply(now, *made, *look, wanted);
  }
  return Ok(std::move(made));
}

auto Copy(const ChangingTree& now, const Scene& /*self*/, const SceneNode& node,
  const std::optional<scene::CopySettings>& settings)
  -> Result<std::optional<SceneNode>, Mistake>
{
  const auto wanted = settings.value_or(scene::CopySettings {});
  const auto look = FindLook(now, wanted.node);
  if (!look) {
    return Err(look.error());
  }
  const auto scene = now.Scene();
  if (scene == nullptr || !scene->Contains(node)) {
    return Ok(std::optional<SceneNode> {});
  }
  auto original = node;
  auto parent = wanted.node.parent ? wanted.node.parent : original.GetParent();
  const auto name = wanted.name.value_or(original.GetName());
  auto made = std::optional<SceneNode> {};
  if (!parent) {
    made = scene->CreateHierarchyFrom(original, name);
  } else if (scene->Contains(*parent)) {
    made = scene->CreateChildHierarchyFrom(*parent, original, name);
  }
  if (made) {
    Apply(now, *made, *look, wanted.node);
  }
  return Ok(std::move(made));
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

auto On(const Asking& now, const Scene& /*self*/, const std::string& message,
  const MessageCallback& callback, const std::optional<ListenOptions>& options)
  -> Result<events::EventConnection, Mistake>
{
  return scene::Listen(
    now, { .name = message }, callback.Index(), options, false);
}

auto Once(const Asking& now, const Scene& /*self*/, const std::string& message,
  const MessageCallback& callback, const std::optional<ListenOptions>& options)
  -> Result<events::EventConnection, Mistake>
{
  return scene::Listen(
    now, { .name = message }, callback.Index(), options, true);
}

} // namespace oxygen::scripting::api
