//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <random>
#include <thread>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ReadingDomain.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentMacros.h>
#include <Oxygen/Composition/ComponentStore.h>
#include <Oxygen/Composition/Composition.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Testing/GTest.h>

using oxygen::Component;
using oxygen::ComponentChange;
using oxygen::ComponentError;
using oxygen::ComponentStore;
using oxygen::Composition;
using oxygen::ReadingScope;
using oxygen::TypeId;

namespace {

constexpr auto kDuration = std::chrono::milliseconds { 1'500 };
constexpr std::uint64_t kAlive = 0x600D'C0DE'600D'C0DE;

std::atomic<std::int64_t> made { 0 }; // NOLINT(*-non-const-global-*)
std::atomic<std::int64_t> gone { 0 }; // NOLINT(*-non-const-global-*)
std::atomic<std::int64_t> faults { 0 }; // NOLINT(*-non-const-global-*)
// A thread that only looks never runs a destructor.
thread_local bool may_destroy { false }; // NOLINT(*-non-const-global-*)

auto Expect(const bool ok) -> void { faults += ok ? 0 : 1; }

class Living : public Component {
public:
  Living() { ++made; }
  ~Living() override
  {
    Expect(may_destroy && alive == kAlive);
    alive = 0;
    ++gone;
  }
  OXYGEN_MAKE_NON_COPYABLE(Living)
  Living(Living&& /*other*/) noexcept { ++made; }
  auto operator=(Living&&) -> Living& = delete;

  std::uint64_t alive { kAlive };
  // Always changed together, with a lock.
  std::uint64_t one { 0 };
  std::uint64_t two { 0 };
};

class Place final : public Living {
  OXYGEN_POOLED_COMPONENT(Place)
};
class Script final : public Living {
  OXYGEN_COMPONENT(Script)
};
class Light final : public Living {
  OXYGEN_POOLED_COMPONENT(Light)
  OXYGEN_COMPONENT_REQUIRES(Place)
  OXYGEN_COMPONENT_LISTED
public:
  Place* place { nullptr };

  Light() = default;
  Light(Light&& /*other*/) noexcept { }
  ~Light() override = default;
  OXYGEN_MAKE_NON_COPYABLE(Light)
  auto operator=(Light&&) -> Light& = delete;

protected:
  auto UpdateDependencies(
    const std::function<Component&(TypeId)>& get_component) noexcept
    -> void override
  {
    place = &static_cast<Place&>(get_component(Place::ClassTypeId()));
    // As a shape does that works out where it is now.
    ++one;
    ++two;
  }
};
class CameraA final : public Living {
  OXYGEN_COMPONENT(CameraA)
};
class CameraB final : public Living {
  OXYGEN_COMPONENT(CameraB)
};

class Thing final : public Composition {
  OXYGEN_TYPED(Thing)
public:
  Thing(ComponentStore& store, const std::uint32_t number)
    : Composition(store, oxygen::ThingNumber(number))
  {
  }
  using Composition::AddComponent;
  using Composition::RemoveComponent;
  using Composition::ReplaceComponent;

protected:
  [[nodiscard]] auto Allows(const ComponentChange& change) const
    -> bool override
  {
    const auto is_second_camera
      = (change.comes == CameraA::ClassTypeId() && HasComponent<CameraB>())
      || (change.comes == CameraB::ClassTypeId() && HasComponent<CameraA>());
    return !is_second_camera;
  }
};

//! Many changes are refused here, which is right.
auto Try(const auto& change) -> void
{
  try {
    change();
  } catch (const ComponentError&) { // NOLINT(bugprone-empty-catch)
  }
}

auto ChangeAnything(Thing& thing, std::mt19937& random) -> void
{
  switch (random() % 11) {
  case 0:
    Try([&] -> void { thing.AddComponent<Place>(); });
    break;
  case 1:
    Try([&] -> void { thing.RemoveComponent<Place>(); });
    break;
  case 2:
    Try([&] -> void { thing.ReplaceComponent<Place>(); });
    break;
  case 3:
    Try([&] -> void { thing.AddComponent<Light>(); });
    break;
  case 4:
    Try([&] -> void { thing.RemoveComponent<Light>(); });
    break;
  case 5:
    Try([&] -> void { thing.AddComponent<Script>(); });
    break;
  case 6:
    Try([&] -> void { thing.ReplaceComponent<Script>(); });
    break;
  case 7:
    Try([&] -> void { thing.RemoveComponent<Script>(); });
    break;
  case 8: // changes the thing while an exchange may wait for the light
    thing.ReadComponent<Light>([&](const Light& /*light*/) -> void {
      Try([&] -> void { thing.AddComponent<Script>(); });
      Try([&] -> void { thing.RemoveComponent<Script>(); });
    });
    break;
  case 9:
    Try([&] -> void { thing.AddComponent<CameraA>(); });
    Expect(!(thing.HasComponent<CameraA>() && thing.HasComponent<CameraB>()));
    Try([&] -> void { thing.RemoveComponent<CameraA>(); });
    break;
  default:
    Try([&] -> void { thing.AddComponent<CameraB>(); });
    Try([&] -> void { thing.RemoveComponent<CameraB>(); });
    break;
  }
}

auto LookAt(const Thing& thing, const ReadingScope& scope) -> void
{
  const auto is_whole = [](const Living* const component) -> bool {
    return component == nullptr || component->alive == kAlive;
  };
  Expect(is_whole(thing.FindComponent<Place>(scope)));
  Expect(is_whole(thing.FindComponent<Script>(scope)));
  Expect(is_whole(thing.FindComponent<Light>(scope)));
}

auto UseWithLocks(Thing& thing) -> void
{
  const auto change = [](Living& component) -> void {
    Expect(component.alive == kAlive && component.one == component.two);
    ++component.one;
    ++component.two;
  };
  const auto look = [](const Living& component) -> void {
    Expect(component.one == component.two);
  };
  thing.WriteComponent<Place>(change);
  thing.ReadComponent<Place>(look);
  thing.WriteComponent<Script>(change);
  thing.ReadComponent<Script>(look);
  thing.WriteComponent<Light>(change);
  thing.ReadComponent<Light>([&](const Light& light) -> void {
    look(light);
    Expect(light.place->alive == kAlive);
  });
}

NOLINT_TEST(CompositionStressTest, EverybodySeesWholeComponentsOrNone)
{
  may_destroy = true;
  {
    ComponentStore store;
    std::vector<std::unique_ptr<Thing>> things;
    constexpr std::uint32_t kThings = 20;
    things.reserve(kThings);
    for (std::uint32_t i = 0; i < kThings; ++i) {
      things.push_back(std::make_unique<Thing>(store, i));
    }
    std::atomic stop { false };
    std::vector<std::jthread> threads;
    const auto start
      = [&](const int count, const bool destroys, const auto& work) -> void {
      for (int i = 0; i < count; ++i) {
        threads.emplace_back(
          [&, destroys, work, seed = threads.size()] -> void {
            may_destroy = destroys;
            std::mt19937 random(static_cast<unsigned int>(seed));
            while (!stop) {
              work(*things.at(random() % things.size()), random);
            }
          });
      }
    };
    start(6, true, ChangeAnything);
    start(6, false, [&](const Thing& /*any*/, std::mt19937& random) -> void {
      const ReadingScope scope(store.Readers());
      for (int i = 0; i < 20; ++i) {
        LookAt(*things.at(random() % things.size()), scope);
      }
      store.ForEach<Light>(
        scope, [](const auto& /*thing*/, const Light& light) -> void {
          Expect(light.alive == kAlive);
        });
    });
    start(3, false, [](Thing& thing, std::mt19937& /*random*/) -> void {
      UseWithLocks(thing);
    });

    std::this_thread::sleep_for(kDuration);
    stop = true;
    threads.clear();
    things.clear();
    store.Readers().Collect();
    EXPECT_EQ(store.Readers().WaitingCount(), 0U);
  }
  EXPECT_EQ(faults, 0);
  EXPECT_GT(made, 1'000);
  EXPECT_EQ(made, gone);
}

} // namespace
