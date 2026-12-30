//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <string>
#include <variant>

#include <Oxygen/Base/Result.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::hash {

//! A hash of 64 bits, which a number of Luau cannot hold.
class Hash {
public:
  constexpr Hash() = default;
  constexpr explicit Hash(const std::uint64_t value)
    : value_(value)
  {
  }

  [[nodiscard]] constexpr auto Value() const -> std::uint64_t { return value_; }

  [[nodiscard]] constexpr auto operator==(const Hash& other) const -> bool
    = default;

private:
  std::uint64_t value_ { 0 };
};

//! What can go into a combined hash. A string is hashed first.
using Part = std::variant<Hash, double, std::string>;

//! The hash of a text. It is the same in each run, and on each machine.
auto Hash64(const Asking& now, const std::string& text) -> Hash;

//! One hash of two parts. Their order matters. A number has to be whole.
auto Combine64(const Asking& now, const Part& seed, const Part& value)
  -> Result<Hash, Mistake>;

} // namespace oxygen::scripting::api::hash
