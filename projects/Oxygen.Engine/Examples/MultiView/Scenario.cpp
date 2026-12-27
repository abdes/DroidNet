//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <utility>

#include "MultiView/Scenario.h"

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Engine/AsyncEngine.h>
#include <Oxygen/Vortex/CompositionView.h>
#include <Oxygen/Vortex/Renderer.h>

namespace oxygen::examples::multiview {

auto ScenarioServices::GetRenderer() const -> vortex::Renderer&
{
  const auto renderer = engine->GetModule<vortex::Renderer>();
  CHECK_F(renderer.has_value(), "MultiView runs without a renderer");
  return renderer->get();
}

Scenario::Scenario(ScenarioServices services)
  : services_(std::move(services))
{
}

auto HistoryOf(const ViewId view) -> vortex::CompositionView::ViewStateHandle
{
  return vortex::CompositionView::ViewStateHandle { view.get() };
}

} // namespace oxygen::examples::multiview
