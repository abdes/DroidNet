//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <Oxygen/Scripting/Bindings/Contracts/IScriptBindingPack.h>

namespace oxygen::scripting::bindings {

//! What a search has found.
struct ApiMatches {
  struct Match {
    std::string name;
    std::string type;
    //! Empty when there is none, or when there are too many matches to read it.
    std::string comment;
  };
  //! The best one first.
  std::vector<Match> shown;
  //! How many there are beside those.
  std::size_t more { 0 };
};

//! Finds a part of the script API by its name, or else by its comment.
/*!
 It reads only what the definitions are made of, and no script. A few matches
 have their whole comment.
*/
auto SearchApi(std::span<const contracts::ScriptBindingPackPtr> packs,
  std::string_view text) -> ApiMatches;

} // namespace oxygen::scripting::bindings
