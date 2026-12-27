//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Jolt/Jolt.h> // IWYU pragma: keep (must always be first)

#include <cstdint>
#include <ranges>
#include <sstream>
#include <vector>

#include <Jolt/Core/Memory.h>
#include <Jolt/Core/Reference.h>
#include <Jolt/Core/StreamOut.h>
#include <Jolt/Core/StreamWrapper.h>

namespace oxygen::physics::test::jolt {

// The physics module has a copy of Jolt, and so has each test program. The
// module gives only its own copy an allocator. So whoever creates an object of
// Jolt in a test calls `JPH::RegisterDefaultAllocator` before, which can be
// called any number of times.

//! New settings of Jolt, with its usual values.
template <typename Settings>
[[nodiscard]] auto MakeSettings() -> JPH::Ref<Settings>
{
  JPH::RegisterDefaultAllocator();
  return JPH::Ref<Settings> { new Settings {} };
}

template <typename T>
concept SavableSettings = requires(const T& settings, JPH::StreamOut& stream) {
  settings.SaveBinaryState(stream);
};

//! The bytes that Jolt writes for `settings`, as the cook stores them. There
//! are none when they cannot be written.
[[nodiscard]] auto SaveSettings(const SavableSettings auto& settings)
  -> std::vector<std::uint8_t>
{
  auto stream = std::ostringstream {};
  auto wrapped = JPH::StreamOutWrapper { stream };
  settings.SaveBinaryState(wrapped);
  if (wrapped.IsFailed()) {
    return {};
  }
  return stream.view() | std::ranges::to<std::vector<std::uint8_t>>();
}

} // namespace oxygen::physics::test::jolt
