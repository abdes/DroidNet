//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Oxygen/Console/Completion.h>

namespace oxygen::console {

auto to_string(const CompletionKind value) -> const char*
{
  switch (value) {
  case CompletionKind::kCommand:
    return "Command";
  case CompletionKind::kCVar:
    return "CVar";
  }
  return "__NotSupported__";
}

} // namespace oxygen::console
