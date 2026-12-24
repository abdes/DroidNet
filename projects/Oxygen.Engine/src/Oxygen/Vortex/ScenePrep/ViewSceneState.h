//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>

#include <Oxygen/Data/GeometryIndices.h>
#include <Oxygen/Scene/Types/NodeHandle.h>

namespace oxygen::vortex::sceneprep {

//! What one view knows about the things in the scene.
/*!
 It belongs to the view and not to the scene, because two views can look at the
 same thing in different ways.

 For now it has the level of detail that the view shows of each shape. A view
 chooses the next level from this one, so that a shape at the border between two
 levels does not flicker. Only shapes that switch between levels are in here.
 Those that a preparation of the view did not meet are forgotten at its end.
*/
class ViewSceneState {
public:
  auto BeginPreparation() -> void
  {
    ++preparation_;
    met_ = 0U;
  }
  auto EndPreparation() -> void
  {
    if (met_ < shown_.size()) {
      std::erase_if(shown_, [this](const auto& entry) -> bool {
        return entry.second.preparation != preparation_;
      });
    }
  }

  //! The level this view shows of a node. Empty when it has not shown it yet.
  [[nodiscard]] auto FindLod(const scene::NodeHandle& node) const
    -> std::optional<data::LodIndex>
  {
    const auto found = shown_.find(node);
    return found != shown_.end() ? std::optional { found->second.lod }
                                 : std::nullopt;
  }

  //! At most once for a node in each preparation.
  auto ShowLod(const scene::NodeHandle& node, const data::LodIndex lod) -> void
  {
    shown_.insert_or_assign(
      node, Shown { .lod = lod, .preparation = preparation_ });
    ++met_;
  }

private:
  struct Shown {
    data::LodIndex lod;
    std::uint64_t preparation { 0U };
  };

  std::unordered_map<scene::NodeHandle, Shown> shown_;
  std::uint64_t preparation_ { 0U };
  std::size_t met_ { 0U };
};

} // namespace oxygen::vortex::sceneprep
