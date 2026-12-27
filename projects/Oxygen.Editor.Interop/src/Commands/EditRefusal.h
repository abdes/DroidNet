//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once
#pragma managed(push, off)

#include <stdexcept>

#include <Oxygen/Scene/EditError.h>

namespace oxygen::interop::module {

  //! Reports to the editor why the engine refused the values.
  [[noreturn]] inline auto ThrowRefused(const scene::EditError& error) -> void
  {
    throw std::invalid_argument(error.field + ": " + error.message);
  }

} // namespace oxygen::interop::module

#pragma managed(pop)
