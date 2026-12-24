//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <type_traits>
#include <utility>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ObserverPtr.h>
#include <Oxygen/Composition/Object.h>
#include <Oxygen/Composition/TypeQueries.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::As;
using oxygen::Is;
using oxygen::IsTyped;
using oxygen::Object;
using oxygen::observer_ptr;

namespace oxygen::composition::testing::harbour {

class Machine : public virtual Object { };

class Lamp : public Machine {
  OXYGEN_TYPED(Lamp)
};

class Winch : public Machine {
  OXYGEN_TYPED(Winch)

public:
  int force { 3 };
};

class Logged {
public:
  Logged() = default;
  virtual ~Logged() = default;
  OXYGEN_DEFAULT_COPYABLE(Logged)
  OXYGEN_DEFAULT_MOVABLE(Logged)

  int entries { 42 };
};

// Both are winches for everybody. In the first, the winch is not at the
// beginning of the object.
class HeavyWinch : public Logged, public Winch { };
class FastWinch : public Winch { };

// Left the family.
class SmartWinch : public Winch {
  OXYGEN_TYPED(SmartWinch)
};

template <typename T> class Event : public Object {
  OXYGEN_TYPED(Event)
};

class RemembersTypeOfConstruction : public Machine {
  OXYGEN_TYPED(RemembersTypeOfConstruction)

public:
  RemembersTypeOfConstruction()
    : seen_in_constructor(static_cast<const Object&>(*this).GetTypeId())
  {
  }

  TypeId seen_in_constructor;
};

class BelowIt : public RemembersTypeOfConstruction {
  OXYGEN_TYPED(BelowIt)
};

} // namespace oxygen::composition::testing::harbour

namespace {

using namespace oxygen::composition::testing::harbour; // NOLINT

//=== What the compiler accepts, and what it refuses ===----------------------//

template <typename T, typename From>
concept CanAskIs = requires(From& from) { Is<T>(from); };
template <typename T, typename From>
concept CanAskAs = requires(From& from) { As<T>(from); };

static_assert(IsTyped<Winch> && IsTyped<SmartWinch> && IsTyped<Event<Winch>>);

// HeavyWinch has the ClassTypeId of Winch, and is refused all the same.
static_assert(requires { HeavyWinch::ClassTypeId(); });
static_assert(!IsTyped<HeavyWinch> && !IsTyped<Machine> && !IsTyped<int>);
static_assert(CanAskIs<Winch, Machine> && CanAskAs<Winch, Machine>);
static_assert(!CanAskIs<HeavyWinch, Machine>);
static_assert(!CanAskAs<HeavyWinch, Machine>);
static_assert(!CanAskAs<HeavyWinch, observer_ptr<Machine>>);
static_assert(!CanAskAs<HeavyWinch, std::shared_ptr<Machine>>);

// A lamp can never be a winch.
static_assert(!CanAskIs<Winch, Lamp> && !CanAskAs<Winch, Lamp>);
static_assert(!CanAskAs<Winch, std::shared_ptr<Lamp>>);

// There is no way down from a virtual base.
static_assert(!CanAskIs<Winch, Object> && !CanAskAs<Winch, Object>);

static_assert(!CanAskAs<Winch, std::unique_ptr<Machine>>);

// A class without a type, below none that has one, has no objects.
static_assert(std::is_abstract_v<Machine> && !std::is_abstract_v<HeavyWinch>);

// A constant object stays constant.
template <typename T, typename From>
using ResultOfAs = decltype(As<T>(std::declval<From&>()));
static_assert(std::is_same_v<ResultOfAs<Winch, Machine>, observer_ptr<Winch>>);
static_assert(
  std::is_same_v<ResultOfAs<Winch, const Machine>, observer_ptr<const Winch>>);
static_assert(std::is_same_v<ResultOfAs<Winch, observer_ptr<const Machine>>,
  observer_ptr<const Winch>>);
static_assert(std::is_same_v<ResultOfAs<Winch, std::shared_ptr<const Machine>>,
  std::shared_ptr<const Winch>>);

//=== What an object says ===-------------------------------------------------//

NOLINT_TEST(TypedObjectTest, ObjectHasTheTypeOfItsClass)
{
  const Winch winch;
  const Object& object = winch;

  EXPECT_EQ(object.GetTypeId(), Winch::ClassTypeId());
  EXPECT_NE(object.GetTypeId(), Lamp::ClassTypeId());
  EXPECT_EQ(object.GetTypeName(), Winch::ClassTypeName());
  EXPECT_EQ(object.GetTypeNamePretty(), Winch::ClassTypeNamePretty());
}

NOLINT_TEST(TypedObjectTest, ReadableNameIsTheOneInTheSource)
{
  EXPECT_EQ(Winch::ClassTypeNamePretty(),
    "oxygen::composition::testing::harbour::Winch");
  EXPECT_EQ(Event<Event<Winch>>::ClassTypeNamePretty(),
    "oxygen::composition::testing::harbour::Event<"
    "oxygen::composition::testing::harbour::Event<"
    "oxygen::composition::testing::harbour::Winch>>");
}

NOLINT_TEST(TypedObjectTest, EachUseOfTemplateIsATypeOfItsOwn)
{
  EXPECT_NE(Event<Winch>::ClassTypeId(), Event<Lamp>::ClassTypeId());
}

NOLINT_TEST(TypedObjectTest, InConstructorObjectIsStillTheClassAbove)
{
  const BelowIt object;

  EXPECT_EQ(
    object.seen_in_constructor, RemembersTypeOfConstruction::ClassTypeId());
  EXPECT_EQ(object.GetTypeId(), BelowIt::ClassTypeId());
}

//=== Questions ===-----------------------------------------------------------//

NOLINT_TEST(TypeQueriesTest, FindsObjectAsWhatItIs)
{
  Winch winch;
  Machine& machine = winch;

  EXPECT_TRUE(Is<Winch>(machine));
  EXPECT_EQ(As<Winch>(machine).get(), &winch);
  EXPECT_FALSE(Is<Lamp>(machine));
  EXPECT_FALSE(As<Lamp>(machine));
}

NOLINT_TEST(TypeQueriesTest, FamilyAnswersAsOne)
{
  HeavyWinch heavy;
  heavy.force = 8;
  FastWinch fast;
  Machine& first = heavy;
  Machine& second = fast;

  const auto winch = As<Winch>(first);
  ASSERT_TRUE(winch);
  EXPECT_NE(static_cast<void*>(winch.get()), static_cast<void*>(&heavy));
  EXPECT_EQ(winch->force, 8);
  EXPECT_EQ(As<Winch>(second).get(), &fast);
}

NOLINT_TEST(TypeQueriesTest, ClassThatLeftTheFamilyIsFoundAsItself)
{
  SmartWinch smart;
  Machine& as_machine = smart;
  Winch& as_winch = smart;

  EXPECT_TRUE(Is<SmartWinch>(as_machine));
  EXPECT_FALSE(Is<Winch>(as_machine));
  EXPECT_FALSE(As<Winch>(as_machine));

  // Who knows it as a winch has one.
  EXPECT_TRUE(Is<Winch>(as_winch));
  EXPECT_EQ(As<Winch>(as_winch).get(), &smart);
}

NOLINT_TEST(TypeQueriesTest, ObserverFromObserver)
{
  Winch winch;
  const auto machine = oxygen::make_observer<Machine>(&winch);

  EXPECT_EQ(As<Winch>(machine).get(), &winch);
  EXPECT_FALSE(As<Lamp>(machine));
  EXPECT_FALSE(As<Winch>(observer_ptr<Machine> {}));
}

NOLINT_TEST(TypeQueriesTest, SharedFromShared)
{
  const auto heavy = std::make_shared<HeavyWinch>();
  const std::shared_ptr<Machine> machine = heavy;

  const auto winch = As<Winch>(machine);
  EXPECT_EQ(winch, heavy);
  EXPECT_EQ(heavy.use_count(), 3);

  EXPECT_EQ(As<Lamp>(machine), nullptr);
  EXPECT_EQ(As<Winch>(std::shared_ptr<Machine> {}), nullptr);
}

} // namespace
