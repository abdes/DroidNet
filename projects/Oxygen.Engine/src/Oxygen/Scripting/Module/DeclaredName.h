//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>

namespace oxygen::scripting {

//! For what a script declares a name.
enum class DeclaredName : std::uint8_t {
  kHeard,
  kSaid,
  kState,
};

} // namespace oxygen::scripting
