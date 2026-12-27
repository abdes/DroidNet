//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <string>

#include <Oxygen/Core/Types/ByteUnits.h>
#include <Oxygen/Core/Types/View.h>
#include <Oxygen/Vortex/Types/LightingIndices.h>

namespace oxygen::vortex {

enum class LightingPreparationError : std::uint8_t {
  kInvalidInput,
  kUnrepresentable,
  kAllocationFailed,
  kGenerationMismatch,
  kMissingShadow,
  kMissingBrdfData,
  kBudgetExceeded,
};

enum class LightingSelectionFamily : std::uint8_t {
  kNone,
  kDirectional,
  kLocal,
};

//! A failed preparation never authorizes a partially populated light package.
struct LightingPreparationFailure {
  LightingPreparationError error { LightingPreparationError::kInvalidInput };
  LightingSelectionFamily family { LightingSelectionFamily::kNone };
  //! Of a directional light.
  LightSelectionIndex selection_index { kInvalidLightSelectionIndex };
  //! Of a point or spot light, and the name of its node.
  LocalLightIndex local_light_index { kInvalidLocalLightIndex };
  std::string light_name;
  ViewId view_id { kInvalidViewId };
  SizeBytes requested_bytes { 0U };
  SizeBytes available_bytes { 0U };
};

} // namespace oxygen::vortex
