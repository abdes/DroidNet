//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <atomic>
#include <memory>
#include <shared_mutex>
#include <span>
#include <thread>
#include <unordered_map>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ReadingDomain.h>
#include <Oxygen/Base/ResourceHandle.h>
#include <Oxygen/Base/ResourceTable.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentHome.h>
#include <Oxygen/Composition/ComponentTable.h>
#include <Oxygen/Composition/ComponentsApart.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Composition/api_export.h>

namespace oxygen {

//! Says which thing of a `ComponentStore` it is. For a node it is its handle.
using ThingNumber = ResourceHandle;

//! For things that belong to nobody. They are in no list.
inline constexpr ThingNumber kNoThingNumber { ThingNumber::kInvalidIndex };

namespace composition {

  //! All that a composition has to know of a component type.
  /*!
   With it, a composition can keep, clone and destroy components of a class that
   it has never seen. The module of the class gives it, and has to stay loaded
   while there are components of it.
  */
  struct ComponentType {
    TypeId id;
    std::span<const TypeId> needs;
    bool is_listed;
    //! Null for a type whose components have memory of their own.
    auto (*make_table)(ReadingDomain& readers)
      -> std::unique_ptr<ComponentHome>;
  };

  template <IsTyped T>
    requires IsComponent<T>
  [[nodiscard]] auto ComponentTypeOf() -> const ComponentType&
  {
    static const auto type = []() -> ComponentType {
      ComponentType result {
        .id = T::ClassTypeId(),
        .needs = {},
        .is_listed = IsListedComponent<T>,
        .make_table = nullptr,
      };
      if constexpr (IsComponentWithDependencies<T>) {
        result.needs = T::ClassDependencies();
      }
      if constexpr (IsPooledComponent<T>) {
        result.make_table
          = [](ReadingDomain& readers) -> std::unique_ptr<ComponentHome> {
          return std::make_unique<ComponentTable<T>>(readers);
        };
      }
      return result;
    }();
    return type;
  }

} // namespace composition

//! What a group of things has in common, as the nodes of a scene.
/*!
 It has the components of these things, and knows who has what. Two scenes have
 two of them, and never mix. When it ends, all its components have gone before.

 One reading scope, opened with `Readers()`, is good for everything in it: its
 tables, its lists, and the components with memory of their own.

 Everything can be called from any thread. Who may change the things is said
 with `BelongsTo`.
*/
class ComponentStore {
public:
  OXGN_COM_API ComponentStore();
  OXGN_COM_API ~ComponentStore();

  OXYGEN_MAKE_NON_COPYABLE(ComponentStore)
  OXYGEN_MAKE_NON_MOVABLE(ComponentStore)

  //! The store of all things that belong to nobody.
  OXGN_COM_NDAPI static auto OfProcess() -> ComponentStore&;

  [[nodiscard]] auto Readers() noexcept -> ReadingDomain& { return readers_; }

  //! The components of this type, next to each other. It is made when it is
  //! first asked for.
  template <IsPooledComponent T>
  [[nodiscard]] auto TableOf() -> ComponentTable<T>&
  {
    return static_cast<ComponentTable<T>&>(
      HomeOf(composition::ComponentTypeOf<T>()));
  }

  //! Visit each thing that has a component of this type, with the component.
  /*!
   It never looks at a thing that has none. A component that several things
   share is visited with each of them.

   @param visit Gets the `ThingNumber` and the component.
  */
  template <IsListedComponent T, typename Visit>
  auto ForEach(const ReadingScope& scope, const Visit& visit) const -> void
  {
    if (const auto* const list = FindList(T::ClassTypeId())) {
      list->ForEach(scope, [&](const Row& row) -> void {
        visit(row.thing, static_cast<T&>(*row.component));
      });
    }
  }

  //! From now on, only this thread may add, remove and replace components.
  /*!
   A debug build stops the program when another one does. Whoever only looks may
   do so on any thread. A default `std::thread::id` opens it to all again.
  */
  auto BelongsTo(const std::thread::id thread) -> void { owner_ = thread; }

  //=== For compositions ===--------------------------------------------------//

  OXGN_COM_NDAPI auto HomeOf(const composition::ComponentType& type)
    -> composition::ComponentHome&;
  [[nodiscard]] auto Apart() noexcept -> composition::ComponentsApart&
  {
    return apart_;
  }

  //! Note that a thing has a component. The result is needed to forget it.
  OXGN_COM_NDAPI auto AddToList(TypeId type, const ThingNumber& thing,
    Component& component) -> ResourceHandle;
  OXGN_COM_API auto RemoveFromList(TypeId type, const ResourceHandle& row)
    -> void;

  OXGN_COM_API auto ExpectOwner() const -> void;

private:
  struct Row {
    ThingNumber thing;
    Component* component;
  };
  using List = ResourceTable<Row>;

  OXGN_COM_NDAPI auto FindList(TypeId type) const -> const List*;
  [[nodiscard]] auto ListOf(TypeId type) -> List&;

  // One for each type. It is only there when it could be made.
  template <typename T>
  using ForTypes = std::unordered_map<TypeId, std::unique_ptr<T>>;
  template <typename T, typename Make>
  auto FindOrMake(ForTypes<T>& all, TypeId type, const Make& make) -> T&;

  ReadingDomain readers_; // ends after all that is looked at
  composition::ComponentsApart apart_ { readers_ };

  mutable std::shared_mutex mutex_; // for the two maps
  ForTypes<composition::ComponentHome> tables_;
  ForTypes<List> lists_;

  std::atomic<std::thread::id> owner_;
};

} // namespace oxygen
