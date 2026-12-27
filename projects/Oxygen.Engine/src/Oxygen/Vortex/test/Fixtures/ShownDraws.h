//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <vector>

#include <Oxygen/Vortex/PreparedSceneFrame.h>
#include <Oxygen/Vortex/ScenePrep/DrawBins.h>
#include <Oxygen/Vortex/ScenePrep/DrawRows.h>
#include <Oxygen/Vortex/ScenePrep/PreparedScene.h>
#include <Oxygen/Vortex/Types/DrawIndex.h>

namespace oxygen::vortex::testing {

//! The draws of a view at the LODs that it shows, in the order in which the
//! passes have them. Whether something hides them is not known here.
inline auto ShownDraws(const PreparedSceneFrame& frame)
  -> std::vector<DrawIndex>
{
  using sceneprep::DrawBin;

  auto shown = std::vector<DrawIndex> {};
  if (frame.scene == nullptr) {
    return shown;
  }
  const auto& draws = frame.scene->Draws();
  for (auto bin = 0U; bin < static_cast<unsigned>(DrawBin::kTransparent);
    ++bin) {
    for (const auto draw : draws.Bins().Draws(static_cast<DrawBin>(bin))) {
      const auto& part = draws.Rows().At(draw).part;
      if (frame.view->lods.At(part.shape) == part.lod) {
        shown.push_back(draw);
      }
    }
  }
  shown.append_range(frame.view->draws.Transparent());
  return shown;
}

} // namespace oxygen::vortex::testing
