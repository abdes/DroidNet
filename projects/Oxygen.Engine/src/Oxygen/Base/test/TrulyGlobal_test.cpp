//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <barrier>
#include <cstddef>
#include <optional>
#include <thread>
#include <utility>
#include <vector>

#include "TrulyGlobal/Harbour.h"

#include <Oxygen/Testing/GTest.h>
#include <Oxygen/Testing/LoadedModule.h>

using harbour::Bell;
using oxygen::testing::LoadedModule;

namespace {

using GiveObject = void*();
using GiveTicks = int();

auto ClockOf(const LoadedModule& plugin) -> void*
{
  return plugin.Get<GiveObject>("TheClock")();
}

auto BellOf(const LoadedModule& plugin) -> void*
{
  return plugin.Get<GiveObject>("TheBell")();
}

NOLINT_TEST(TrulyGlobalTest, PluginsShareAnObjectThatTheProgramDoesNotHave)
{
  const LoadedModule a(OXYGEN_TEST_PLUGIN_A);
  const LoadedModule b(OXYGEN_TEST_PLUGIN_B);
  ASSERT_TRUE(a.IsLoaded() && b.IsLoaded());

  EXPECT_EQ(ClockOf(a), ClockOf(b));
  const auto ticks = a.Get<GiveTicks>("TickTheClock")();
  EXPECT_EQ(b.Get<GiveTicks>("TickTheClock")(), ticks + 1);
}

NOLINT_TEST(TrulyGlobalTest, PluginJoinsTheObjectOfTheProgram)
{
  const LoadedModule plugin(OXYGEN_TEST_PLUGIN_A);
  ASSERT_TRUE(plugin.IsLoaded());

  // The plugin asks before the program does.
  auto* const from_plugin = BellOf(plugin);
  EXPECT_EQ(from_plugin, &Bell::Get());
}

NOLINT_TEST(TrulyGlobalTest, ObjectStaysWhenItsProviderIsUnloaded)
{
  std::optional<LoadedModule> first(std::in_place, OXYGEN_TEST_PLUGIN_A);
  const LoadedModule second(OXYGEN_TEST_PLUGIN_B);
  ASSERT_TRUE(first->IsLoaded() && second.IsLoaded());
  auto* const clock = ClockOf(*first);
  const auto ticks = first->Get<GiveTicks>("TickTheClock")();

  first.reset();
  const LoadedModule third(OXYGEN_TEST_PLUGIN_EARLY);
  ASSERT_TRUE(third.IsLoaded());

  EXPECT_EQ(ClockOf(third), clock);
  EXPECT_EQ(third.Get<GiveTicks>("TickTheClock")(), ticks + 1);
  EXPECT_EQ(second.Get<GiveTicks>("TickTheClock")(), ticks + 2);
}

NOLINT_TEST(TrulyGlobalTest, PluginCanAskWhileItIsBeingLoaded)
{
  const LoadedModule plugin(OXYGEN_TEST_PLUGIN_A);
  const LoadedModule early(OXYGEN_TEST_PLUGIN_EARLY);
  ASSERT_TRUE(plugin.IsLoaded() && early.IsLoaded());

  EXPECT_EQ(early.Get<const void*()>("EarlyClock")(), ClockOf(plugin));
}

NOLINT_TEST(TrulyGlobalTest, AllThreadsGetTheSameObject)
{
  constexpr std::size_t kThreads = 16;
  const LoadedModule a(OXYGEN_TEST_PLUGIN_A);
  const LoadedModule b(OXYGEN_TEST_PLUGIN_B);
  ASSERT_TRUE(a.IsLoaded() && b.IsLoaded());

  std::vector<void*> clocks(kThreads);
  std::barrier start(static_cast<std::ptrdiff_t>(kThreads));
  {
    std::vector<std::jthread> threads;
    threads.reserve(kThreads);
    for (std::size_t i = 0; i < kThreads; ++i) {
      threads.emplace_back([&, i] -> void {
        start.arrive_and_wait();
        clocks.at(i) = ClockOf(i % 2 == 0 ? a : b);
      });
    }
  }
  EXPECT_THAT(clocks, testing::Each(clocks.front()));
}

//! Loads the plugin in the process that is to die, and in no other.
using AskPlugin = auto (*)(const LoadedModule&) -> void*;
auto AskBoth(const char* const second_path, const AskPlugin ask) -> void
{
  const LoadedModule first(OXYGEN_TEST_PLUGIN_A);
  ask(first);
  const LoadedModule second(second_path);
  ask(second);
}

NOLINT_TEST(TrulyGlobalDeathTest, AnotherVersionStopsTheProgram)
{
  NOLINT_EXPECT_DEATH(AskBoth(OXYGEN_TEST_PLUGIN_VERSION, &ClockOf),
    "OxygenGlobalClock.*not built alike.*PluginA.*PluginVersion");
}

NOLINT_TEST(TrulyGlobalDeathTest, AnotherLayoutStopsTheProgram)
{
  NOLINT_EXPECT_DEATH(AskBoth(OXYGEN_TEST_PLUGIN_ZONE, &ClockOf),
    "OxygenGlobalClock.*not built alike.*PluginA.*PluginZone");
}

NOLINT_TEST(TrulyGlobalDeathTest, SecondCopyStopsTheProgramWhenItIsRefused)
{
  NOLINT_EXPECT_DEATH(AskBoth(OXYGEN_TEST_PLUGIN_VERSION, &BellOf),
    "OxygenGlobalBell.*second copy.*PluginVersion.*Oxygen.Base.TrulyGlobal");
}

} // namespace
