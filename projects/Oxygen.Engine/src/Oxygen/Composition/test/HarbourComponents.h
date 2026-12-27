//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <atomic>
#include <functional>
#include <memory>
#include <utility>

#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentStore.h>
#include <Oxygen/Composition/Composition.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Composition/TypedObject.h>

// What the tests of compositions are made of.
namespace oxygen::composition::testing::harbour {

//! Counts how many components there are, over all types.
class Counted : public Component {
public:
  static auto Count() -> std::atomic<int>&
  {
    static std::atomic<int> count { 0 };
    return count;
  }
  ~Counted() override { --Count(); }

protected:
  Counted() { ++Count(); }
  Counted(const Counted& other)
    : Component(other)
  {
    ++Count();
  }
  Counted(Counted&& other) noexcept
    : Component(std::move(other))
  {
    ++Count();
  }
  auto operator=(const Counted&) -> Counted& = default;
  auto operator=(Counted&&) -> Counted& = default;
};

//! There are thousands, so they lie next to each other.
class Transform final : public Counted {
  OXYGEN_POOLED_COMPONENT(Transform)
public:
  explicit Transform(const int at_x = 0)
    : x(at_x)
  {
  }
  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }
  [[nodiscard]] auto Clone() const -> std::unique_ptr<Component> override
  {
    return std::make_unique<Transform>(*this);
  }

  int x;
};

//! Needs a place. One can ask for all things that have one.
class Lamp final : public Counted {
  OXYGEN_POOLED_COMPONENT(Lamp)
  OXYGEN_COMPONENT_REQUIRES(Transform)
  OXYGEN_COMPONENT_LISTED
public:
  explicit Lamp(const int the_strength = 1)
    : strength(the_strength)
  {
  }
  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }
  [[nodiscard]] auto Clone() const -> std::unique_ptr<Component> override
  {
    return std::make_unique<Lamp>(*this);
  }

  int strength;
  Transform* place { nullptr };

protected:
  auto UpdateDependencies(
    const std::function<Component&(TypeId)>& get_component) noexcept
    -> void override
  {
    place = &static_cast<Transform&>(get_component(Transform::ClassTypeId()));
  }
};

//! Has memory of its own, and needs nothing.
class Settings final : public Counted {
  OXYGEN_COMPONENT(Settings)
public:
  explicit Settings(const int the_volume = 0)
    : volume(the_volume)
  {
  }
  [[nodiscard]] auto IsCloneable() const noexcept -> bool override
  {
    return true;
  }
  [[nodiscard]] auto Clone() const -> std::unique_ptr<Component> override
  {
    return std::make_unique<Settings>(*this);
  }

  int volume;
};

//! There is only one of him.
class Operator final : public Counted {
  OXYGEN_COMPONENT(Operator)
};

//! Opens all of its components.
class Crane : public Composition, public CloneableMixin<Crane> {
  OXYGEN_TYPED(Crane)
public:
  explicit Crane(ComponentStore& store = ComponentStore::OfProcess(),
    const ThingNumber& thing = kNoThingNumber)
    : Composition(store, thing)
  {
  }

  using Composition::AddComponent;
  using Composition::RemoveComponent;
  using Composition::ReplaceComponent;
  using Composition::ShareComponent;

private:
  friend class CloneableMixin<Crane>;
  explicit Crane(const CloneOf& clone)
    : Composition(clone)
  {
  }
};

} // namespace oxygen::composition::testing::harbour
