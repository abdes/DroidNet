//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>

#include <Oxygen/Base/Hash.h>
#include <Oxygen/Base/Result.h>
#include <Oxygen/Base/VariantHelpers.h>
#include <Oxygen/Scripting/Api/Core/Hash.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Mistake.h>
#include <Oxygen/Scripting/Bindings/Vocabulary/Permit.h>

namespace oxygen::scripting::api::hash {

namespace {

  auto HashText(const std::string_view text) -> std::uint64_t
  {
    return ComputeFNV1a64(text.data(), text.size());
  }

  auto Resolve(const Part& part, const std::string_view name)
    -> Result<std::uint64_t, Mistake>
  {
    using Resolved = Result<std::uint64_t, Mistake>;
    return std::visit(
      Overloads {
        [](const Hash& hash) -> Resolved { return Ok(hash.Value()); },
        [](const std::string& text) -> Resolved { return Ok(HashText(text)); },
        [name](const double number) -> Resolved {
          constexpr auto kLargestExact = 9007199254740992.0; // 2^53
          if (std::trunc(number) != number
            || std::abs(number) > kLargestExact) {
            return Err(Mistake {
              .subject = std::string(name),
              .message = "must be a whole number that Luau holds exactly",
            });
          }
          return Ok(
            static_cast<std::uint64_t>(static_cast<std::int64_t>(number)));
        },
      },
      part);
  }

} // namespace

auto Hash64(const Asking& /*now*/, const std::string& text) -> Hash
{
  return Hash { HashText(text) };
}

auto Combine64(const Asking& /*now*/, const Part& seed, const Part& value)
  -> Result<Hash, Mistake>
{
  const auto first = Resolve(seed, "seed");
  if (!first) {
    return Err(first.error());
  }
  const auto second = Resolve(value, "value");
  if (!second) {
    return Err(second.error());
  }
  auto combined = *first;
  HashCombine(combined, *second);
  return Ok(Hash { combined });
}

} // namespace oxygen::scripting::api::hash
