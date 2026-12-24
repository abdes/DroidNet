//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <Oxygen/Base/TrulyGlobal.h>
#include <Oxygen/Composition/ComponentPoolRegistry.h>

using oxygen::ComponentPoolRegistry;
using oxygen::OtherCopies;

OXYGEN_TRULY_GLOBAL(ComponentPoolRegistry, 1)

auto ComponentPoolRegistry::Get() -> ComponentPoolRegistry&
{
  return oxygen::GetTrulySingleInstance<ComponentPoolRegistry>(
    kComponentPoolRegistryEntry, OtherCopies::kRefuse);
}
