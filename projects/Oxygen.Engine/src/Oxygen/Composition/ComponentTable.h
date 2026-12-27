//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <memory>
#include <shared_mutex>
#include <type_traits>
#include <utility>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ReadingDomain.h>
#include <Oxygen/Base/ResourceHandle.h>
#include <Oxygen/Base/ResourceTable.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentHome.h>
#include <Oxygen/Composition/TypeQueries.h>

namespace oxygen {

//! The components of one type in one `ComponentStore`, next to each other.
/*!
 Everybody can look at them, through `Components`. Only a composition adds and
 removes. A component is here once, however many things share it.

 @see ComponentStore, ResourceTable
*/
template <IsPooledComponent T>
class ComponentTable final : public composition::ComponentHome {
  using ComponentPlace = composition::ComponentPlace;
  using NewComponent = composition::NewComponent;

public:
  explicit ComponentTable(ReadingDomain& readers)
    : table_(kKind, 0, readers)
  {
  }

  [[nodiscard]] auto Components() const noexcept -> const ResourceTable<T>&
  {
    return table_;
  }

  //! @param make Returns the component.
  template <typename Maker>
  [[nodiscard]] auto Make(const Maker& make) -> NewComponent
  {
    const auto prepared = table_.PrepareWith(
      [&](const ResourceHandle& /*handle*/) -> T { return make(); });
    return { *this, prepared.handle.Handle(), *prepared.item };
  }

  [[nodiscard]] auto Adopt(std::unique_ptr<Component> component)
    -> NewComponent override
  {
    static_assert(std::is_move_constructible_v<T>,
      "a component that is cloned into a table is moved there");
    const auto typed = As<T>(*component);
    CHECK_F(static_cast<bool>(typed), "a table of {} cannot take in a {}",
      T::ClassTypeNamePretty(), component->GetTypeNamePretty());
    return Make([&]() -> T { return std::move(*typed); });
  }

  auto Share(const ComponentPlace place) -> void override
  {
    table_.Share(HandleOf(place));
  }
  auto Release(const ComponentPlace place) -> void override
  {
    table_.Erase(HandleOf(place));
  }
  [[nodiscard]] auto IsShared(const ComponentPlace place) const -> bool override
  {
    return table_.OwnerCount(HandleOf(place)) > 1;
  }
  auto Read(const ComponentPlace place, const Visit& visit) const
    -> void override
  {
    // A visitor of components is given what it can write into, and promises not
    // to. The table is asked for the lock of a reader.
    table_.Read(HandleOf(place), [&](const T& component) -> void {
      visit(const_cast<T&>(component)); // NOLINT(*-const-cast)
    });
  }
  auto Write(const ComponentPlace place, const Visit& visit) -> void override
  {
    table_.Write(HandleOf(place), visit);
  }
  [[nodiscard]] auto ContentLockOf(const ComponentPlace place) const
    -> std::shared_mutex& override
  {
    return table_.ContentLockOf(HandleOf(place));
  }
  [[nodiscard]] auto IsEmpty() const -> bool override
  {
    return table_.IsEmpty();
  }

private:
  // Handles of components never leave their composition, so nobody asks what
  // kind of item they are for.
  static constexpr ResourceHandle::ResourceTypeT kKind { 0 };

  static auto HandleOf(const ComponentPlace place) -> ResourceHandle
  {
    return ResourceHandle::FromHandle(place);
  }

  auto Publish(const ComponentPlace place) -> void override
  {
    table_.Publish(HandleOf(place));
  }
  auto Discard(const ComponentPlace place) -> void override
  {
    table_.Discard(HandleOf(place));
  }

  ResourceTable<T> table_;
};

} // namespace oxygen
