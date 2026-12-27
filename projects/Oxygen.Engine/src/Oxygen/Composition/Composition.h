//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <array>
#include <atomic>
#include <concepts>
#include <cstddef>
#include <functional>
#include <iosfwd>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ReadingDomain.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentHome.h>
#include <Oxygen/Composition/ComponentStore.h>
#include <Oxygen/Composition/ComponentTable.h>
#include <Oxygen/Composition/Object.h>
#include <Oxygen/Composition/Typed.h>
#include <Oxygen/Composition/TypedObject.h>
#include <Oxygen/Composition/api_export.h>

namespace oxygen {

//! What is to happen to the components of a thing.
struct ComponentChange {
  std::optional<TypeId> comes; //!< What is added, or put in for another one.
  std::optional<TypeId> goes; //!< What is removed, or replaced.
};

//! A thing that is made of components, at most one of each type.
/*!
 To ask a thing for its components is open to all. To change them is for its
 class, which can open that too, and which is asked with `Allows` before each
 change.

 Three things are always true:

 - A component keeps its address until it is destroyed.
 - What a component needs is there before it, stays as long as it does, and goes
   after it.
 - A component lives as long as a thing has it. A copy of a thing has the same
   components, and a clone has its own.

 ### How long a reference is good

 `GetComponent` gives a plain reference. It is good until this component is
 removed or replaced. The thread that changes the thing knows when that is. Any
 other thread uses `FindComponent` with a scope, `ReadComponent` or
 `WriteComponent`. Work that goes on over many frames asks the thing again each
 time.

 ### Threads

 To find a component takes no lock. Threads that change the same thing do so one
 after the other. Nobody may use a thing while it is moved, assigned to or
 destroyed, and nobody may change it while it is copied or cloned.

 Constructors and destructors of components run without a lock, so they may ask
 the thing, or change it.

 If a change is refused or fails, it throws, and the thing is as it was.

 @see Component, ComponentStore
*/
class Composition : public virtual Object {
  OXYGEN_TYPED(Composition)

public:
  OXGN_COM_API ~Composition() noexcept override;

  template <IsTyped T> [[nodiscard]] auto HasComponent() const -> bool
  {
    return ComponentAt(T::ClassTypeId()) != nullptr;
  }

  //! For a component that must be there.
  /*!
   @throw ComponentError when it is not there. The error names the type.
  */
  template <IsTyped T> [[nodiscard]] auto GetComponent() const -> const T&
  {
    return static_cast<const T&>(ExpectComponent(T::ClassTypeId()));
  }
  //! @copydoc GetComponent
  template <IsTyped T> [[nodiscard]] auto GetComponent() -> T&
  {
    return static_cast<T&>(ExpectComponent(T::ClassTypeId()));
  }

  //! The component, or null. It stays for as long as the scope.
  /*!
   @param scope One of the readers of the `ComponentStore` of this thing.
  */
  template <IsTyped T>
  [[nodiscard]] auto FindComponent(const ReadingScope& scope) const -> T*
  {
    ExpectScopeOfStore(scope);
    return static_cast<T*>(ComponentAt(T::ClassTypeId()));
  }

  //! Look at the component while nobody writes into it.
  /*!
   @param use Gets the component. It must not ask for this lock again.
   @return False when there is none. Then `use` is not called.
  */
  template <IsTyped T, std::invocable<const T&> Use>
  auto ReadComponent(Use&& use) const -> bool
  {
    return ReadComponentAt(
      T::ClassTypeId(), [&](const Component& component) -> void {
        std::forward<Use>(use)(static_cast<const T&>(component));
      });
  }

  //! Change the component while nobody else looks at it with a lock.
  //! @copydetails ReadComponent
  template <IsTyped T, std::invocable<T&> Use>
  auto WriteComponent(Use&& use) -> bool
  {
    return WriteComponentAt(
      T::ClassTypeId(), [&](Component& component) -> void {
        std::forward<Use>(use)(static_cast<T&>(component));
      });
  }

  OXGN_COM_NDAPI auto HasComponents() const noexcept -> bool;

  //! It was removed from where others found it, and may live on for a while.
  /*!
   It keeps its components, and is in no list of its store any more. A
   `ResourceTable` of things calls this.
  */
  OXGN_COM_API auto OnRemoved() -> void;

  //! The store that has the components of this thing.
  [[nodiscard]] auto GetComponentStore() const noexcept -> ComponentStore&
  {
    return *store_;
  }

  //! Show the thing with all its components, and what each of them needs.
  OXGN_COM_API auto PrintComponents(std::ostream& out) const -> void;
  //! The same, into the log.
  OXGN_COM_API auto LogComponents() const -> void;

protected:
  //! Says that a constructor makes a clone, and where.
  struct CloneOf {
    // It only lives while the constructor runs.
    // NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
    const Composition& original;
    ComponentStore& store;
    // NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)
    ThingNumber thing;
  };

  //! @param store Has the components of this thing.
  //! @param thing Says which one it is, for the lists of the store.
  OXGN_COM_API explicit Composition(
    ComponentStore& store = ComponentStore::OfProcess(),
    ThingNumber thing = kNoThingNumber);

  //! A copy: it has the same components, and no thing number.
  OXGN_COM_API Composition(const Composition& other);
  OXGN_COM_API auto operator=(const Composition& other) -> Composition&;

  OXGN_COM_API Composition(Composition&& other) noexcept;
  OXGN_COM_API auto operator=(Composition&& other) noexcept -> Composition&;

  //! A clone: it has components of its own, which begin alike.
  /*!
   @throw ComponentError when a component cannot be cloned. The error names it.
  */
  OXGN_COM_API explicit Composition(const CloneOf& clone);

  //! Whether this change may happen. A class says no to what it does not allow.
  /*!
   It may ask for components with `HasComponent` and `GetComponent`, and must
   not change them. It is asked before the change, and once more when a new
   component goes in. A class below another one also asks the one above.
  */
  [[nodiscard]] virtual auto Allows(const ComponentChange& /*change*/) const
    -> bool
  {
    return true;
  }

  //! Make a component, and give it to this thing.
  /*!
   @param args For the constructor of the component, or a `std::unique_ptr` to
   one that has been made already.

   @throw ComponentError when there is one of this type, when something that it
   needs is missing, when the thing does not allow it, or when the pointer has
   no component of this type.
  */
  template <IsComponent T, typename... Args>
    requires IsTyped<T>
  auto AddComponent(Args&&... args) -> T&
  {
    const auto& type = composition::ComponentTypeOf<T>();
    ExpectCanAdd(type);
    return static_cast<T&>(
      Add(type, MakeComponent<T>(std::forward<Args>(args)...)));
  }

  //! Take a component away from this thing. Does nothing when there is none.
  /*!
   @throw ComponentError when another component needs it, or when the thing does
   not allow it.
  */
  template <IsComponent T>
    requires IsTyped<T>
  auto RemoveComponent() -> void
  {
    Remove(T::ClassTypeId());
  }

  //! Put a new component in the place of an old one, of the same type or not.
  /*!
   Components that need the old one are told, if the new one has the same type.
   This waits until nobody has locked access to them.

   @throw ComponentError when there is no old one, for all reasons for which the
   old one cannot be removed or the new one not be added, and when a component
   that needs the old one is shared with another thing.
  */
  template <IsComponent Old, IsComponent New = Old, typename... Args>
    requires IsTyped<Old> && IsTyped<New>
  auto ReplaceComponent(Args&&... args) -> New&
  {
    const auto old_type = Old::ClassTypeId();
    const auto& type = composition::ComponentTypeOf<New>();
    ExpectCanReplaceNow(old_type, type);
    return static_cast<New&>(
      Replace(old_type, type, MakeComponent<New>(std::forward<Args>(args)...)));
  }

  //! Have the same component as another thing.
  /*!
   What the component needs has to be shared before.

   @throw ComponentError when the other one has no such component, when this one
   has one already, when both do not have the same of all that it needs, when
   the thing does not allow it, or when they are in two stores.
  */
  template <IsComponent T>
    requires IsTyped<T>
  auto ShareComponent(const Composition& from) -> T&
  {
    return static_cast<T&>(Share(T::ClassTypeId(), from));
  }

private:
  //=== Entries ===-----------------------------------------------------------//

  // An entry keeps its type for as long as the thing lives, and is empty when
  // the thing has no such component. So whoever finds the entry of a type gets
  // a component of this type or nothing, and needs no lock.
  // The share that a thing has in a component.
  struct EntryShare {
    const composition::ComponentType* description { nullptr };
    composition::ComponentPlace place { 0 };
    ResourceHandle row { ResourceHandle::kInvalidIndex };
  };
  struct Entry {
    std::atomic<TypeId> type { kInvalidTypeId };
    std::atomic<Component*> component { nullptr };
    EntryShare part; // under the mutex
  };

  // What a component needs always comes before it: it had to be there when the
  // entry was made, and entries never move or go away.
  class Entries {
  public:
    Entries() = default;
    OXGN_COM_API ~Entries();
    OXYGEN_MAKE_NON_COPYABLE(Entries)
    OXYGEN_MAKE_NON_MOVABLE(Entries)

    [[nodiscard]] auto Find(const TypeId type) const noexcept -> Entry*
    {
      return FirstOf([type](const Entry& entry) -> bool {
        return entry.type.load(std::memory_order_acquire) == type;
      });
    }
    //! Makes one when there is none.
    OXGN_COM_NDAPI auto At(TypeId type) -> Entry&;
    //! Visits those that have a component, in their order.
    template <typename Visit> auto ForEach(const Visit& visit) const -> void
    {
      static_cast<void>(FirstOf([&](Entry& entry) -> bool {
        if (entry.component.load() != nullptr) {
          visit(entry);
        }
        return false; // on to the next
      }));
    }
    //! The last one that has a component, or null.
    [[nodiscard]] auto Last() const noexcept -> Entry*
    {
      Entry* last { nullptr };
      ForEach([&](Entry& entry) -> void { last = &entry; });
      return last;
    }
    OXGN_COM_API auto TakeAllFrom(Entries& other) noexcept -> void;

  private:
    static constexpr std::size_t kInBlock { 6 };
    struct Block {
      std::array<Entry, kInBlock> entries;
      std::atomic<Block*> next { nullptr };
    };

    // Stops at the first that has no type yet: there are no others after it.
    template <typename Accept>
    [[nodiscard]] auto FirstOf(const Accept& accept) const -> Entry*
    {
      for (auto* block = &first_; block != nullptr;
        block = block->next.load(std::memory_order_acquire)) {
        for (auto& entry : block->entries) {
          if (accept(entry)) {
            return &entry;
          }
          if (entry.type.load(std::memory_order_acquire) == kInvalidTypeId) {
            return nullptr;
          }
        }
      }
      return nullptr;
    }

    mutable Block first_;
  };

  //=== Find ===--------------------------------------------------------------//

  [[nodiscard]] auto ComponentAt(const TypeId type) const noexcept -> Component*
  {
    const auto* const entry = entries_.Find(type);
    return entry != nullptr ? entry->component.load() : nullptr;
  }
  OXGN_COM_NDAPI auto ExpectComponent(TypeId type) const -> Component&;
  OXGN_COM_API auto ExpectScopeOfStore(const ReadingScope& scope) const -> void;

  // Where a component lies. There is no home when the thing has none.
  struct Reached {
    composition::ComponentHome* home { nullptr };
    composition::ComponentPlace place { 0 };
  };
  [[nodiscard]] auto Reach(TypeId type) const -> Reached;
  // Goes on until it had the lock of the component that is there.
  template <typename Use, typename Access>
  auto VisitComponentAt(TypeId type, const Use& use, const Access& access) const
    -> bool;
  OXGN_COM_API auto ReadComponentAt(TypeId type,
    const std::function<void(const Component&)>& use) const -> bool;
  OXGN_COM_API auto WriteComponentAt(
    TypeId type, const std::function<void(Component&)>& use) -> bool;

  //=== Make ===--------------------------------------------------------------//

  template <typename T, typename Arg>
  static constexpr bool kIsMadeAlready
    = std::is_same_v<std::remove_cvref_t<Arg>, std::unique_ptr<T>>
    || std::is_same_v<std::remove_cvref_t<Arg>, std::unique_ptr<Component>>;

  template <typename T, typename... Args>
  auto MakeComponent(Args&&... args) -> composition::NewComponent
  {
    if constexpr (sizeof...(Args) == 1 && (kIsMadeAlready<T, Args> && ...)) {
      return AdoptComponent(
        composition::ComponentTypeOf<T>(), std::forward<Args>(args)...);
    } else {
      // NOLINTNEXTLINE(*-array-to-pointer-decay): the component takes a text.
      const auto make = [&]() -> T { return T(std::forward<Args>(args)...); };
      if constexpr (IsPooledComponent<T>) {
        return store_->TableOf<T>().Make(make);
      } else {
        return store_->Apart().Make<T>(make);
      }
    }
  }
  OXGN_COM_NDAPI auto AdoptComponent(const composition::ComponentType& type,
    std::unique_ptr<Component> component) const -> composition::NewComponent;

  //=== Change ===------------------------------------------------------------//

  // All is checked before a component is made, and once more under the mutex,
  // since its constructor or another thread may have changed the thing.
  OXGN_COM_API auto ExpectCanAdd(const composition::ComponentType& type) const
    -> void;
  OXGN_COM_API auto ExpectCanReplaceNow(
    TypeId old_type, const composition::ComponentType& type) const -> void;
  auto ExpectCanReplace(
    TypeId old_type, const composition::ComponentType& type) const -> void;
  auto ExpectCanRemove(TypeId type) const -> void;
  auto ExpectAllowed(const ComponentChange& change) const -> void;
  auto ExpectNeedsOf(const composition::ComponentType& type,
    std::optional<TypeId> leaving) const -> void;

  OXGN_COM_API auto Add(const composition::ComponentType& type,
    composition::NewComponent component) -> Component&;
  OXGN_COM_API auto Remove(TypeId type) -> void;
  OXGN_COM_API auto Replace(TypeId old_type,
    const composition::ComponentType& type, composition::NewComponent component)
    -> Component&;
  OXGN_COM_API auto Share(TypeId type, const Composition& from) -> Component&;

  // A change goes in this order, so that it is done or not done. First comes
  // all that can fail: to have an entry, and to prepare the component.
  auto Prepare(const composition::ComponentType& type,
    composition::NewComponent& component) const -> EntryShare;
  [[nodiscard]] auto AddToList(const composition::ComponentType& type,
    Component& component) const -> ResourceHandle;
  // Then the entries change.
  static auto TakeOut(Entry& entry) -> EntryShare;
  static auto PutIn(Entry& entry, EntryShare part, Component& component)
    -> void;
  // At last, and without the mutex, since destructors run: they may ask the
  // thing, or change it.
  auto LetGo(const EntryShare& part) const -> void;

  auto ShareInto(Entry& entry, const Entry& theirs) const -> void;
  // Whoever has locked access to a component may go on to change this thing. So
  // whoever needs both locks takes that of the component first.
  struct ReplaceLocks {
    // Given back last: until then nobody takes away the components whose locks
    // the others are.
    std::unique_lock<std::shared_mutex> entries;
    std::vector<std::unique_lock<std::shared_mutex>> contents;
  };
  [[nodiscard]] auto LockToReplace(TypeId type) const -> ReplaceLocks;
  [[nodiscard]] auto ContentLocksOfThoseWhoNeed(TypeId type) const
    -> std::vector<std::shared_mutex*>;

  auto TellOfItsNeeds(Component& component) const -> void;
  [[nodiscard]] auto WhoNeeds(TypeId type) const -> std::vector<Entry*>;

  auto ShareAll(const Composition& other) -> void;
  auto CloneAll(const Composition& original) -> void;
  auto RemoveAll() noexcept -> void;

  //=== Show ===--------------------------------------------------------------//

  [[nodiscard]] auto Describe() const -> std::vector<std::string>;

  ComponentStore* store_;
  ThingNumber thing_;
  Entries entries_;
  mutable std::shared_mutex mutex_; // for whoever changes the entries
};

//! Specifies the requirements on a type to be considered as a Composition.
template <typename T>
concept IsComposition = std::derived_from<T, Composition>;

//! Lets things of a class be cloned.
/*!
 The class has a constructor that takes a `CloneOf`, and gives it to
 `Composition`:

 ```cpp
 class Crane : public Composition, public CloneableMixin<Crane> {
   OXYGEN_TYPED(Crane)
   friend class CloneableMixin<Crane>;
   explicit Crane(const CloneOf& clone) : Composition(clone) { }
   // ...
 };
 ```

 Each component has to be cloneable too.
*/
template <typename Derived> class CloneableMixin {
public:
  //! Make a clone that has its components in this store, under this number.
  [[nodiscard]] auto CloneInto(ComponentStore& store,
    const ThingNumber& thing = kNoThingNumber) const -> std::unique_ptr<Derived>
  {
    static_assert(IsComposition<Derived>, "only compositions have components");
    const typename Derived::CloneOf clone {
      .original = Self(),
      .store = store,
      .thing = thing,
    };
    // The constructor belongs to the class, and make_unique could not call it.
    return std::unique_ptr<Derived>(new Derived(clone));
  }

  //! Make a clone that has its components where the original has them.
  [[nodiscard]] auto Clone() const -> std::unique_ptr<Derived>
  {
    return CloneInto(Self().GetComponentStore());
  }

private:
  friend Derived;
  CloneableMixin() = default;

  [[nodiscard]] auto Self() const -> const Derived&
  {
    return static_cast<const Derived&>(*this);
  }
};

} // namespace oxygen
