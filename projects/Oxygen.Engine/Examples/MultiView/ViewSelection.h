//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string_view>
#include <vector>

#include "MultiView/Scenario.h"

namespace oxygen::examples::multiview {

//! Leaves only the view with this name, and those that it reads from.
/*!
 So a view can be compared with itself, alone and beside others. All stay when
 none has the name.
*/
auto KeepOnly(std::vector<TitledView>& views, std::string_view name) -> void;

} // namespace oxygen::examples::multiview
