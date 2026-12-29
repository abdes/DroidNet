//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>
#include <string>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Core/Constants.h>
#include <Oxygen/Scene/Scene.h>
#include <Oxygen/Scene/SceneNode.h>
#include <Oxygen/Scripting/Api/Scene/Nodes.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/OrNil.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Refusal.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/WhileThere.h>

namespace oxygen::scripting::api::scene {

auto IsAlive(const Asking& /*now*/, const SceneNode& self) -> bool
{
  return self.IsAlive();
}

auto GetRuntimeId(const Asking& /*now*/, const SceneNode& self)
  -> WhileThere<SceneNodeRuntimeId>
{
  return self.GetImpl().transform([&self](const auto& /*node*/) {
    return SceneNodeRuntimeId {
      .scene_id = self.GetHandle().GetSceneId(),
      .node_index = self.GetHandle().Index(),
    };
  });
}

auto GetName(const Asking& /*now*/, const SceneNode& self)
  -> WhileThere<std::string>
{
  return self.GetImpl().transform([](const auto& node) -> std::string {
    return std::string(node.get().GetName());
  });
}

auto SetName(const Changing& /*now*/, SceneNode& self, const std::string& name)
  -> bool
{
  return self.SetName(name);
}

auto GetParent(const Asking& /*now*/, SceneNode& self)
  -> std::optional<SceneNode>
{
  return self.GetParent();
}

auto SetParent(const ChangingTree& now, SceneNode& self,
  const OrNil<SceneNode>& parent, const std::optional<bool> keep_place)
  -> Result<void, Refusal>
{
  const auto scene = now.Scene();
  const auto keeps_place = keep_place.value_or(true);
  auto new_parent = parent.value;
  if (scene == nullptr) {
    return Err(Refusal {});
  }
  const bool is_done = new_parent
    ? scene->ReparentNode(self, *new_parent, keeps_place)
    : scene->MakeNodeRoot(self, keeps_place);
  if (!is_done) {
    return Err(Refusal {});
  }
  return {};
}

auto GetLocalPosition(const Asking& /*now*/, const SceneNode& self)
  -> WhileThere<Vec3>
{
  return self.GetTransform().GetLocalPosition();
}

auto SetLocalPosition(
  const Changing& /*now*/, SceneNode& self, const Vec3& position) -> bool
{
  return self.GetTransform().SetLocalPosition(position);
}

auto GetLocalRotation(const Asking& /*now*/, const SceneNode& self)
  -> WhileThere<Quat>
{
  return self.GetTransform().GetLocalRotation();
}

auto SetLocalRotation(
  const Changing& /*now*/, SceneNode& self, const Quat& rotation) -> bool
{
  return self.GetTransform().SetLocalRotation(rotation);
}

auto GetLocalScale(const Asking& /*now*/, const SceneNode& self)
  -> WhileThere<Vec3>
{
  return self.GetTransform().GetLocalScale();
}

auto SetLocalScale(const Changing& /*now*/, SceneNode& self, const Vec3& scale)
  -> bool
{
  return self.GetTransform().SetLocalScale(scale);
}

auto SetLocalTransform(const Changing& /*now*/, SceneNode& self,
  const Vec3& position, const Quat& rotation, const Vec3& scale) -> bool
{
  return self.GetTransform().SetLocalTransform(position, rotation, scale);
}

auto Teleport(const Changing& /*now*/, SceneNode& self, const Vec3& position,
  const std::optional<Quat>& rotation) -> bool
{
  auto transform = self.GetTransform();
  const auto wanted = rotation ? rotation : transform.GetLocalRotation();
  return wanted.has_value() && transform.Teleport(position, *wanted);
}

auto Translate(const Changing& /*now*/, SceneNode& self, const Vec3& offset,
  const std::optional<bool> local_space) -> bool
{
  return self.GetTransform().Translate(offset, local_space.value_or(true));
}

auto Rotate(const Changing& /*now*/, SceneNode& self, const Quat& delta,
  const std::optional<bool> local_space) -> bool
{
  return self.GetTransform().Rotate(delta, local_space.value_or(true));
}

auto ScaleBy(const Changing& /*now*/, SceneNode& self, const Vec3& factor)
  -> bool
{
  return self.GetTransform().Scale(factor);
}

auto LookAt(const Changing& /*now*/, SceneNode& self, const Vec3& target,
  const std::optional<Vec3>& up) -> bool
{
  return self.GetTransform().LookAt(target, up.value_or(space::node::Up));
}

auto GetWorldPosition(const Asking& /*now*/, const SceneNode& self)
  -> WhileThere<Vec3>
{
  return self.GetTransform().GetWorldPosition();
}

auto GetWorldRotation(const Asking& /*now*/, const SceneNode& self)
  -> WhileThere<Quat>
{
  return self.GetTransform().GetWorldRotation();
}

auto GetWorldScale(const Asking& /*now*/, const SceneNode& self)
  -> WhileThere<Vec3>
{
  return self.GetTransform().GetWorldScale();
}

} // namespace oxygen::scripting::api::scene
