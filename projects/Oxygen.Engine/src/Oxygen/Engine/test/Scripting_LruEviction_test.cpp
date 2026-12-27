//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include <Oxygen/Composition/TypeErased.h>
#include <Oxygen/Core/CachePolicyContract.h>
#include <Oxygen/Core/LruEviction.h>
#include <Oxygen/Data/PakFormat_scripting.h>
#include <Oxygen/Engine/Scripting/ScriptBytecodeBlob.h>
#include <Oxygen/Engine/Scripting/ScriptSourceBlob.h>
#include <Oxygen/Testing/GTest.h>

namespace {

using oxygen::As;
using oxygen::LruEviction;
using oxygen::PolicyBudgetStatus;
using oxygen::TypeErased;
using oxygen::scripting::ScriptBlobCanonicalName;
using oxygen::scripting::ScriptBlobOrigin;
using oxygen::scripting::ScriptBytecodeBlob;

constexpr uint8_t kFillPattern = 0xAB;
constexpr size_t kBudget = 128;

auto MakeBlob(const size_t size) -> std::shared_ptr<ScriptBytecodeBlob>
{
  std::vector<uint8_t> bytes(size, kFillPattern);
  return std::make_shared<ScriptBytecodeBlob>(ScriptBytecodeBlob::FromOwned(
    std::move(bytes), oxygen::data::pak::scripting::ScriptLanguage::kLuau,
    oxygen::data::pak::scripting::ScriptCompression::kNone, {},
    ScriptBlobOrigin::kEmbeddedResource,
    ScriptBlobCanonicalName { "test-bytecode" }));
}

auto CreatePolicy(const size_t budget) -> LruEviction<uint64_t>
{
  LruEviction<uint64_t> policy(budget);
  policy.SetCostFunction([](const TypeErased& value) -> size_t {
    const auto blob = As<ScriptBytecodeBlob>(value);
    return blob ? blob->Size() : 1;
  });
  return policy;
}

TEST(ScriptingLruEviction, CostUsesConfiguredFunction)
{
  auto policy = CreatePolicy(kBudget);
  const auto blob = MakeBlob(64);
  EXPECT_EQ(policy.Cost(blob), 64U);
}

TEST(ScriptingLruEviction, StoreAndCheckInEvictsAtRefcountZero)
{
  auto policy = CreatePolicy(kBudget);
  auto it = policy.Store(policy.MakeEntry(7, MakeBlob(16)));
  ASSERT_FALSE(policy.IsEnd(it));
  EXPECT_EQ(policy.RefCountOf(it), 1U);
  EXPECT_EQ(policy.Consumed(), 16U);

  const auto evicted = policy.CheckIn(it);
  ASSERT_HAS_VALUE(evicted);
  EXPECT_EQ(policy.EntryKey(*evicted), 7U);
  EXPECT_EQ(policy.Consumed(), 0U);
}

TEST(ScriptingLruEviction, TryReplaceUpdatesConsumed)
{
  auto policy = CreatePolicy(kBudget);
  auto it = policy.Store(policy.MakeEntry(1, MakeBlob(10)));
  ASSERT_FALSE(policy.IsEnd(it));
  EXPECT_EQ(policy.Consumed(), 10U);

  EXPECT_TRUE(policy.TryReplace(it, MakeBlob(30)));
  EXPECT_EQ(policy.Consumed(), 30U);
}

TEST(ScriptingLruEviction, TryReplaceFailsWhenOverBudget)
{
  auto policy = CreatePolicy(20);
  auto it = policy.Store(policy.MakeEntry(1, MakeBlob(10)));
  ASSERT_FALSE(policy.IsEnd(it));

  EXPECT_FALSE(policy.TryReplace(it, MakeBlob(30)));
}

TEST(ScriptingLruEviction, EnforceBudgetEvictsFromLeastRecent)
{
  auto policy = CreatePolicy(64);
  auto it1 = policy.Store(policy.MakeEntry(1, MakeBlob(16)));
  auto it2 = policy.Store(policy.MakeEntry(2, MakeBlob(16)));
  auto it3 = policy.Store(policy.MakeEntry(3, MakeBlob(16)));
  ASSERT_FALSE(policy.IsEnd(it1));
  ASSERT_FALSE(policy.IsEnd(it2));
  ASSERT_FALSE(policy.IsEnd(it3));

  policy.SetBudget(16);
  std::vector<uint64_t> evicted;
  const auto status = policy.EnforceBudget(
    [&evicted](const uint64_t key) -> void { evicted.push_back(key); });

  EXPECT_EQ(status, PolicyBudgetStatus::kSatisfied);
  EXPECT_EQ(policy.Consumed(), 16U);
  EXPECT_EQ(evicted.size(), 2U);
}

TEST(ScriptingLruEviction, EnforceBudgetBestEffortWhenAllEntriesPinned)
{
  auto policy = CreatePolicy(64);
  auto it1 = policy.Store(policy.MakeEntry(1, MakeBlob(16)));
  auto it2 = policy.Store(policy.MakeEntry(2, MakeBlob(16)));
  ASSERT_FALSE(policy.IsEnd(it1));
  ASSERT_FALSE(policy.IsEnd(it2));

  policy.CheckOut(it1);
  policy.CheckOut(it2);
  policy.SetBudget(1);

  std::vector<uint64_t> evicted;
  const auto status = policy.EnforceBudget(
    [&evicted](const uint64_t key) -> void { evicted.push_back(key); });

  EXPECT_EQ(status, PolicyBudgetStatus::kUnsatisfiedBestEffort);
  EXPECT_TRUE(evicted.empty());
}

} // namespace
