//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include "Harbour.h"

#include <Oxygen/Base/TrulyGlobal.h>

using harbour::Bell;
using oxygen::OtherCopies;

OXYGEN_TRULY_GLOBAL(Bell, 1)

auto Bell::Get() -> Bell&
{
#ifdef TEST_ONLY_ONE_BELL
  return oxygen::GetTrulySingleInstance<Bell>(kBellEntry, OtherCopies::kRefuse);
#else
  return oxygen::GetTrulySingleInstance<Bell>(kBellEntry, OtherCopies::kJoin);
#endif
}
