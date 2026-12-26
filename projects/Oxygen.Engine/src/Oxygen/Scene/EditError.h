//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string>

#include <Oxygen/Scene/Types/NodeHandle.h>

namespace oxygen::scene {

//! Why an edit of a scene was refused. What was to be edited is as before.
struct EditError {
  std::string field;
  std::string message;
  //! The node that has already what only one node can have.
  NodeHandle conflicting_node;
};

} // namespace oxygen::scene
