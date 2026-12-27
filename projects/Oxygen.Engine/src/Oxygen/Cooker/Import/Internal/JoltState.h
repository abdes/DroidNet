//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Jolt/Jolt.h> // IWYU pragma: keep (must always be first)

#include <cstddef>
#include <expected>
#include <mutex>
#include <ranges>
#include <span>
#include <sstream>
#include <string>
#include <vector>

#include <Jolt/Core/Memory.h>
#include <Jolt/Core/StreamOut.h>
#include <Jolt/Core/StreamWrapper.h>

namespace oxygen::content::import::internal {

//! Makes the copy of Jolt in this module usable: registers its default
//! allocator, once.
inline auto EnsureJoltAllocatorReady() -> void
{
  static std::once_flag once {};
  std::call_once(once, [] -> void { JPH::RegisterDefaultAllocator(); });
}

//! An object of Jolt that can write its binary state, such as a shape or the
//! settings of a joint.
template <typename T>
concept JoltStateful = requires(
  const T& object, JPH::StreamOut& stream) { object.SaveBinaryState(stream); };

//! The binary state of `object`, which the runtime restores.
/*!
 @return The bytes, or why there are none.
*/
[[nodiscard]] auto SaveJoltState(const JoltStateful auto& object)
  -> std::expected<std::vector<std::byte>, std::string>
{
  auto stream = std::ostringstream {};
  auto wrapped = JPH::StreamOutWrapper { stream };
  object.SaveBinaryState(wrapped);
  if (wrapped.IsFailed()) {
    return std::unexpected(std::string("Jolt cannot write its binary state"));
  }
  return std::as_bytes(std::span { stream.view() })
    | std::ranges::to<std::vector>();
}

} // namespace oxygen::content::import::internal
