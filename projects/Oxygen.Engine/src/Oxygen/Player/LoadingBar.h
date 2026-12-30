//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

namespace oxygen::player {

//! Shows how far the next level is, from 0 to 1, over the lower edge of the
//! picture. Call it inside an ImGui frame.
auto DrawLoadingBar(float progress) -> void;

} // namespace oxygen::player
