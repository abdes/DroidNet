//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Vortex/ScenePrep/PreparedShapes.h>

namespace oxygen::vortex::sceneprep {

auto PreparedShapes::Find(const scene::NodeHandle& node) const noexcept
  -> const PreparedShape*
{
  const auto index = std::size_t { node.Index() };
  if (!node.IsValid() || index >= shapes_.size()
    || shapes_[index].node != node) {
    return nullptr;
  }
  return &shapes_[index];
}

auto PreparedShapes::Put(const PreparedShape& shape) -> void
{
  const auto index = std::size_t { shape.node.Index() };
  if (index >= shapes_.size()) {
    shapes_.resize(index + 1U);
  }
  auto& known = shapes_[index];
  CHECK_F(!known.node.IsValid() || known.node == shape.node,
    "the shape that was on node {} is not removed yet", index);
  known = shape;
}

auto PreparedShapes::Remove(const scene::NodeHandle& node) -> void
{
  CHECK_F(Find(node) != nullptr, "the node has no shape that was prepared");
  shapes_[node.Index()] = {};
}

auto PreparedShapes::ForgetPlace(const scene::NodeHandle& node) -> void
{
  CHECK_F(Find(node) != nullptr, "the node has no shape that was prepared");
  shapes_[node.Index()].place.reset();
}

} // namespace oxygen::vortex::sceneprep
