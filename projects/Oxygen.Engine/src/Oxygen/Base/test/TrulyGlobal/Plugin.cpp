//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "Harbour.h"

using harbour::Bell;
using harbour::Clock;

#ifdef TEST_ASKS_WHILE_LOADING
namespace {
// The module is being loaded when this asks, which is what is tested.
// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
const auto* const early_clock = &Clock::Get();
} // namespace
TEST_MODULE_EXPORT auto EarlyClock() -> const void* { return early_clock; }
#endif

TEST_MODULE_EXPORT auto TheClock() -> void* { return &Clock::Get(); }
TEST_MODULE_EXPORT auto TickTheClock() -> int { return Clock::Get().Tick(); }
TEST_MODULE_EXPORT auto TheBell() -> void* { return &Bell::Get(); }
