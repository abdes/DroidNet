//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string>

namespace oxygen::scripting::api {

//! Something that is wrong in the script. It stops the script.
/*!
 What the game does not have is no mistake: a function says that with `false`,
 or with an empty optional.
*/
struct Mistake {
  //! The argument or the setting that is wrong, such as `shadow.bias`.
  std::string subject;
  //! What is wrong with it, as the rest of a sentence.
  std::string message;
};

} // namespace oxygen::scripting::api
