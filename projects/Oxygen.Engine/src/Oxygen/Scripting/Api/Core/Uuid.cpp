//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>
#include <string>

#include <Oxygen/Base/Uuid.h>
#include <Oxygen/Scripting/Api/Core/Uuid.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::uuid {

auto New(const Asking& /*now*/) -> Uuid { return Uuid::Generate(); }

auto FromString(const Asking& /*now*/, const std::string& text)
  -> std::optional<Uuid>
{
  const auto id = Uuid::FromString(text);
  return id ? std::optional { *id } : std::nullopt;
}

} // namespace oxygen::scripting::api::uuid
