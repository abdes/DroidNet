//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <optional>

#include "ComponentModules/Cargo.h"
#include "HarbourComponents.h"

#include <Oxygen/Composition/ComponentStore.h>
#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/LoadedModule.h>

using oxygen::ComponentStore;
using oxygen::composition::testing::CargoApi;
using oxygen::composition::testing::kCargoApiFunction;
using oxygen::composition::testing::Ship;
using oxygen::composition::testing::harbour::Settings;
using oxygen::testing::LoadedModule;

namespace {

auto ApiOf(const LoadedModule& module) -> const CargoApi*
{
  const auto get = module.Get<const CargoApi*()>(kCargoApiFunction);
  return get != nullptr ? get() : nullptr;
}

//! The two components have one name, and come from two modules.
NOLINT_TEST(CompositionModulesTest, ThingClonesAndDestroysWhatItHasNeverSeen)
{
  const LoadedModule module_a(OXYGEN_TEST_CARGO_A);
  const LoadedModule module_b(OXYGEN_TEST_CARGO_B);
  ASSERT_TRUE(module_a.IsLoaded() && module_b.IsLoaded());
  const auto* const a = ApiOf(module_a);
  const auto* const b = ApiOf(module_b);
  ASSERT_TRUE(a != nullptr && b != nullptr);
  {
    ComponentStore harbour;
    ComponentStore town;
    auto ship = std::make_optional<Ship>(harbour);
    ship->AddComponent<Settings>(3);
    a->load(*ship);
    b->load(*ship);
    EXPECT_EQ(a->weight(*ship), 10);
    EXPECT_EQ(b->weight(*ship), 20);

    const auto clone = ship->CloneInto(town);
    ship.reset();

    EXPECT_EQ(a->count(), 1);
    EXPECT_EQ(b->count(), 1);
    EXPECT_EQ(a->weight(*clone), 11);
    EXPECT_EQ(b->weight(*clone), 21);
    EXPECT_EQ(clone->GetComponent<Settings>().volume, 3);
  }
  EXPECT_EQ(a->count(), 0);
  EXPECT_EQ(b->count(), 0);
}

} // namespace
