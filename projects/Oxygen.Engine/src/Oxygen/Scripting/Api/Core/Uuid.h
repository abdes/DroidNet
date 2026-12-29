//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <optional>
#include <string>

#include <Oxygen/Base/Uuid.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::uuid {

//! An identity that nothing else has. Later ones are larger. `tostring` gives
//! its text.
auto New(const Asking& now) -> Uuid;

//! The identity that a text such as `018f4a7c-7b2d-7a3c-8f01-3b7e2f9c4d10`
//! names, or nil when it names none.
auto FromString(const Asking& now, const std::string& text)
  -> std::optional<Uuid>;

} // namespace oxygen::scripting::api::uuid
