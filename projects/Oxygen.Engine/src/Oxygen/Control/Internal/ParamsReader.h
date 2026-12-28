//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

namespace oxygen::control::internal {

//! Reads the members of a request's parameters, and collects what is wrong with
//! them.
/*!
 A member that is missing or wrong reads as its fallback, or as empty. Look at
 `Errors` before you act on what was read.
*/
class ParamsReader final {
public:
  explicit ParamsReader(const nlohmann::json& params);

  [[nodiscard]] auto Text(std::string_view name, std::string fallback)
    -> std::string;
  [[nodiscard]] auto Flag(std::string_view name) -> bool;
  [[nodiscard]] auto Count(std::string_view name, uint64_t fallback)
    -> uint64_t;
  //! The member `topics`.
  [[nodiscard]] auto Topics() -> std::vector<std::string>;
  //! The member `id`, the id of another request, as text.
  [[nodiscard]] auto RequestId() -> std::string;

  //! What was wrong with the values read so far.
  [[nodiscard]] auto Errors() const noexcept -> const std::vector<std::string>&
  {
    return errors_;
  }

private:
  nlohmann::json params_;
  std::vector<std::string> errors_;
};

} // namespace oxygen::control::internal
