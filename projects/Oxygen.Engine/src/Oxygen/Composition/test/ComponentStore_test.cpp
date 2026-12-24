//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <thread>
#include <utility>

#include "HarbourComponents.h"

#include <Oxygen/Base/ReadingDomain.h>
#include <Oxygen/Base/ResourceTable.h>
#include <Oxygen/Composition/ComponentHome.h>
#include <Oxygen/Composition/ComponentStore.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::ComponentStore;
using oxygen::ReadingDomain;
using oxygen::ReadingScope;
using oxygen::ResourceTable;
using oxygen::ThingNumber;
using oxygen::composition::ComponentHome;
using oxygen::composition::ComponentTypeOf;

namespace {

using namespace oxygen::composition::testing::harbour; // NOLINT

using Lamps = std::multimap<std::uint32_t, const Lamp*>;

auto LampsOf(ComponentStore& store) -> Lamps
{
  Lamps lamps;
  store.ForEach<Lamp>(ReadingScope(store.Readers()),
    [&](const ThingNumber& thing, const Lamp& lamp) -> void {
      lamps.emplace(thing.Index(), &lamp);
    });
  return lamps;
}

auto MakeCrane(ComponentStore& store, const std::uint32_t number)
  -> std::unique_ptr<Crane>
{
  auto crane = std::make_unique<Crane>(store, ThingNumber(number));
  crane->AddComponent<Transform>();
  return crane;
}

NOLINT_TEST(ComponentStoreTest, ListHasEachThingWithItsLampAndNoOthers)
{
  ComponentStore harbour;
  ComponentStore town;
  const auto crane = MakeCrane(harbour, 1);
  const auto quay = MakeCrane(harbour, 2);
  const auto crate = MakeCrane(harbour, 3);
  const auto house = MakeCrane(town, 1);
  const auto& on_crane = crane->AddComponent<Lamp>();
  const auto& on_quay = quay->AddComponent<Lamp>();
  const auto& on_house = house->AddComponent<Lamp>();

  EXPECT_EQ(LampsOf(harbour), (Lamps { { 1, &on_crane }, { 2, &on_quay } }));
  EXPECT_EQ(LampsOf(town), (Lamps { { 1, &on_house } }));
}

NOLINT_TEST(ComponentStoreTest, ListIsRightAfterEachChange)
{
  ComponentStore store;
  EXPECT_TRUE(LampsOf(store).empty());
  auto crane = MakeCrane(store, 1);
  crane->AddComponent<Lamp>();

  const auto& replaced = crane->ReplaceComponent<Lamp>();
  EXPECT_EQ(LampsOf(store), (Lamps { { 1, &replaced } }));

  const auto clone = crane->CloneInto(store, ThingNumber(2));
  const auto& cloned = clone->GetComponent<Lamp>();
  EXPECT_EQ(LampsOf(store), (Lamps { { 1, &replaced }, { 2, &cloned } }));

  Crane moved(std::move(*crane));
  EXPECT_EQ(LampsOf(store).size(), 2U);
  moved.RemoveComponent<Lamp>();
  EXPECT_EQ(LampsOf(store), (Lamps { { 2, &cloned } }));
}

//! Whoever holds a removed thing still has all of it, and nobody finds it.
NOLINT_TEST(ComponentStoreTest, RemovedThingLeavesTheListsAtOnce)
{
  ComponentStore store;
  ResourceTable<Crane> cranes(1, 0, store.Readers());
  const auto number
    = cranes.EmplaceWith([&](const ThingNumber& its_number) -> Crane {
        return Crane(store, its_number);
      });
  auto& crane = *cranes.FindExclusive(number);
  crane.AddComponent<Transform>(4);
  crane.AddComponent<Lamp>();
  {
    const auto held = cranes.Hold(number);
    ASSERT_EQ(LampsOf(store).size(), 1U);

    cranes.Erase(number);

    EXPECT_TRUE(LampsOf(store).empty());
    EXPECT_EQ(held->GetComponent<Lamp>().place->x, 4);
    held->ReplaceComponent<Lamp>();
    EXPECT_TRUE(LampsOf(store).empty());
  }
  store.Readers().Collect();
  EXPECT_EQ(store.TableOf<Lamp>().Components().Size(), 0U);
}

//! What was moved away leaves neither its number nor its rows behind.
NOLINT_TEST(ComponentStoreTest, ThingThatWasMovedAwayIsNoLongerListed)
{
  ComponentStore store;
  // NOLINTBEGIN(bugprone-use-after-move): it is tested here.
  const auto use_again = [](Crane& crane) -> void {
    crane.AddComponent<Transform>();
    crane.AddComponent<Settings>();
    EXPECT_NO_THROW(crane.RemoveComponent<Settings>());
    crane.AddComponent<Lamp>();
  };
  auto crane = MakeCrane(store, 1);
  const auto& lamp = crane->AddComponent<Lamp>();
  const Lamps only_lamp { { 1, &lamp } };

  Crane second(std::move(*crane));
  use_again(*crane);
  EXPECT_EQ(LampsOf(store), only_lamp);

  Crane third(store);
  third = std::move(second);
  use_again(second);
  EXPECT_EQ(LampsOf(store), only_lamp);
  // NOLINTEND(bugprone-use-after-move)
}

NOLINT_TEST(ComponentStoreTest, SharedLampIsListedWithEachThing)
{
  ComponentStore store;
  auto crane = MakeCrane(store, 1);
  const auto& lamp = crane->AddComponent<Lamp>();
  Crane quay(store, ThingNumber(2));
  quay.ShareComponent<Transform>(*crane);
  quay.ShareComponent<Lamp>(*crane);

  EXPECT_EQ(LampsOf(store), (Lamps { { 1, &lamp }, { 2, &lamp } }));
  EXPECT_EQ(store.TableOf<Lamp>().Components().Size(), 1U);

  crane.reset();
  EXPECT_EQ(LampsOf(store), (Lamps { { 2, &lamp } }));
}

NOLINT_TEST(ComponentStoreTest, ThingWithoutANumberIsInNoList)
{
  ComponentStore store;
  const auto crane = MakeCrane(store, 1);
  crane->AddComponent<Lamp>();
  const Crane copy(*crane); // NOLINT(*-unnecessary-copy-initialization)

  EXPECT_TRUE(copy.HasComponent<Lamp>());
  EXPECT_EQ(LampsOf(store).size(), 1U);
}

NOLINT_TEST(ComponentStoreTest, TableHasTheComponentsOfItsStore)
{
  ComponentStore store;
  ComponentStore other;
  const auto crane = MakeCrane(store, 1);
  const auto quay = MakeCrane(store, 2);
  const auto house = MakeCrane(other, 1);
  crane->GetComponent<Transform>().x = 10;
  quay->GetComponent<Transform>().x = 20;

  int sum { 0 };
  store.TableOf<Transform>().Components().ForEach(ReadingScope(store.Readers()),
    [&](Transform& transform) -> void { sum += ++transform.x; });

  EXPECT_EQ(sum, 32);
  EXPECT_EQ(crane->GetComponent<Transform>().x, 11);
  EXPECT_EQ(house->GetComponent<Transform>().x, 0);
}

NOLINT_TEST(ComponentStoreTest, TableThatCouldNotBeMadeIsMadeLater)
{
  ComponentStore store;
  auto failing = ComponentTypeOf<Transform>();
  failing.make_table = [](ReadingDomain&) -> std::unique_ptr<ComponentHome> {
    throw std::runtime_error("no table");
  };
  EXPECT_THROW(static_cast<void>(store.HomeOf(failing)), std::runtime_error);

  const auto crane = MakeCrane(store, 1);

  EXPECT_EQ(store.TableOf<Transform>().Components().Size(), 1U);
}

//! From the list to the lamp, and from there to its place.
NOLINT_TEST(ComponentStoreTest, OneScopeIsGoodForAllThatIsInTheStore)
{
  const int before = Counted::Count();
  ComponentStore store;
  auto crane = MakeCrane(store, 1);
  crane->AddComponent<Lamp>(5);
  crane->AddComponent<Settings>(6);
  {
    const ReadingScope scope(store.Readers());
    const auto* const settings = crane->FindComponent<Settings>(scope);
    store.ForEach<Lamp>(
      scope, [&](const ThingNumber& /*thing*/, const Lamp& lamp) -> void {
        crane.reset();
        EXPECT_EQ(lamp.strength, 5);
        EXPECT_EQ(lamp.place->x, 0);
        EXPECT_EQ(settings->volume, 6);
      });
    EXPECT_EQ(Counted::Count(), before + 3);
  }
  store.Readers().Collect();
  EXPECT_EQ(Counted::Count(), before);
}

NOLINT_TEST(ComponentStoreTest, StoreThatEndsLeavesTheOthersAsTheyWere)
{
  const int before = Counted::Count();
  ComponentStore town;
  const auto house = MakeCrane(town, 1);
  auto harbour = std::make_optional<ComponentStore>();
  auto crane = MakeCrane(*harbour, 1);
  crane->AddComponent<Lamp>();
  EXPECT_EQ(Counted::Count(), before + 3);

  crane.reset();
  harbour.reset();

  EXPECT_EQ(Counted::Count(), before + 1);
  EXPECT_TRUE(house->HasComponent<Transform>());
}

NOLINT_TEST(ComponentStoreTest, ThingsThatBelongToNobodyAreInTheOneOfTheProcess)
{
  const Crane crane;
  EXPECT_EQ(&crane.GetComponentStore(), &ComponentStore::OfProcess());
}

NOLINT_TEST(ComponentStoreTest, WorkersMayLookIntoAStoreOfAnotherThread)
{
  ComponentStore store;
  store.BelongsTo(std::this_thread::get_id());
  const auto crane = MakeCrane(store, 1);

  std::thread([&] -> void {
    EXPECT_TRUE(crane->HasComponent<Transform>());
    const ReadingScope scope(store.Readers());
    EXPECT_NE(crane->FindComponent<Transform>(scope), nullptr);
  }).join();
}

#ifndef NDEBUG
NOLINT_TEST(ComponentStoreDeathTest, ChangeOnAnotherThreadStopsTheProgram)
{
  NOLINT_EXPECT_DEATH(
    {
      ComponentStore store;
      store.BelongsTo(std::this_thread::get_id());
      auto crane = MakeCrane(store, 1);
      std::thread([&] -> void { crane->RemoveComponent<Transform>(); }).join();
    },
    "belong to thread");
}

NOLINT_TEST(ComponentStoreDeathTest, EndBeforeItsThingsStopsTheProgram)
{
  NOLINT_EXPECT_DEATH(
    {
      auto store = std::make_optional<ComponentStore>();
      const auto crane = MakeCrane(*store, 1);
      store.reset();
    },
    "ends before the things");
}
#endif

} // namespace
