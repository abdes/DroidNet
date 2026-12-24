//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <atomic>
#include <chrono>
#include <cstddef>
#include <functional>
#include <memory>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#if defined(_MSC_VER) && defined(_DEBUG)
#  include <crtdbg.h>
#endif

#include "HarbourComponents.h"

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ReadingDomain.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentMacros.h>
#include <Oxygen/Composition/ComponentStore.h>
#include <Oxygen/Composition/Composition.h>
#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::Component;
using oxygen::ComponentChange;
using oxygen::ComponentError;
using oxygen::ComponentStore;
using oxygen::Composition;
using oxygen::ReadingScope;
using oxygen::ThingNumber;

namespace {

using namespace oxygen::composition::testing::harbour; // NOLINT

//! What the error says, or nothing when there is none.
auto ErrorOf(const auto& change) -> std::string
{
  try {
    change();
  } catch (const ComponentError& error) {
    return error.what();
  }
  return {};
}

class CompositionThingsTest : public testing::Test {
protected:
  auto TearDown() -> void override
  {
    crane_.reset();
    store_.Readers().Collect();
    EXPECT_EQ(Counted::Count(), before_);
  }

  // NOLINTBEGIN(*-non-private-member-variables-in-classes)
  int before_ { Counted::Count() };
  ComponentStore store_;
  std::unique_ptr<Crane> crane_ { std::make_unique<Crane>(store_) };
  // NOLINTEND(*-non-private-member-variables-in-classes)
};

//=== To find ===-------------------------------------------------------------//

NOLINT_TEST_F(CompositionThingsTest, WhatIsNotThereIsNotFoundAndNamed)
{
  const ReadingScope scope(store_.Readers());

  EXPECT_FALSE(crane_->HasComponent<Lamp>());
  EXPECT_EQ(crane_->FindComponent<Lamp>(scope), nullptr);
  EXPECT_FALSE(crane_->ReadComponent<Lamp>([](const Lamp&) -> void { }));
  EXPECT_THAT(
    ErrorOf([&] -> void { static_cast<void>(crane_->GetComponent<Lamp>()); }),
    testing::AllOf(testing::HasSubstr("Crane"), testing::HasSubstr("Lamp")));
}

NOLINT_TEST_F(CompositionThingsTest, EveryWayFindsTheSameComponent)
{
  auto& settings = crane_->AddComponent<Settings>(1);
  auto& place = crane_->AddComponent<Transform>(2);
  const ReadingScope scope(store_.Readers());

  EXPECT_EQ(&crane_->GetComponent<Settings>(), &settings);
  EXPECT_EQ(crane_->FindComponent<Settings>(scope), &settings);
  EXPECT_EQ(crane_->FindComponent<Transform>(scope), &place);
  EXPECT_TRUE(crane_->WriteComponent<Settings>(
    [](Settings& it) -> void { it.volume = 7; }));
  EXPECT_TRUE(
    crane_->WriteComponent<Transform>([](Transform& it) -> void { it.x = 8; }));
  EXPECT_TRUE(crane_->ReadComponent<Settings>(
    [](const Settings& it) -> void { EXPECT_EQ(it.volume, 7); }));
  EXPECT_TRUE(crane_->ReadComponent<Transform>(
    [](const Transform& it) -> void { EXPECT_EQ(it.x, 8); }));
}

NOLINT_TEST_F(CompositionThingsTest, ComponentStaysForAScope)
{
  crane_->AddComponent<Settings>(1);
  crane_->AddComponent<Transform>(2);
  {
    const ReadingScope scope(store_.Readers());
    const auto* const settings = crane_->FindComponent<Settings>(scope);
    const auto* const place = crane_->FindComponent<Transform>(scope);
    crane_->RemoveComponent<Settings>();
    crane_->RemoveComponent<Transform>();
    EXPECT_FALSE(crane_->HasComponent<Settings>());
    EXPECT_EQ(settings->volume, 1);
    EXPECT_EQ(place->x, 2);
    EXPECT_EQ(Counted::Count(), before_ + 2);
  }
  store_.Readers().Collect();
  EXPECT_EQ(Counted::Count(), before_);
}

NOLINT_TEST_F(CompositionThingsTest, ComponentsKeepTheirAddresses)
{
  auto& settings = crane_->AddComponent<Settings>();
  auto& place = crane_->AddComponent<Transform>(5);
  std::vector<std::unique_ptr<Crane>> others;
  for (int i = 0; i < 2'000; ++i) {
    others.push_back(std::make_unique<Crane>(store_));
    others.back()->AddComponent<Transform>(i);
  }
  others.erase(others.begin(), others.begin() + 1'000);

  EXPECT_EQ(&crane_->GetComponent<Transform>(), &place);
  EXPECT_EQ(place.x, 5);

  const Crane moved(std::move(*crane_));
  EXPECT_EQ(&moved.GetComponent<Transform>(), &place);
  EXPECT_EQ(&moved.GetComponent<Settings>(), &settings);
}

#ifndef NDEBUG
NOLINT_TEST_F(CompositionThingsTest, DeathLockInsideOfALockStopsTheProgram)
{
  crane_->AddComponent<Settings>();
  const auto lock_twice = [&] -> void {
    crane_->WriteComponent<Settings>([&](Settings&) -> void {
      crane_->ReadComponent<Settings>([](const Settings&) -> void { });
    });
  };
  NOLINT_EXPECT_DEATH(lock_twice(), "inside of locked access");
}
#endif

//=== What components need ===-----------------------------------------------//

NOLINT_TEST_F(CompositionThingsTest, WhatIsMissingAndWhoNeedsItAreNamed)
{
  EXPECT_THAT(ErrorOf([&] -> void { crane_->AddComponent<Lamp>(); }),
    testing::AllOf(
      testing::HasSubstr("Lamp"), testing::HasSubstr("Transform")));

  crane_->AddComponent<Transform>();
  crane_->AddComponent<Lamp>();
  EXPECT_THAT(ErrorOf([&] -> void { crane_->RemoveComponent<Transform>(); }),
    testing::AllOf(
      testing::HasSubstr("Lamp"), testing::HasSubstr("Transform")));
  EXPECT_TRUE(crane_->HasComponent<Transform>());
  EXPECT_TRUE(crane_->HasComponent<Lamp>());
}

NOLINT_TEST_F(CompositionThingsTest, WhoeverNeedsAReplacedComponentUsesTheNew)
{
  crane_->AddComponent<Transform>(1);
  auto& lamp = crane_->AddComponent<Lamp>();

  auto& place = crane_->ReplaceComponent<Transform>(2);

  EXPECT_EQ(lamp.place, &place);
  EXPECT_EQ(lamp.place->x, 2);
  EXPECT_EQ(Counted::Count(), before_ + 2);
}

//! A lamp is not told of its new place while somebody reads the lamp. And
//! whoever reads it can still ask and change the thing meanwhile.
NOLINT_TEST_F(CompositionThingsTest, ReplaceWaitsForWhoeverReadsWhatIsTold)
{
  crane_->AddComponent<Transform>(1);
  crane_->AddComponent<Lamp>();
  std::thread other;
  std::atomic<bool> replaced { false };

  crane_->ReadComponent<Lamp>([&](const Lamp& lamp) -> void {
    const auto* const place = lamp.place;
    other = std::thread([&] -> void {
      crane_->ReplaceComponent<Transform>(2);
      replaced = true;
    });
    std::this_thread::sleep_for(std::chrono::milliseconds { 50 });

    crane_->AddComponent<Settings>(3);
    EXPECT_TRUE(crane_->ReadComponent<Settings>(
      [](const Settings& it) -> void { EXPECT_EQ(it.volume, 3); }));
    crane_->RemoveComponent<Settings>();

    EXPECT_FALSE(replaced);
    EXPECT_EQ(lamp.place, place);
    EXPECT_EQ(lamp.place->x, 1);
  });
  other.join();

  EXPECT_EQ(crane_->GetComponent<Lamp>().place->x, 2);
}

NOLINT_TEST_F(CompositionThingsTest, ReplaceIsRefusedWhileWhoNeedsItIsShared)
{
  auto& place = crane_->AddComponent<Transform>(1);
  auto& lamp = crane_->AddComponent<Lamp>();
  {
    const Crane copy(*crane_);
    EXPECT_NE(
      ErrorOf([&] -> void { crane_->ReplaceComponent<Transform>(2); }), "");
    EXPECT_EQ(&crane_->GetComponent<Transform>(), &place);
    EXPECT_EQ(lamp.place, &place);
    EXPECT_EQ(Counted::Count(), before_ + 2);
  }
  crane_->ReplaceComponent<Transform>(2);
  EXPECT_EQ(lamp.place->x, 2);
}

//! The order in which components end, by name.
auto Ended() -> std::string&
{
  static std::string ended;
  return ended;
}

class Events final : public Component {
  OXYGEN_COMPONENT(Events)
public:
  Events() = default;
  ~Events() override { Ended() += "events "; }
  OXYGEN_MAKE_NON_COPYABLE(Events)
  OXYGEN_MAKE_NON_MOVABLE(Events)
};

class Windows final : public Component {
  OXYGEN_COMPONENT(Windows)
  OXYGEN_COMPONENT_REQUIRES(Events)
public:
  Windows() = default;
  ~Windows() override { Ended() += "windows "; }
  OXYGEN_MAKE_NON_COPYABLE(Windows)
  OXYGEN_MAKE_NON_MOVABLE(Windows)
};

class Platform : public Composition {
  OXYGEN_TYPED(Platform)
public:
  Platform() { AddComponent<Events>(); }
  [[nodiscard]] virtual auto Name() const -> std::string { return "any"; }

  int own_member { 3 };
};

class PlatformWithWindows final : public Platform {
  OXYGEN_TYPED(PlatformWithWindows)
public:
  PlatformWithWindows() { AddComponent<Windows>(); }
  [[nodiscard]] auto Name() const -> std::string override { return "windows"; }
};

NOLINT_TEST(CompositionClassTest, ClassBelowAddsWhatNeedsTheOneAbove)
{
  Ended().clear();
  {
    const PlatformWithWindows platform;
    const Platform& known_as = platform;
    EXPECT_TRUE(known_as.HasComponent<Events>());
    EXPECT_EQ(known_as.Name(), "windows");
    EXPECT_EQ(known_as.own_member, 3);
  }
  EXPECT_EQ(Ended(), "windows events ");
}

//! Whoever has the lock can go on to what the component needs.
NOLINT_TEST_F(CompositionThingsTest, WhatIsNeededStaysDuringLockedAccess)
{
  Ended().clear();
  crane_->AddComponent<Events>();
  crane_->AddComponent<Windows>();
  const auto take_both_away = [&] -> void {
    crane_->RemoveComponent<Windows>();
    crane_->RemoveComponent<Events>();
    EXPECT_EQ(Ended(), "");
  };

  EXPECT_TRUE(crane_->ReadComponent<Windows>(
    [&](const Windows&) -> void { take_both_away(); }));

  store_.Readers().Collect();
  EXPECT_EQ(Ended(), "windows events ");
}

//=== Constructors ===--------------------------------------------------------//

class Failing final : public Counted {
  OXYGEN_COMPONENT(Failing)
public:
  Failing() { throw std::runtime_error("wrong settings"); }
};
class FailingInTable final : public Counted {
  OXYGEN_POOLED_COMPONENT(FailingInTable)
public:
  explicit FailingInTable(const bool fails)
  {
    if (fails) {
      throw std::runtime_error("wrong settings");
    }
  }
};

NOLINT_TEST_F(CompositionThingsTest, ThrowingConstructorChangesNothing)
{
  crane_->AddComponent<Settings>(1);

  EXPECT_THROW(crane_->AddComponent<Failing>(), std::runtime_error);
  EXPECT_THROW(crane_->AddComponent<FailingInTable>(true), std::runtime_error);

  EXPECT_FALSE(crane_->HasComponent<Failing>());
  EXPECT_FALSE(crane_->HasComponent<FailingInTable>());
  EXPECT_EQ(crane_->GetComponent<Settings>().volume, 1);
  EXPECT_EQ(Counted::Count(), before_ + 1);
  EXPECT_NO_THROW(crane_->AddComponent<FailingInTable>(false));
}

class Curious final : public Counted {
  OXYGEN_COMPONENT(Curious)
public:
  explicit Curious(Crane& crane)
    : seen_x(crane.GetComponent<Transform>().x)
  {
    crane.AddComponent<Settings>(seen_x);
  }
  int seen_x;
};

//! It would wait for ever if the constructor ran with a lock.
NOLINT_TEST_F(CompositionThingsTest, ConstructorCanAskAndChangeTheThing)
{
  crane_->AddComponent<Transform>(4);

  crane_->AddComponent<Curious>(*crane_);

  EXPECT_EQ(crane_->GetComponent<Curious>().seen_x, 4);
  EXPECT_EQ(crane_->GetComponent<Settings>().volume, 4);
}

class Rival final : public Counted {
  OXYGEN_COMPONENT(Rival)
public:
  explicit Rival(Crane* const crane)
  {
    if (crane != nullptr) {
      crane->AddComponent<Rival>(nullptr);
    }
  }
};

//! What was right before a component was made may be wrong after.
NOLINT_TEST_F(CompositionThingsTest, AllIsCheckedAgainAfterTheConstructor)
{
  EXPECT_NE(
    ErrorOf([&] -> void { crane_->AddComponent<Rival>(&*crane_); }), "");

  EXPECT_TRUE(crane_->HasComponent<Rival>());
  EXPECT_EQ(Counted::Count(), before_ + 1);
}

//=== Destructors ===---------------------------------------------------------//

//! Does something when it goes.
class Farewell final : public Counted {
  OXYGEN_COMPONENT(Farewell)
public:
  explicit Farewell(std::function<void()> when_it_goes)
    : when_it_goes_(std::move(when_it_goes))
  {
  }
  ~Farewell() override { when_it_goes_(); }
  OXYGEN_MAKE_NON_COPYABLE(Farewell)
  OXYGEN_MAKE_NON_MOVABLE(Farewell)

private:
  std::function<void()> when_it_goes_;
};

//! Whoever removes something runs the destructors of all that waits. It would
//! wait for ever if one of them ran with a lock.
NOLINT_TEST_F(CompositionThingsTest, WaitingDestructorCanChangeTheThing)
{
  Crane listed(store_, ThingNumber(1));
  listed.AddComponent<Transform>();
  listed.AddComponent<Lamp>();
  listed.AddComponent<Farewell>([&] -> void {
    listed.AddComponent<Settings>(1);
    listed.AddComponent<FailingInTable>(false); // the first in its table
  });
  {
    const ReadingScope scope(store_.Readers());
    listed.RemoveComponent<Farewell>();
  }
  ASSERT_FALSE(listed.HasComponent<Settings>());

  listed.RemoveComponent<Lamp>();

  EXPECT_TRUE(listed.HasComponent<Settings>());
  EXPECT_TRUE(listed.HasComponent<FailingInTable>());
}

//=== What the thing decides ===----------------------------------------------//

class WithPerspective final : public Counted {
  OXYGEN_COMPONENT(WithPerspective)
};
class WithoutPerspective final : public Counted {
  OXYGEN_COMPONENT(WithoutPerspective)
};

//! Always has a place, and at most one camera of any type.
class Node : public Crane {
  OXYGEN_TYPED(Node)
public:
  explicit Node(ComponentStore& store)
    : Crane(store)
  {
    AddComponent<Transform>();
  }

protected:
  [[nodiscard]] auto Allows(const ComponentChange& change) const
    -> bool override
  {
    const auto place = Transform::ClassTypeId();
    const auto loses_place = change.goes == place && change.comes != place;
    return !loses_place && !IsSecondCamera(change);
  }

private:
  [[nodiscard]] auto IsSecondCamera(const ComponentChange& change) const -> bool
  {
    const auto is_second
      = [&](const auto type, const auto other, const bool has_other) -> bool {
      return change.comes == type && has_other && change.goes != other;
    };
    return is_second(WithPerspective::ClassTypeId(),
             WithoutPerspective::ClassTypeId(),
             HasComponent<WithoutPerspective>())
      || is_second(WithoutPerspective::ClassTypeId(),
        WithPerspective::ClassTypeId(), HasComponent<WithPerspective>());
  }
};

class SpecialNode final : public Node {
  OXYGEN_TYPED(SpecialNode)
public:
  using Node::Node;
};

template <typename T> class DecidingThingTest : public testing::Test {
protected:
  ComponentStore store_; // NOLINT(*-non-private-member-variables-in-classes)
};
using DecidingThings = testing::Types< // NOLINT(misc-include-cleaner)
  Node, SpecialNode>;
TYPED_TEST_SUITE(DecidingThingTest, DecidingThings);

NOLINT_TYPED_TEST(DecidingThingTest, WhatItAlwaysHasCanBeReplacedAndNotRemoved)
{
  TypeParam node(this->store_);

  EXPECT_THAT(
    ErrorOf([&] -> void { node.template RemoveComponent<Transform>(); }),
    testing::AllOf(testing::HasSubstr("Node"),
      testing::HasSubstr("does not allow"), testing::HasSubstr("Transform")));
  EXPECT_TRUE(node.template HasComponent<Transform>());

  node.template ReplaceComponent<Transform>(9);
  EXPECT_EQ(node.template GetComponent<Transform>().x, 9);
}

NOLINT_TYPED_TEST(DecidingThingTest, WhatDoesNotGoTogetherIsRefused)
{
  TypeParam node(this->store_);
  node.template AddComponent<WithPerspective>();

  EXPECT_NE(
    ErrorOf([&] -> void { node.template AddComponent<WithoutPerspective>(); }),
    "");
  EXPECT_FALSE(node.template HasComponent<WithoutPerspective>());

  node.template ReplaceComponent<WithPerspective, WithoutPerspective>();
  EXPECT_FALSE(node.template HasComponent<WithPerspective>());
  EXPECT_TRUE(node.template HasComponent<WithoutPerspective>());
}

//! Opens nothing.
class KeyPress final : public Composition {
  OXYGEN_TYPED(KeyPress)
public:
  explicit KeyPress(ComponentStore& store)
    : Composition(store)
  {
    AddComponent<Settings>(1);
  }
};
template <typename T>
concept OthersCanChange
  = requires(T& thing) { thing.template AddComponent<Operator>(); }
  || requires(T& thing) { thing.template RemoveComponent<Settings>(); }
  || requires(T& thing) { thing.template ReplaceComponent<Settings>(); };
static_assert(!OthersCanChange<KeyPress> && OthersCanChange<Crane>);

NOLINT_TEST_F(CompositionThingsTest, EverybodyCanAskAThingThatOpensNothing)
{
  const KeyPress key_press(store_);
  EXPECT_EQ(key_press.GetComponent<Settings>().volume, 1);
}

//=== To share one component ===----------------------------------------------//

//! Not at all like a crane.
class Service final : public Composition {
  OXYGEN_TYPED(Service)
public:
  using Composition::Composition;
  explicit Service(ComponentStore& store)
    : Composition(store)
  {
  }
  using Composition::RemoveComponent;
  using Composition::ReplaceComponent;
  using Composition::ShareComponent;
};

template <typename T> class SharingTest : public CompositionThingsTest { };
using KindsOfHomes = testing::Types<Settings, Transform>;
TYPED_TEST_SUITE(SharingTest, KindsOfHomes);

NOLINT_TYPED_TEST(SharingTest, SharedComponentGoesWithTheLastThing)
{
  auto& component = this->crane_->template AddComponent<TypeParam>(1);
  Service service(this->store_);

  auto& shared = service.ShareComponent<TypeParam>(*this->crane_);
  EXPECT_EQ(&shared, &component);
  EXPECT_EQ(&service.GetComponent<TypeParam>(), &component);

  this->crane_.reset();
  EXPECT_EQ(Counted::Count(), this->before_ + 1);
  EXPECT_EQ(&service.GetComponent<TypeParam>(), &component);

  service.RemoveComponent<TypeParam>();
  EXPECT_EQ(Counted::Count(), this->before_);
}

NOLINT_TYPED_TEST(SharingTest, EachThingGoesOnForItself)
{
  auto& component = this->crane_->template AddComponent<TypeParam>(1);
  Service service(this->store_);
  service.ShareComponent<TypeParam>(*this->crane_);

  service.ReplaceComponent<TypeParam>(2);

  EXPECT_EQ(&this->crane_->template GetComponent<TypeParam>(), &component);
  EXPECT_NE(&service.GetComponent<TypeParam>(), &component);
}

//! There is one before and after, so nobody may be told that there is none.
NOLINT_TYPED_TEST(SharingTest, WhoeverWaitsForALockGetsWhatIsThereThen)
{
  auto& crane = *this->crane_;
  const auto replace_while_others = [&crane](const auto& ask) -> void {
    std::thread other;
    crane.template WriteComponent<TypeParam>([&](TypeParam&) -> void {
      other = std::thread(ask);
      std::this_thread::sleep_for(std::chrono::milliseconds { 50 });
      crane.template ReplaceComponent<TypeParam>(2);
    });
    other.join();
  };
  crane.template AddComponent<TypeParam>(1);
  auto* seen = static_cast<const TypeParam*>(nullptr);

  replace_while_others([&] -> void {
    EXPECT_TRUE(crane.template ReadComponent<TypeParam>(
      [&](const TypeParam& it) -> void { seen = &it; }));
  });
  EXPECT_EQ(seen, &crane.template GetComponent<TypeParam>());

  replace_while_others([&] -> void {
    EXPECT_TRUE(crane.template WriteComponent<TypeParam>(
      [&](TypeParam& it) -> void { seen = &it; }));
  });
  EXPECT_EQ(seen, &crane.template GetComponent<TypeParam>());
}

NOLINT_TEST_F(CompositionThingsTest, LampIsSharedOnlyTogetherWithItsPlace)
{
  auto& place = crane_->AddComponent<Transform>();
  auto& lamp = crane_->AddComponent<Lamp>();
  const auto needs_place = testing::AllOf(
    testing::HasSubstr("Lamp"), testing::HasSubstr("Transform"));

  Crane without(store_);
  EXPECT_THAT(ErrorOf([&] -> void { without.ShareComponent<Lamp>(*crane_); }),
    needs_place);
  Crane elsewhere(store_);
  elsewhere.AddComponent<Transform>();
  EXPECT_THAT(ErrorOf([&] -> void { elsewhere.ShareComponent<Lamp>(*crane_); }),
    needs_place);
  EXPECT_FALSE(without.HasComponent<Lamp>());
  EXPECT_FALSE(elsewhere.HasComponent<Lamp>());

  without.ShareComponent<Transform>(*crane_);
  EXPECT_EQ(&without.ShareComponent<Lamp>(*crane_), &lamp);
  EXPECT_EQ(lamp.place, &place);
}

NOLINT_TEST_F(CompositionThingsTest, ShareIsRefusedWhenThereIsNothingToShare)
{
  Crane other(store_);
  EXPECT_NE(
    ErrorOf([&] -> void { crane_->ShareComponent<Settings>(other); }), "");

  other.AddComponent<Settings>(1);
  crane_->AddComponent<Settings>(2);
  EXPECT_NE(
    ErrorOf([&] -> void { crane_->ShareComponent<Settings>(other); }), "");
  EXPECT_EQ(crane_->GetComponent<Settings>().volume, 2);
  EXPECT_NE(
    ErrorOf([&] -> void { crane_->ShareComponent<Settings>(*crane_); }), "");

  ComponentStore town;
  Crane in_town(town);
  in_town.AddComponent<Transform>();
  EXPECT_THAT(
    ErrorOf([&] -> void { crane_->ShareComponent<Transform>(in_town); }),
    testing::HasSubstr("another ComponentStore"));
}

//=== To copy and to clone ===------------------------------------------------//

NOLINT_TEST_F(CompositionThingsTest, CopyHasTheSameComponentsUntilTheLastEnds)
{
  auto& settings = crane_->AddComponent<Settings>();
  auto& place = crane_->AddComponent<Transform>();
  auto copy = std::make_optional<Crane>(*crane_);

  crane_.reset();

  EXPECT_EQ(&copy->GetComponent<Settings>(), &settings);
  EXPECT_EQ(&copy->GetComponent<Transform>(), &place);
  EXPECT_EQ(Counted::Count(), before_ + 2);
  copy.reset();
  EXPECT_EQ(Counted::Count(), before_);
}

//! As an input event: each part has memory of its own.
template <int kNumber> class EventPart final : public Counted {
  OXYGEN_COMPONENT(EventPart)
public:
  int value { kNumber };
};
class Event final : public Composition {
  OXYGEN_TYPED(Event)
public:
  Event()
  {
    AddComponent<EventPart<1>>();
    AddComponent<EventPart<2>>();
    AddComponent<EventPart<3>>();
  }
};

NOLINT_TEST_F(CompositionThingsTest, EventAndItsCopiesDestroyEachPartOnce)
{
  auto event = std::make_optional<Event>();
  auto first = std::make_optional<Event>(*event);
  auto second = std::make_optional<Event>(*event);
  EXPECT_EQ(Counted::Count(), before_ + 3);

  event.reset();
  first.reset();
  EXPECT_EQ(Counted::Count(), before_ + 3);
  EXPECT_EQ(std::as_const(*second).GetComponent<EventPart<3>>().value, 3);

  second.reset();
  EXPECT_EQ(Counted::Count(), before_);
}

NOLINT_TEST_F(CompositionThingsTest, CloneUsesItsOwnComponents)
{
  crane_->AddComponent<Transform>(3);
  auto& lamp = crane_->AddComponent<Lamp>(4);

  const auto clone = crane_->Clone();

  auto& cloned_lamp = clone->GetComponent<Lamp>();
  EXPECT_NE(&cloned_lamp, &lamp);
  EXPECT_EQ(cloned_lamp.strength, 4);
  EXPECT_EQ(cloned_lamp.place, &clone->GetComponent<Transform>());

  clone->GetComponent<Transform>().x = 30;
  EXPECT_EQ(crane_->GetComponent<Transform>().x, 3);
}

NOLINT_TEST_F(CompositionThingsTest, CloneIsRefusedWithTheNameAndLeavesNothing)
{
  crane_->AddComponent<Transform>();
  crane_->AddComponent<Settings>();
  crane_->AddComponent<Operator>();

  EXPECT_THAT(ErrorOf([&] -> void { static_cast<void>(crane_->Clone()); }),
    testing::HasSubstr("Operator"));
  EXPECT_EQ(Counted::Count(), before_ + 3);
}

NOLINT_TEST_F(CompositionThingsTest, CloneInAnotherStoreStaysWhenTheFirstEnds)
{
  ComponentStore town;
  std::unique_ptr<Crane> in_town;
  {
    ComponentStore harbour;
    Crane crane(harbour);
    crane.AddComponent<Transform>(6);
    crane.AddComponent<Lamp>();
    crane.AddComponent<Settings>(7);
    in_town = crane.CloneInto(town);
  }

  EXPECT_EQ(&in_town->GetComponentStore(), &town);
  EXPECT_EQ(in_town->GetComponent<Lamp>().place->x, 6);
  EXPECT_EQ(in_town->GetComponent<Settings>().volume, 7);
}

//! More components than fit into the thing itself.
template <int kNumber> class Numbered final : public Component {
  OXYGEN_COMPONENT(Numbered)
};

NOLINT_TEST_F(CompositionThingsTest, ThingCanHaveManyComponents)
{
  const auto add_all
    = [&]<int... kNumbers>(std::integer_sequence<int, kNumbers...>) -> void {
    (crane_->AddComponent<Numbered<kNumbers>>(), ...);
  };
  const auto has_all = [&]<int... kNumbers>(const Crane& crane,
                         std::integer_sequence<int, kNumbers...>) -> bool {
    return (crane.HasComponent<Numbered<kNumbers>>() && ...);
  };
  constexpr auto kTwenty = std::make_integer_sequence<int, 20> {};
  add_all(kTwenty);

  EXPECT_TRUE(has_all(*crane_, kTwenty));
  const Crane copy(*crane_);
  const Crane moved(std::move(*crane_));
  EXPECT_TRUE(has_all(copy, kTwenty));
  EXPECT_TRUE(has_all(moved, kTwenty));
}

// An address sanitizer has its own memory, which does not ask the hook.
#if defined(_MSC_VER) && defined(_DEBUG) && !defined(__SANITIZE_ADDRESS__)
//! While it lives, one request for memory fails, in all modules.
class MemoryRunsOut {
public:
  explicit MemoryRunsOut(const int at_request)
  {
    RequestsLeft() = at_request;
    _CrtSetAllocHook(&OnRequest);
  }
  ~MemoryRunsOut() { _CrtSetAllocHook(nullptr); }
  OXYGEN_MAKE_NON_COPYABLE(MemoryRunsOut)
  OXYGEN_MAKE_NON_MOVABLE(MemoryRunsOut)

private:
  static auto RequestsLeft() -> int&
  {
    static int left { 0 };
    return left;
  }
  // The library says what a hook gets, and has no header for the last name.
  // NOLINTBEGIN(google-runtime-int,bugprone-easily-swappable-parameters)
  // NOLINTBEGIN(misc-include-cleaner)
  static auto __cdecl OnRequest(const int what, void* /*memory*/,
    const std::size_t size, const int kind, long /*number*/,
    const unsigned char* /*file*/, int /*line*/) -> int
  {
    // Containers of a debug build ask for one of these in functions that must
    // not throw. A release build has none.
    const auto only_for_debugging = size == sizeof(std::_Container_proxy);
    if (what != _HOOK_ALLOC || kind == _CRT_BLOCK || only_for_debugging) {
      return 1;
    }
    return --RequestsLeft() == 0 ? 0 : 1;
  }
  // NOLINTEND(misc-include-cleaner)
  // NOLINTEND(google-runtime-int,bugprone-easily-swappable-parameters)
};

//! The new component needs one more block of entries, and a row in a new list.
NOLINT_TEST_F(CompositionThingsTest, ReplaceThatRunsOutOfMemoryChangesNothing)
{
  Crane crane(store_, ThingNumber(1));
  for (int i = 0; i < 32; ++i) { // so that there is room to remove
    crane.AddComponent<Settings>();
    crane.RemoveComponent<Settings>();
  }
  crane.AddComponent<Transform>();
  crane.AddComponent<Numbered<0>>();
  crane.AddComponent<Numbered<1>>();
  crane.AddComponent<Numbered<2>>();
  crane.AddComponent<Numbered<3>>();
  const auto* const place = &crane.GetComponent<Transform>();
  crane.AddComponent<Settings>(7);
  const int count = Counted::Count();

  int failures { 0 };
  for (bool done = false; !done;) {
    try {
      const MemoryRunsOut runs_out(failures + 1);
      crane.ReplaceComponent<Settings, Lamp>(5);
      done = true;
    } catch (const std::bad_alloc&) {
      ++failures;
      ASSERT_LT(failures, 100);
      ASSERT_EQ(crane.GetComponent<Settings>().volume, 7);
      ASSERT_FALSE(crane.HasComponent<Lamp>());
      ASSERT_EQ(Counted::Count(), count);
      store_.ForEach<Lamp>(ReadingScope(store_.Readers()),
        [](const ThingNumber&, const Lamp&) -> void { FAIL(); });
    }
  }

  EXPECT_GT(failures, 2);
  EXPECT_FALSE(crane.HasComponent<Settings>());
  EXPECT_EQ(crane.GetComponent<Lamp>().place, place);
}
#endif

} // namespace
