//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <memory>
#include <mutex>
#include <shared_mutex>
#include <utility>

#include <Oxygen/Base/Detail/TableChecks.h>
#include <Oxygen/Base/ReadingDomain.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentHome.h>
#include <Oxygen/Composition/ComponentsApart.h>

namespace oxygen::composition {

// The place of a piece is its address.
// NOLINTBEGIN(*-reinterpret-cast,performance-no-int-to-ptr)

auto ComponentsApart::PieceAt(const ComponentPlace place) -> Piece&
{
  return *reinterpret_cast<Piece*>(place);
}

auto ComponentsApart::Keep(std::unique_ptr<Piece> piece) -> NewComponent
{
  ++count_;
  auto* const kept = piece.release();
  return { *this, reinterpret_cast<ComponentPlace>(kept), kept->Get() };
}

// NOLINTEND(*-reinterpret-cast,performance-no-int-to-ptr)

auto ComponentsApart::Adopt(std::unique_ptr<Component> component)
  -> NewComponent
{
  return Keep(std::make_unique<Adopted>(std::move(component)));
}

auto ComponentsApart::Share(const ComponentPlace place) -> void
{
  PieceAt(place).owners.fetch_add(1);
}

auto ComponentsApart::Release(const ComponentPlace place) -> void
{
  if (PieceAt(place).owners.fetch_sub(1) == 1) {
    readers_.Retire(*this, place);
  }
}

auto ComponentsApart::IsShared(const ComponentPlace place) const -> bool
{
  return PieceAt(place).owners.load() > 1;
}

auto ComponentsApart::Read(const ComponentPlace place, const Visit& visit) const
  -> void
{
  auto& piece = PieceAt(place);
#ifndef NDEBUG
  const detail::LockedAccessCheck check(&piece, place);
#endif
  const std::shared_lock lock(piece.content);
  visit(piece.Get());
}

auto ComponentsApart::Write(const ComponentPlace place, const Visit& visit)
  -> void
{
  auto& piece = PieceAt(place);
#ifndef NDEBUG
  const detail::LockedAccessCheck check(&piece, place);
#endif
  const std::unique_lock lock(piece.content);
  visit(piece.Get());
}

auto ComponentsApart::ContentLockOf(const ComponentPlace place) const
  -> std::shared_mutex&
{
  auto& piece = PieceAt(place);
#ifndef NDEBUG
  detail::LockedAccessCheck::ExpectNone(&piece, place);
#endif
  return piece.content;
}

auto ComponentsApart::IsEmpty() const -> bool { return count_ == 0; }

auto ComponentsApart::Destroy(const Item item) -> void
{
  const std::unique_ptr<Piece> last(&PieceAt(item));
  --count_;
}

// Nobody can go over these components, so there is nothing to hide before.
auto ComponentsApart::Publish(ComponentPlace /*place*/) -> void { }

auto ComponentsApart::Discard(const ComponentPlace place) -> void
{
  Destroy(place);
}

} // namespace oxygen::composition
