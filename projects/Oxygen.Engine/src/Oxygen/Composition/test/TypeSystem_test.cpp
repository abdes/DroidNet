//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <barrier>
#include <cstddef>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <Oxygen/Composition/TypeSystem.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::TypeRegistry;

namespace {

class TypeSystemTests : public testing::Test {
public:
  TypeSystemTests()
    : registry_(oxygen::TypeRegistry::Get())
  {
  }

protected:
  oxygen::TypeRegistry& registry_;
};

NOLINT_TEST_F(TypeSystemTests, CanRegisterAndGetTypes)
{
  const auto id = registry_.RegisterType("test::MyType");
  EXPECT_EQ(id, registry_.GetTypeId("test::MyType"));
}

//! Each compiler writes the same class differently. The name is the same.
NOLINT_TEST_F(TypeSystemTests, ExtractsSameNameFromEveryCompiler)
{
  const auto extract = &TypeRegistry::ExtractQualifiedClassName;
  constexpr auto kName = "a::Job<a::Traits,a::Job<a::Other>>";

  const auto from_msvc
    = extract("const char *__cdecl oxygen::detail::TypeSignature<class "
              "a::Job<struct a::Traits,class a::Job<struct a::Other> >>(void) "
              "noexcept");
  const auto from_clang = extract("const char *oxygen::detail::TypeSignature()"
                                  " [T = a::Job<a::Traits, a::Job<a::Other>>]");
  const auto from_gcc
    = extract("constexpr const char* oxygen::detail::TypeSignature() "
              "[with T = a::Job<a::Traits, a::Job<a::Other> >]");

  EXPECT_EQ(from_msvc, kName);
  EXPECT_EQ(from_clang, kName);
  EXPECT_EQ(from_gcc, kName);
}

NOLINT_TEST_F(TypeSystemTests, ExtractsSamePrivateNameFromEveryCompiler)
{
  const auto extract = &TypeRegistry::ExtractQualifiedClassName;
  constexpr auto kName = "a::(anonymous namespace)::Allocator";

  EXPECT_EQ(extract("const char *__cdecl oxygen::detail::TypeSignature<class "
                    "a::`anonymous-namespace'::Allocator>(void) noexcept"),
    kName);
  EXPECT_EQ(extract("const char *__cdecl oxygen::detail::TypeSignature() "
                    "[T = a::(anonymous namespace)::Allocator]"),
    kName);
  EXPECT_EQ(extract("constexpr const char* oxygen::detail::TypeSignature() "
                    "[with T = a::{anonymous}::Allocator]"),
    kName);
}

//! `class` is only left out where it is a word of its own.
NOLINT_TEST_F(TypeSystemTests, ExtractKeepsKeywordsInsideNames)
{
  EXPECT_EQ(TypeRegistry::ExtractQualifiedClassName(
              "TypeSignature<class my_class::enum_struct>(void) noexcept"),
    "my_class::enum_struct");
}

NOLINT_TEST_F(TypeSystemTests, ExtractsNothingFromUnknownSignature)
{
  const auto extract = &TypeRegistry::ExtractQualifiedClassName;

  EXPECT_TRUE(extract("").empty());
  EXPECT_TRUE(extract("something else").empty());
  EXPECT_TRUE(extract("TypeSignature{a::Winch}").empty());
  EXPECT_TRUE(extract("TypeSignature<class a::Winch").empty());
}

NOLINT_TEST_F(TypeSystemTests, SignaturesOfTwoCompilersAreOneType)
{
  const auto msvc = registry_.RegisterType(
    "const char *__cdecl oxygen::detail::TypeSignature<class a::Crane>(void) "
    "noexcept");
  const auto clang = registry_.RegisterType(
    "const char *oxygen::detail::TypeSignature() [T = a::Crane]");

  EXPECT_EQ(msvc, clang);
  EXPECT_EQ(msvc, registry_.GetTypeId("a::Crane"));
  EXPECT_EQ(registry_.GetTypeNamePretty(msvc), "a::Crane");
}

//! An address only tells private classes apart, and is ignored for all others.
NOLINT_TEST_F(TypeSystemTests, PlaceTellsOnlyPrivateClassesApart)
{
  constexpr auto kPrivate = "a::(anonymous namespace)::Allocator";
  const int here = 0;
  const int there = 0;

  const auto first = registry_.RegisterType(kPrivate, &here);
  const auto second = registry_.RegisterType(kPrivate, &there);
  EXPECT_NE(first, second);
  EXPECT_EQ(first, registry_.RegisterType(kPrivate, &here));
  EXPECT_THROW(
    static_cast<void>(registry_.GetTypeId(kPrivate)), std::invalid_argument);

  EXPECT_EQ(registry_.RegisterType("a::Allocator", &here),
    registry_.RegisterType("a::Allocator", &there));
}

NOLINT_TEST(TypeRegistryTest, NumbersBeginWithOneAndHaveNoGaps)
{
  const TypeRegistry registry;

  EXPECT_EQ(registry.RegisterType("a::First"), 1U);
  EXPECT_EQ(registry.RegisterType("a::Second"), 2U);
  EXPECT_EQ(registry.RegisterType("a::First"), 1U);
  EXPECT_EQ(registry.RegisterType("a::Third"), 3U);
}

NOLINT_TEST(TypeRegistryDeathTest, SameHashForTwoNamesStopsTheProgram)
{
  const TypeRegistry registry(
    [](std::string_view /*name*/) -> std::size_t { return 1; });
  const auto id = registry.RegisterType("a::Winch");

  EXPECT_EQ(id, registry.RegisterType("a::Winch"));
  EXPECT_THROW(
    static_cast<void>(registry.GetTypeId("a::Lamp")), std::invalid_argument);
  NOLINT_EXPECT_DEATH(
    registry.RegisterType("a::Lamp"), "a::Winch.*a::Lamp.*same hash");
}

NOLINT_TEST(TypeRegistryDeathTest, UnreadableSignatureStopsTheProgram)
{
  const TypeRegistry registry;
  NOLINT_EXPECT_DEATH(
    registry.RegisterType("TypeSignature{a::Winch}"), "TypeSignature.a::Winch");
}

NOLINT_TEST_F(TypeSystemTests, HandlesBadInput)
{
  EXPECT_THROW(registry_.RegisterType(nullptr), std::invalid_argument);
  EXPECT_THROW(registry_.RegisterType(""), std::invalid_argument);
}

NOLINT_TEST_F(TypeSystemTests, DoubleRegistrationReturnsSameId)
{
  const auto id = registry_.RegisterType("test::MyType");
  EXPECT_EQ(id, registry_.RegisterType("test::MyType"));
}

NOLINT_TEST_F(TypeSystemTests, TypeNotRegistered)
{
  EXPECT_THROW(static_cast<void>(registry_.GetTypeName(oxygen::kInvalidTypeId)),
    std::invalid_argument);
  EXPECT_THROW(
    static_cast<void>(registry_.GetTypeNamePretty(oxygen::kInvalidTypeId)),
    std::invalid_argument);
  EXPECT_THROW(
    static_cast<void>(registry_.GetTypeId("NotThere")), std::invalid_argument);
}

NOLINT_TEST_F(TypeSystemTests, ThreadSafety)
{
  std::vector<std::thread> threads;
  threads.reserve(10);
  for (int i = 0; i < 10; ++i) {
    threads.emplace_back([this, i] -> void {
      const auto typeName = "test::Type" + std::to_string(i);
      const auto id = registry_.RegisterType(typeName.c_str());
      EXPECT_EQ(id, registry_.GetTypeId(typeName.c_str()));
    });
  }
  for (auto& thread : threads) {
    thread.join();
  }
}

//! All threads come at once with a name that is new.
NOLINT_TEST_F(TypeSystemTests, ThreadsGetOneNumberForOneName)
{
  constexpr std::size_t kThreads = 16;
  std::vector<oxygen::TypeId> ids(kThreads);
  std::barrier start(static_cast<std::ptrdiff_t>(kThreads));
  {
    std::vector<std::jthread> threads;
    threads.reserve(kThreads);
    for (auto& id : ids) {
      threads.emplace_back([&] -> void {
        start.arrive_and_wait();
        id = registry_.RegisterType("test::NewForAllThreads");
      });
    }
  }
  EXPECT_THAT(ids, testing::Each(ids.front()));
}

NOLINT_TEST_F(TypeSystemTests, LongTypeName)
{
  const std::string longTypeName(1000, 'a');
  const auto id = registry_.RegisterType(longTypeName.c_str());
  EXPECT_EQ(id, registry_.GetTypeId(longTypeName.c_str()));
}

NOLINT_TEST_F(TypeSystemTests, StressTest)
{
  std::unordered_map<std::string, oxygen::TypeId> registeredTypes;
  constexpr int numTypes = 10'000;

  // Generate and register 10,000 random strings as types
  for (int i = 0; i < numTypes; ++i) {
    std::string typeName = "test::Type" + std::to_string(i);
    const auto id = registry_.RegisterType(typeName.c_str());
    registeredTypes[typeName] = id;
  }

  // Verify that each type id is unique
  std::unordered_set<oxygen::TypeId> uniqueIds;
  for (const auto& id : registeredTypes | std::views::values) {
    EXPECT_TRUE(uniqueIds.insert(id).second);
  }

  // Randomly get type id by name from the collection of types we registered
  for (const auto& [typeName, id] : registeredTypes) {
    EXPECT_EQ(id, registry_.GetTypeId(typeName.c_str()));
  }
}
} // namespace
