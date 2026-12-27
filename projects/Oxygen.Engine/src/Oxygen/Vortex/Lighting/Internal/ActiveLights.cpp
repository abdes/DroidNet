//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <utility>

#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Vortex/Lighting/Internal/ActiveLights.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>

namespace oxygen::vortex::lighting::internal {

ActiveLights::ActiveLights(const observer_ptr<Graphics> gfx)
  : on_gpu_(gfx, "LightingService.ActiveLights")
{
}

ActiveLights::~ActiveLights() = default;

auto ActiveLights::Set(const LocalLightIndex light, const bool is_active)
  -> void
{
  const auto index = std::size_t { light.get() };
  if (index >= slots_.size()) {
    slots_.resize(index + 1U, kNoSlot);
  }
  if ((slots_.at(index) != kNoSlot) == is_active) {
    return;
  }
  if (is_active) {
    slots_.at(index) = list_.Add(light);
    return;
  }
  const auto slot = std::exchange(slots_.at(index), kNoSlot);
  if (const auto moved = list_.Remove(slot)) {
    slots_.at(moved->get()) = slot;
  }
}

} // namespace oxygen::vortex::lighting::internal
