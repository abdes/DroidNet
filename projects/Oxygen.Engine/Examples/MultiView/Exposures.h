//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Scene/ExposureSettings.h>

namespace oxygen::examples::multiview {

//! The same in each frame, whatever is in the picture. So nothing has to
//! settle, and two pictures can be compared.
[[nodiscard]] auto FixedExposure(float ev) -> scene::ExposureSettings;

//! The fixed one for `Weather`.
[[nodiscard]] auto DaylightExposure() -> scene::ExposureSettings;

//! The view measures all of its picture. Only for a scenario that is about
//! this.
/*!
 \param stops_per_second How fast it adapts. By itself it settles at once, so
 that a step shows its result and not the way there.
*/
[[nodiscard]] auto AutoExposure(float stops_per_second = 20.0F)
  -> scene::ExposureSettings;

} // namespace oxygen::examples::multiview
