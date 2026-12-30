//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <span>
#include <string_view>

#include <Oxygen/Scripting/Analysis/api_export.h>

namespace oxygen::scripting {

//! The one of \p known that somebody may have meant who wrote \p wrong. Empty
//! when none is like it.
OXGN_SCAN_NDAPI auto FindSimilarName(std::string_view wrong,
  std::span<const std::string_view> known) -> std::string_view;

} // namespace oxygen::scripting
