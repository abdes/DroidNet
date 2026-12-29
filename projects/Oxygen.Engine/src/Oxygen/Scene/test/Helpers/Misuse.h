//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <Oxygen/Testing/GTest.h>

namespace oxygen::scene::testing {

//! Checks a call that is a mistake of the caller. It ends a debug build, and
//! says \p message. In a release it is refused: \p call returns false.
template <typename Call>
auto ExpectMisuse(const Call& call, [[maybe_unused]] const char* message)
  -> void
{
#ifndef NDEBUG
  EXPECT_DEATH(static_cast<void>(call()), message);
#else
  EXPECT_FALSE(call());
#endif
}

} // namespace oxygen::scene::testing
