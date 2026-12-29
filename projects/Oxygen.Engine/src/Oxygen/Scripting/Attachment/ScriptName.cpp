//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <string>

#include <Oxygen/Core/Types/AssetKey.h>
#include <Oxygen/Data/ScriptAsset.h>
#include <Oxygen/Scripting/Attachment/ScriptName.h>

namespace oxygen::scripting {

auto ScriptName(const data::ScriptAsset& script) -> std::string
{
  if (const auto path = script.TryGetExternalSourcePath(); path) {
    return std::string(*path);
  }
  if (const auto name = script.GetAssetName(); !name.empty()) {
    return std::string(name);
  }
  return data::to_string(script.GetAssetKey());
}

} // namespace oxygen::scripting
