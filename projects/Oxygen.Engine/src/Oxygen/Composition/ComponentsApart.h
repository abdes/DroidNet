//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <shared_mutex>
#include <utility>

#include <Oxygen/Base/Macros.h>
#include <Oxygen/Base/ReadingDomain.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentHome.h>
#include <Oxygen/Composition/api_export.h>

namespace oxygen::composition {

//! The components that have memory of their own, each in its own piece.
/*!
 For types of which there are few. Components of all types can be here.
*/
class ComponentsApart final : public ComponentHome, public ItemKeeper {
public:
  explicit ComponentsApart(ReadingDomain& readers)
    : readers_(readers)
  {
  }

  //! @param make Returns the component.
  template <typename T, typename Maker>
  [[nodiscard]] auto Make(const Maker& make) -> NewComponent
  {
    return Keep(std::make_unique<MadeHere<T>>(make));
  }

  OXGN_COM_NDAPI auto Adopt(std::unique_ptr<Component> component)
    -> NewComponent override;

  OXGN_COM_API auto Share(ComponentPlace place) -> void override;
  OXGN_COM_API auto Release(ComponentPlace place) -> void override;
  OXGN_COM_NDAPI auto IsShared(ComponentPlace place) const -> bool override;
  OXGN_COM_API auto Read(ComponentPlace place, const Visit& visit) const
    -> void override;
  OXGN_COM_API auto Write(ComponentPlace place, const Visit& visit)
    -> void override;
  OXGN_COM_NDAPI auto ContentLockOf(ComponentPlace place) const
    -> std::shared_mutex& override;
  OXGN_COM_NDAPI auto IsEmpty() const -> bool override;

  OXGN_COM_API auto Destroy(Item item) -> void override;

private:
  // One piece of memory, with the component and what has to be known about it.
  class Piece {
  public:
    Piece() = default;
    virtual ~Piece() = default;
    OXYGEN_MAKE_NON_COPYABLE(Piece)
    OXYGEN_MAKE_NON_MOVABLE(Piece)

    [[nodiscard]] virtual auto Get() -> Component& = 0;

    std::atomic<std::uint32_t> owners { 1 };
    std::shared_mutex content; // for locked access
  };

  template <typename T> class MadeHere final : public Piece {
  public:
    template <typename Maker>
    explicit MadeHere(const Maker& make)
      : component_(make())
    {
    }
    [[nodiscard]] auto Get() -> Component& override { return component_; }

  private:
    T component_;
  };

  class Adopted final : public Piece {
  public:
    explicit Adopted(std::unique_ptr<Component> component)
      : component_(std::move(component))
    {
    }
    [[nodiscard]] auto Get() -> Component& override { return *component_; }

  private:
    std::unique_ptr<Component> component_;
  };

  static auto PieceAt(ComponentPlace place) -> Piece&;
  OXGN_COM_NDAPI auto Keep(std::unique_ptr<Piece> piece) -> NewComponent;

  OXGN_COM_API auto Publish(ComponentPlace place) -> void override;
  OXGN_COM_API auto Discard(ComponentPlace place) -> void override;

  ReadingDomain& readers_;
  std::atomic<std::size_t> count_ { 0 };
};

} // namespace oxygen::composition
