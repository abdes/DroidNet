//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <span>

#include <Oxygen/Vortex/ScenePrep/ShownLods.h>
#include <Oxygen/Vortex/Types/ShapeIndex.h>

namespace oxygen::vortex::sceneprep {

auto ShownLods::StartChoice(const std::size_t shape_count)
  -> std::span<std::uint8_t>
{
  shown_.resize(shape_count);
  last_ = shown_;
  return shown_;
}

auto ShownLods::KeepLast(const ShapeIndex shape) -> void
{
  shown_.at(shape.get()) = last_.at(shape.get());
}

} // namespace oxygen::vortex::sceneprep
