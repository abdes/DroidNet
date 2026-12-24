//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <memory>
#include <mutex>
#include <ranges>
#include <shared_mutex>
#include <sstream>
#include <thread>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ResourceHandle.h>
#include <Oxygen/Base/TrulyGlobal.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentHome.h>
#include <Oxygen/Composition/ComponentStore.h>
#include <Oxygen/Composition/Typed.h>

using oxygen::ComponentStore;
using oxygen::OtherCopies;
using oxygen::ResourceHandle;
using oxygen::TypeId;
using oxygen::composition::ComponentHome;
using oxygen::composition::ComponentType;

OXYGEN_TRULY_GLOBAL(ComponentStore, 1)

auto ComponentStore::OfProcess() -> ComponentStore&
{
  return oxygen::GetTrulySingleInstance<ComponentStore>(
    kComponentStoreEntry, OtherCopies::kRefuse);
}

ComponentStore::ComponentStore() = default;

ComponentStore::~ComponentStore()
{
  readers_.Collect();
  DCHECK_F(apart_.IsEmpty()
      && std::ranges::all_of(tables_ | std::views::values,
        [](const auto& table) -> bool { return table->IsEmpty(); }),
    "a ComponentStore ends before the things that have their components in it");
}

template <typename T, typename Make>
auto ComponentStore::FindOrMake(
  ForTypes<T>& all, const TypeId type, const Make& make) -> T&
{
  {
    const std::shared_lock lock(mutex_);
    if (const auto found = all.find(type); found != all.end()) {
      return *found->second;
    }
  }
  const std::unique_lock lock(mutex_);
  if (const auto found = all.find(type); found != all.end()) {
    return *found->second;
  }
  return *all.emplace(type, make()).first->second;
}

auto ComponentStore::HomeOf(const ComponentType& type) -> ComponentHome&
{
  if (type.make_table == nullptr) {
    return apart_;
  }
  return FindOrMake(
    tables_, type.id, [&] -> auto { return type.make_table(readers_); });
}

auto ComponentStore::ListOf(const TypeId type) -> List&
{
  return FindOrMake(lists_, type, [&] -> auto {
    return std::make_unique<List>(ResourceHandle::ResourceTypeT { 0 },
      ResourceHandle::CustomT { 0 }, readers_);
  });
}

auto ComponentStore::AddToList(const TypeId type, const ThingNumber& thing,
  Component& component) -> ResourceHandle
{
  return ListOf(type).Emplace(thing, &component);
}

auto ComponentStore::RemoveFromList(
  const TypeId type, const ResourceHandle& row) -> void
{
  ListOf(type).Erase(row);
}

auto ComponentStore::FindList(const TypeId type) const -> const List*
{
  const std::shared_lock lock(mutex_);
  const auto found = lists_.find(type);
  return found != lists_.end() ? found->second.get() : nullptr;
}

auto ComponentStore::ExpectOwner() const -> void
{
#ifndef NDEBUG
  const auto owner = owner_.load();
  const auto here = std::this_thread::get_id();
  if (owner != std::thread::id {} && owner != here) {
    std::ostringstream threads;
    threads << here << ", but the things belong to thread " << owner;
    ABORT_F("components are changed on thread {}", threads.str());
  }
#endif
}
