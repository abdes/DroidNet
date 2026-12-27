//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

//! What the descriptor encoders share.
namespace oxygen::data::internal {

//! Appends `part` to `bytes`.
inline auto AppendBytes(
  std::vector<std::byte>& bytes, const std::span<const std::byte> part) -> void
{
  bytes.insert(bytes.end(), part.begin(), part.end());
}

//! Appends the packed records `records` to `bytes`.
template <typename Record>
auto AppendRecords(
  std::vector<std::byte>& bytes, const std::span<const Record> records) -> void
{
  AppendBytes(bytes, std::as_bytes(records));
}

//! Appends the packed record `record` to `bytes`.
template <typename Record>
auto AppendRecord(std::vector<std::byte>& bytes, const Record& record) -> void
{
  AppendBytes(bytes, std::as_bytes(std::span { &record, 1U }));
}

//! `value` as the 32-bit field a descriptor records it in.
/*!
 @throw std::length_error When the field cannot hold it; `what` names it.
*/
[[nodiscard]] inline auto ToField32(
  const uint64_t value, const std::string_view what) -> uint32_t
{
  if (value > std::numeric_limits<uint32_t>::max()) {
    throw std::length_error(
      std::string(what) + " exceeds the format's 32-bit limit");
  }
  return static_cast<uint32_t>(value);
}

} // namespace oxygen::data::internal
