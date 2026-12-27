//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Composition/Object.h>
#include <Oxygen/Composition/TypeErased.h>
#include <Oxygen/Composition/TypeQueries.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::As;
using oxygen::Is;
using oxygen::kInvalidTypeId;
using oxygen::Object;
using oxygen::TypeErased;

namespace {

class Machine : public virtual Object { };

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

class HeavyWinch : public Logged, public Winch { };

// Has nothing in common with a machine.
class Picture : public Object {
  OXYGEN_TYPED(Picture)

public:
  int width { 512 };
};

template <typename T, typename From>
concept CanAskAs = requires(From& from) { As<T>(from); };

static_assert(std::is_constructible_v<TypeErased, std::shared_ptr<HeavyWinch>>);
static_assert(!std::is_constructible_v<TypeErased, std::shared_ptr<Machine>>);
static_assert(!std::is_constructible_v<TypeErased, std::shared_ptr<int>>);
static_assert(
  !std::is_constructible_v<TypeErased, std::shared_ptr<const Winch>>);
static_assert(CanAskAs<Winch, TypeErased>);
static_assert(!CanAskAs<HeavyWinch, TypeErased>);
// Not even by a detour over TypeErased.
static_assert(!CanAskAs<Winch, std::shared_ptr<Picture>>);

NOLINT_TEST(TypeErasedTest, KeepsObjectsThatHaveNothingInCommon)
{
  std::unordered_map<std::string, TypeErased> cache;
  cache["winch"] = std::make_shared<Winch>();
  cache["picture"] = std::make_shared<Picture>();

  const auto winch = As<Winch>(cache["winch"]);
  ASSERT_NE(winch, nullptr);
  EXPECT_EQ(winch->force, 3);
  const auto picture = As<Picture>(cache["picture"]);
  ASSERT_NE(picture, nullptr);
  EXPECT_EQ(picture->width, 512);

  EXPECT_FALSE(Is<Winch>(cache["picture"]));
  EXPECT_EQ(As<Winch>(cache["picture"]), nullptr);
}

//! A `void*` made from the `HeavyWinch` would read 42 here.
NOLINT_TEST(TypeErasedTest, ObjectComesOutAtItsRightAddress)
{
  const auto heavy = std::make_shared<HeavyWinch>();
  const TypeErased erased = heavy;

  EXPECT_EQ(erased.GetTypeId(), Winch::ClassTypeId());
  const auto winch = As<Winch>(erased);
  ASSERT_NE(winch, nullptr);
  EXPECT_EQ(winch, heavy);
  EXPECT_NE(static_cast<void*>(winch.get()), static_cast<void*>(heavy.get()));
  EXPECT_EQ(winch->force, 3);
}

NOLINT_TEST(TypeErasedTest, SharesTheObject)
{
  auto winch = std::make_shared<Winch>();
  const std::weak_ptr<Winch> watched = winch;
  {
    const TypeErased erased = std::move(winch);
    const auto copy = erased; // NOLINT(*-unnecessary-copy-initialization)
    EXPECT_EQ(watched.use_count(), 2);
    EXPECT_EQ(As<Winch>(copy), As<Winch>(erased));
  }
  EXPECT_TRUE(watched.expired());
}

NOLINT_TEST(TypeErasedTest, WithoutAnObjectThereIsNoType)
{
  const TypeErased empty;
  EXPECT_EQ(empty.GetTypeId(), kInvalidTypeId);
  EXPECT_FALSE(Is<Winch>(empty));
  EXPECT_EQ(As<Winch>(empty), nullptr);

  const TypeErased from_empty = std::shared_ptr<Winch> {};
  EXPECT_FALSE(Is<Winch>(from_empty));

  TypeErased moved_from = std::make_shared<Winch>();
  const auto moved_to = std::move(moved_from);
  EXPECT_TRUE(Is<Winch>(moved_to));
  // NOLINTNEXTLINE(bugprone-use-after-move): this is what is tested.
  EXPECT_FALSE(Is<Winch>(moved_from));
}

} // namespace
