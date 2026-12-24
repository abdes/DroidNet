//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "Harbour.h"

#include <Oxygen/Base/TrulyGlobal.h>

using harbour::Clock;

namespace {
#ifdef TEST_NEXT_CLOCK_VERSION
constexpr auto kClockVersion = 2;
#else
constexpr auto kClockVersion = 1;
#endif
} // namespace

OXYGEN_TRULY_GLOBAL(Clock, kClockVersion)

auto Clock::Get() -> Clock&
{
  return oxygen::GetTrulySingleInstance<Clock>(kClockEntry);
}
