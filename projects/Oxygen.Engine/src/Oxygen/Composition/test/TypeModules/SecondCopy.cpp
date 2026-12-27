//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Harbour.h>

#include <Oxygen/Composition/Typed.h>

// This module is compiled with the source files of Composition in it, as a
// plugin must never be. So it has a registry of its own code.
TEST_MODULE_EXPORT auto AskSecondCopy() -> oxygen::TypeId
{
  return oxygen::composition::testing::Winch::ClassTypeId();
}
