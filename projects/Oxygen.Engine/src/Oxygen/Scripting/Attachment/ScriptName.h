//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <string>

namespace oxygen::data {
class ScriptAsset;
}

namespace oxygen::scripting {

//! What a person knows a script by: the path of its text, or else the name of
//! its asset, or else its key.
auto ScriptName(const data::ScriptAsset& script) -> std::string;

} // namespace oxygen::scripting
