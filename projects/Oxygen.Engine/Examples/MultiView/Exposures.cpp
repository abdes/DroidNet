//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "MultiView/Exposures.h"

#include <Oxygen/Core/Types/PostProcess.h>
#include <Oxygen/Scene/ExposureSettings.h>

namespace oxygen::examples::multiview {

auto FixedExposure(const float ev) -> scene::ExposureSettings
{
  auto exposure = scene::ExposureSettings {};
  exposure.key = 12.5F;
  exposure.mode = engine::ExposureMode::kManual;
  exposure.manual_ev = ev;
  return exposure;
}

auto DaylightExposure() -> scene::ExposureSettings
{
  return FixedExposure(14.5F);
}

auto AutoExposure(const float stops_per_second) -> scene::ExposureSettings
{
  auto exposure = scene::ExposureSettings {};
  exposure.key = 12.5F;
  exposure.speed_up = stops_per_second;
  exposure.speed_down = stops_per_second;
  return exposure;
}

} // namespace oxygen::examples::multiview
