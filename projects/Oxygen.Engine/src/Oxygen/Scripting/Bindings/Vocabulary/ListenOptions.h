//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>

#include <Oxygen/Core/PhaseRegistry.h>

namespace oxygen::scripting::api {

//! What a script can say about a function that listens.
struct ListenOptions {
  //! The only phase in which it is called. Without one, it hears the event
  //! whenever it comes.
  std::optional<core::PhaseId> phase;
  //! One with a larger number is called earlier.
  int priority { 0 };
};

//! What a script can say about a message that it sends.
struct SendOptions {
  //! In which phase it is heard. Without one, it is the present phase.
  std::optional<core::PhaseId> phase;
};

} // namespace oxygen::scripting::api
