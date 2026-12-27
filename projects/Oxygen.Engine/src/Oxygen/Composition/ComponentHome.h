//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <shared_mutex>
#include <utility>

#include <Oxygen/Base/Macros.h>

namespace oxygen {
class Component;
}

namespace oxygen::composition {

class ComponentHome;

//! Where a component lies in its home. It means nothing to anybody else.
using ComponentPlace = std::uint64_t;

//! A component that was made, and is in no composition yet.
/*!
 Nobody else can find it. If it is not taken, it is destroyed.
*/
class NewComponent {
public:
  NewComponent(
    ComponentHome& home, const ComponentPlace place, Component& component)
    : home_(&home)
    , place_(place)
    , component_(&component)
  {
  }
  inline ~NewComponent();

  OXYGEN_MAKE_NON_COPYABLE(NewComponent)
  NewComponent(NewComponent&& other) noexcept
    : home_(std::exchange(other.home_, nullptr))
    , place_(other.place_)
    , component_(other.component_)
  {
  }
  auto operator=(NewComponent&&) -> NewComponent& = delete;

  [[nodiscard]] auto Get() const noexcept -> Component& { return *component_; }

  //! Let others see it in its home, and give away the one share in it.
  inline auto Publish() -> ComponentPlace;

private:
  ComponentHome* home_;
  ComponentPlace place_;
  Component* component_;
};

//! Has the components of a `ComponentStore`, and knows who shares them.
/*!
 A composition treats all homes alike, whether components lie next to their kind
 or have memory of their own.
*/
class ComponentHome {
public:
  using Visit = std::function<void(Component&)>;

  ComponentHome() = default;
  virtual ~ComponentHome() = default;

  OXYGEN_MAKE_NON_COPYABLE(ComponentHome)
  OXYGEN_MAKE_NON_MOVABLE(ComponentHome)

  //! Take in a component that somebody else has made, as a clone.
  [[nodiscard]] virtual auto Adopt(std::unique_ptr<Component> component)
    -> NewComponent = 0;

  //! One more composition has the component.
  virtual auto Share(ComponentPlace place) -> void = 0;
  //! One composition less has it. It goes with the last one.
  virtual auto Release(ComponentPlace place) -> void = 0;
  [[nodiscard]] virtual auto IsShared(ComponentPlace place) const -> bool = 0;

  //! Visit it while nobody writes into it, or while nobody else looks at it.
  //! The caller has a scope open.
  virtual auto Read(ComponentPlace place, const Visit& visit) const -> void = 0;
  virtual auto Write(ComponentPlace place, const Visit& visit) -> void = 0;
  //! The lock of `Read` and `Write`. Others may have the same one.
  [[nodiscard]] virtual auto ContentLockOf(ComponentPlace place) const
    -> std::shared_mutex& = 0;

  [[nodiscard]] virtual auto IsEmpty() const -> bool = 0;

private:
  friend class NewComponent;
  virtual auto Publish(ComponentPlace place) -> void = 0;
  virtual auto Discard(ComponentPlace place) -> void = 0;
};

NewComponent::~NewComponent()
{
  if (home_ != nullptr) {
    home_->Discard(place_);
  }
}

auto NewComponent::Publish() -> ComponentPlace
{
  std::exchange(home_, nullptr)->Publish(place_);
  return place_;
}

} // namespace oxygen::composition
