//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <cstddef>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Scene/Types/NodeHandle.h>
#include <Oxygen/Vortex/Lighting/Internal/PreparedLights.h>
#include <Oxygen/Vortex/Types/LocalLight.h>

namespace oxygen::vortex::lighting::internal {

namespace {

  auto IsUnusable(const PreparedLight& light) -> bool
  {
    return light.is_active && light.error.has_value();
  }

} // namespace

auto PreparedLights::Find(const scene::NodeHandle& node) const noexcept
  -> const PreparedLight*
{
  const auto index = std::size_t { node.Index() };
  if (!node.IsValid() || index >= lights_.size()
    || lights_[index].node != node) {
    return nullptr;
  }
  return &lights_[index];
}

auto PreparedLights::Put(const PreparedLight& light) -> void
{
  const auto index = std::size_t { light.node.Index() };
  if (index >= lights_.size()) {
    lights_.resize(index + 1U);
  }
  auto& known = lights_[index];
  CHECK_F(!known.node.IsValid() || known.node == light.node,
    "the light that was on node {} is not removed yet", index);
  Replace(known, light);
}

auto PreparedLights::Remove(const scene::NodeHandle& node) -> void
{
  CHECK_F(Find(node) != nullptr, "the node has no light that was prepared");
  Replace(lights_[node.Index()], {});
}

auto PreparedLights::Replace(PreparedLight& known, const PreparedLight& light)
  -> void
{
  unusable_count_ -= IsUnusable(known) ? 1U : 0U;
  unusable_count_ += IsUnusable(light) ? 1U : 0U;
  known = light;
  revision_ = LocalLightsRevision { revision_.get() + 1U };
}

auto PreparedLights::FindUnusable() const noexcept -> const PreparedLight*
{
  if (unusable_count_ == 0U) {
    return nullptr;
  }
  return &*std::ranges::find_if(lights_, IsUnusable);
}

} // namespace oxygen::vortex::lighting::internal
