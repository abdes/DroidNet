//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <ostream>
#include <ranges>
#include <shared_mutex>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <fmt/base.h>
#include <fmt/format.h>
#include <fmt/ranges.h>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ReadingDomain.h>
#include <Oxygen/Base/ResourceHandle.h>
#include <Oxygen/Composition/Component.h>
#include <Oxygen/Composition/ComponentHome.h>
#include <Oxygen/Composition/ComponentStore.h>
#include <Oxygen/Composition/Composition.h>
#include <Oxygen/Composition/ObjectMetadata.h>
#include <Oxygen/Composition/TypeSystem.h>
#include <Oxygen/Composition/Typed.h>

using oxygen::Component;
using oxygen::ComponentError;
using oxygen::Composition;
using oxygen::ReadingScope;
using oxygen::ResourceHandle;
using oxygen::TypeId;
using oxygen::composition::ComponentType;
using oxygen::composition::NewComponent;

namespace {

auto NameOf(const TypeId type) -> std::string_view
{
  return oxygen::TypeRegistry::Get().GetTypeNamePretty(type);
}

template <typename... Names>
[[noreturn]] auto Refuse(
  const fmt::format_string<Names...> why, Names&&... names) -> void
{
  throw ComponentError(fmt::format(why, std::forward<Names>(names)...));
}

auto Needs(const ComponentType& type, const TypeId other) -> bool
{
  return std::ranges::contains(type.needs, other);
}

using Lock = std::unique_lock<std::shared_mutex>;

//! It never waits for one while it has another, so it cannot be part of a
//! circle in which everybody waits for the next.
auto LockAll(const std::vector<std::shared_mutex*>& all) -> std::vector<Lock>
{
  std::vector<Lock> locks;
  locks.reserve(all.size());
  for (auto wait_for = all.begin(); wait_for != all.end();) {
    locks.emplace_back(**wait_for);
    const auto busy = std::ranges::find_if(all, [&](auto* const mutex) -> bool {
      if (mutex == *wait_for) {
        return false;
      }
      Lock lock(*mutex, std::try_to_lock);
      if (lock) {
        locks.push_back(std::move(lock));
        return false;
      }
      return true;
    });
    if (busy == all.end()) {
      break;
    }
    locks.clear();
    wait_for = busy;
  }
  return locks;
}

} // namespace

//=== Entries ===-------------------------------------------------------------//

// These are plain pointers, because whoever finds a component goes through the
// blocks without a lock.
//
// NOLINTBEGIN(cppcoreguidelines-owning-memory)

Composition::Entries::~Entries()
{
  for (auto* block = first_.next.load(); block != nullptr;) {
    delete std::exchange(block, block->next.load());
  }
}

auto Composition::Entries::At(const TypeId type) -> Entry&
{
  for (auto* block = &first_;; block = block->next.load()) {
    for (auto& entry : block->entries) {
      const auto its_type = entry.type.load();
      if (its_type == type || its_type == kInvalidTypeId) {
        return entry;
      }
    }
    if (block->next.load() == nullptr) {
      block->next.store(new Block, std::memory_order_release);
    }
  }
}

// NOLINTEND(cppcoreguidelines-owning-memory)

auto Composition::Entries::TakeAllFrom(Entries& other) noexcept -> void
{
  for (auto&& [mine, theirs] :
    std::views::zip(first_.entries, other.first_.entries)) {
    mine.type.store(theirs.type.exchange(kInvalidTypeId));
    mine.component.store(theirs.component.exchange(nullptr));
    mine.part = std::exchange(theirs.part, {});
  }
  DCHECK_F(first_.next.load() == nullptr, "only a new thing can take over");
  first_.next.store(other.first_.next.exchange(nullptr));
}

//=== The thing itself ===----------------------------------------------------//

Composition::Composition(ComponentStore& store, ThingNumber thing)
  : store_(&store)
  , thing_(std::move(thing))
{
}

Composition::~Composition() noexcept { RemoveAll(); }

Composition::Composition(const Composition& other)
  : Composition(*other.store_)
{
  ShareAll(other);
}

auto Composition::operator=(const Composition& other) -> Composition&
{
  if (this != &other) {
    RemoveAll();
    store_ = other.store_;
    thing_ = kNoThingNumber;
    ShareAll(other);
  }
  return *this;
}

Composition::Composition(Composition&& other) noexcept
  : store_(other.store_)
  , thing_(std::move(other.thing_))
{
  entries_.TakeAllFrom(other.entries_);
}

auto Composition::operator=(Composition&& other) noexcept -> Composition&
{
  if (this != &other) {
    // The entries of other types stay with this thing: they are empty.
    RemoveAll();
    store_ = other.store_;
    thing_ = std::move(other.thing_);
    other.entries_.ForEach([&](Entry& theirs) -> void {
      auto& component = *theirs.component.load();
      PutIn(entries_.At(theirs.type), TakeOut(theirs), component);
    });
  }
  return *this;
}

Composition::Composition(const CloneOf& clone)
  : Composition(clone.store, clone.thing)
{
  // The other constructor has finished, so if this throws, the destructor runs.
  CloneAll(clone.original);
}

//=== Find ===----------------------------------------------------------------//

auto Composition::HasComponents() const noexcept -> bool
{
  return entries_.Last() != nullptr;
}

auto Composition::ExpectComponent(const TypeId type) const -> Component&
{
  auto* const component = ComponentAt(type);
  if (component == nullptr) {
    Refuse("{} has no component {}", GetTypeNamePretty(), NameOf(type));
  }
  return *component;
}

auto Composition::ExpectScopeOfStore(
  [[maybe_unused]] const ReadingScope& scope) const -> void
{
  DCHECK_F(scope.IsOf(store_->Readers()),
    "the reading scope is not one of the readers of the ComponentStore of {}",
    GetTypeNamePretty());
}

auto Composition::Reach(const TypeId type) const -> Reached
{
  const std::shared_lock lock(mutex_);
  if (ComponentAt(type) == nullptr) {
    return {};
  }
  const auto& entry = *entries_.Find(type);
  return {
    .home = &store_->HomeOf(*entry.part.description),
    .place = entry.part.place,
  };
}

template <typename Use, typename Access>
auto Composition::VisitComponentAt(
  const TypeId type, const Use& use, const Access& access) const -> bool
{
  // Whatever happens to the thing meanwhile, the component stays, and so does
  // all that it needs.
  const ReadingScope scope(store_->Readers(), "locked access to a component");
  for (;;) {
    const auto reached = Reach(type);
    if (reached.home == nullptr) {
      return false;
    }
    bool is_there { false };
    access(reached, [&](Component& component) -> void {
      // Somebody may have replaced it before the lock was there.
      is_there = ComponentAt(type) == &component;
      if (is_there) {
        use(component);
      }
    });
    if (is_there) {
      return true;
    }
  }
}

auto Composition::ReadComponentAt(const TypeId type,
  const std::function<void(const Component&)>& use) const -> bool
{
  return VisitComponentAt(
    type, use, [](const Reached& reached, const auto& visit) -> void {
      reached.home->Read(reached.place, visit);
    });
}

auto Composition::WriteComponentAt(
  const TypeId type, const std::function<void(Component&)>& use) -> bool
{
  return VisitComponentAt(
    type, use, [](const Reached& reached, const auto& visit) -> void {
      reached.home->Write(reached.place, visit);
    });
}

//=== What can be done ===----------------------------------------------------//

auto Composition::ExpectAllowed(const ComponentChange& change) const -> void
{
  if (Allows(change)) {
    return;
  }
  if (change.comes && change.goes) {
    Refuse("{} does not allow to replace {} by {}", GetTypeNamePretty(),
      NameOf(*change.goes), NameOf(*change.comes));
  }
  if (change.comes) {
    Refuse("{} does not allow to add {}", GetTypeNamePretty(),
      NameOf(*change.comes));
  }
  if (change.goes) {
    Refuse("{} does not allow to remove {}", GetTypeNamePretty(),
      NameOf(*change.goes));
  }
}

auto Composition::ExpectNeedsOf(
  const ComponentType& type, const std::optional<TypeId> leaving) const -> void
{
  for (const auto need : type.needs) {
    if (need == type.id) {
      throw ComponentError("Component cannot depend on itself");
    }
    if (std::ranges::count(type.needs, need) > 1) {
      throw ComponentError("Duplicate dependency detected");
    }
    if (need == leaving || ComponentAt(need) == nullptr) {
      Refuse("{} cannot have {}: it needs {}, which is missing",
        GetTypeNamePretty(), NameOf(type.id), NameOf(need));
    }
  }
}

auto Composition::ExpectCanAdd(const ComponentType& type) const -> void
{
  if (ComponentAt(type.id) != nullptr) {
    Refuse(
      "{} already has a component {}", GetTypeNamePretty(), NameOf(type.id));
  }
  ExpectNeedsOf(type, std::nullopt);
  ExpectAllowed({ .comes = type.id, .goes = std::nullopt });
}

auto Composition::ExpectCanRemove(const TypeId type) const -> void
{
  if (const auto needing = WhoNeeds(type); !needing.empty()) {
    Refuse("{} cannot lose {}: {} needs it", GetTypeNamePretty(), NameOf(type),
      NameOf(needing.front()->type));
  }
}

auto Composition::ExpectCanReplaceNow(
  const TypeId old_type, const ComponentType& type) const -> void
{
  const std::shared_lock lock(mutex_);
  ExpectCanReplace(old_type, type);
}

auto Composition::ExpectCanReplace(
  const TypeId old_type, const ComponentType& type) const -> void
{
  static_cast<void>(ExpectComponent(old_type));
  if (old_type != type.id) {
    if (ComponentAt(type.id) != nullptr) {
      Refuse(
        "{} already has a component {}", GetTypeNamePretty(), NameOf(type.id));
    }
    ExpectCanRemove(old_type);
  }
  ExpectNeedsOf(type, old_type);
  for (const auto* const entry : WhoNeeds(old_type)) {
    const auto& part = entry->part;
    if (store_->HomeOf(*part.description).IsShared(part.place)) {
      Refuse("{} cannot replace {}: {} needs it, and is shared with another "
             "thing",
        GetTypeNamePretty(), NameOf(old_type), NameOf(entry->type));
    }
  }
  ExpectAllowed({ .comes = type.id, .goes = old_type });
}

auto Composition::WhoNeeds(const TypeId type) const -> std::vector<Entry*>
{
  std::vector<Entry*> needing;
  entries_.ForEach([&](Entry& entry) -> void {
    if (Needs(*entry.part.description, type)) {
      needing.push_back(&entry);
    }
  });
  return needing;
}

//=== Change ===--------------------------------------------------------------//

auto Composition::AdoptComponent(const ComponentType& type,
  std::unique_ptr<Component> component) const -> NewComponent
{
  if (component == nullptr) {
    Refuse("{} expects a component {}, and gets none", GetTypeNamePretty(),
      NameOf(type.id));
  }
  if (component->GetTypeId() != type.id) {
    Refuse("{} expects a component {}, and gets {}", GetTypeNamePretty(),
      NameOf(type.id), component->GetTypeNamePretty());
  }
  return store_->HomeOf(type).Adopt(std::move(component));
}

auto Composition::Add(const ComponentType& type, NewComponent component)
  -> Component&
{
  store_->ExpectOwner();
  const std::unique_lock lock(mutex_);
  ExpectCanAdd(type);
  auto& result = component.Get();
  auto& entry = entries_.At(type.id);
  PutIn(entry, Prepare(type, component), result);
  return result;
}

auto Composition::Remove(const TypeId type) -> void
{
  store_->ExpectOwner();
  std::unique_lock lock(mutex_);
  if (ComponentAt(type) == nullptr) {
    return;
  }
  ExpectCanRemove(type);
  ExpectAllowed({ .comes = std::nullopt, .goes = type });
  const auto leaving = TakeOut(*entries_.Find(type));
  lock.unlock(); // its destructor may ask this thing
  LetGo(leaving);
}

auto Composition::Replace(const TypeId old_type, const ComponentType& type,
  NewComponent component) -> Component&
{
  store_->ExpectOwner();
  auto& result = component.Get();
  EntryShare leaving;
  {
    const auto locks = LockToReplace(old_type);
    ExpectCanReplace(old_type, type);
    auto& entry = entries_.At(type.id);
    auto arriving = Prepare(type, component);

    leaving = TakeOut(*entries_.Find(old_type));
    PutIn(entry, std::move(arriving), result);
    entries_.ForEach([&](const Entry& other) -> void {
      if (Needs(*other.part.description, type.id)) {
        TellOfItsNeeds(*other.component);
      }
    });
  }
  LetGo(leaving); // without a lock: its destructor may ask this thing
  return result;
}

auto Composition::LockToReplace(const TypeId type) const -> ReplaceLocks
{
  // While this waits, other threads may take away the components whose locks
  // these are. They stay in memory until it has the locks.
  const ReadingScope scope(store_->Readers(), "to replace a component");
  for (;;) {
    const auto wanted = [&] -> auto {
      const std::shared_lock lock(mutex_);
      return ContentLocksOfThoseWhoNeed(type);
    }();
    auto contents = LockAll(wanted);
    Lock entries(mutex_);
    if (ContentLocksOfThoseWhoNeed(type) == wanted) {
      return {
        .entries = std::move(entries),
        .contents = std::move(contents),
      };
    }
  }
}

auto Composition::ContentLocksOfThoseWhoNeed(const TypeId type) const
  -> std::vector<std::shared_mutex*>
{
  std::vector<std::shared_mutex*> locks;
  entries_.ForEach([&](const Entry& entry) -> void {
    const auto& part = entry.part;
    if (Needs(*part.description, type)) {
      locks.push_back(
        &store_->HomeOf(*part.description).ContentLockOf(part.place));
    }
  });
  std::ranges::sort(locks);
  const auto repeated = std::ranges::unique(locks);
  locks.erase(repeated.begin(), repeated.end());
  return locks;
}

auto Composition::Share(const TypeId type, const Composition& from)
  -> Component&
{
  store_->ExpectOwner();
  if (store_ != from.store_) {
    Refuse("{} cannot share {} with a thing of another ComponentStore",
      GetTypeNamePretty(), NameOf(type));
  }
  if (this == &from) {
    Refuse("{} cannot share {} with itself", GetTypeNamePretty(), NameOf(type));
  }
  const std::scoped_lock lock(mutex_, from.mutex_);
  static_cast<void>(from.ExpectComponent(type));
  const auto& theirs = *from.entries_.Find(type);
  const auto& description = *theirs.part.description;
  ExpectCanAdd(description);
  for (const auto need : description.needs) {
    if (ComponentAt(need) != from.ComponentAt(need)) {
      Refuse("{} cannot share {}: it needs {}, and both have a different one",
        GetTypeNamePretty(), NameOf(type), NameOf(need));
    }
  }
  ShareInto(entries_.At(type), theirs);
  return *theirs.component;
}

auto Composition::Prepare(
  const ComponentType& type, NewComponent& component) const -> EntryShare
{
  if (!type.needs.empty()) {
    TellOfItsNeeds(component.Get());
  }
  auto row = AddToList(type, component.Get());
  return {
    .description = &type,
    .place = component.Publish(),
    .row = std::move(row),
  };
}

auto Composition::AddToList(
  const ComponentType& type, Component& component) const -> ResourceHandle
{
  if (!type.is_listed || !thing_.IsValid()) {
    return ResourceHandle(ResourceHandle::kInvalidIndex);
  }
  return store_->AddToList(type.id, thing_, component);
}

auto Composition::TakeOut(Entry& entry) -> EntryShare
{
  entry.component.store(nullptr);
  return std::exchange(entry.part, {});
}

auto Composition::PutIn(Entry& entry, EntryShare part, Component& component)
  -> void
{
  const auto type = part.description->id;
  entry.part = std::move(part);
  entry.component.store(&component);
  entry.type.store(type, std::memory_order_release);
}

auto Composition::OnRemoved() -> void
{
  std::vector<EntryShare> listed;
  {
    const std::unique_lock lock(mutex_);
    thing_ = kNoThingNumber; // what is added from now on is not listed either
    entries_.ForEach([&](Entry& entry) -> void {
      if (entry.part.row.IsValid()) {
        listed.push_back(entry.part);
        entry.part.row.Invalidate();
      }
    });
  }
  for (const auto& part : listed) { // without a lock: destructors may run
    store_->RemoveFromList(part.description->id, part.row);
  }
}

auto Composition::LetGo(const EntryShare& part) const -> void
{
  if (part.row.IsValid()) {
    store_->RemoveFromList(part.description->id, part.row);
  }
  store_->HomeOf(*part.description).Release(part.place);
}

auto Composition::ShareInto(Entry& entry, const Entry& theirs) const -> void
{
  const auto& [description, place, their_row] = theirs.part;
  auto& component = *theirs.component.load();
  auto row = AddToList(*description, component);
  store_->HomeOf(*description).Share(place);
  PutIn(entry,
    { .description = description, .place = place, .row = std::move(row) },
    component);
}

auto Composition::TellOfItsNeeds(Component& component) const -> void
{
  component.UpdateDependencies(
    [this](const TypeId type) -> Component& { return ExpectComponent(type); });
}

//=== All components ===------------------------------------------------------//

auto Composition::ShareAll(const Composition& other) -> void
{
  const std::shared_lock lock(other.mutex_);
  other.entries_.ForEach([&](const Entry& theirs) -> void {
    ShareInto(entries_.At(theirs.type), theirs);
  });
}

auto Composition::CloneAll(const Composition& original) -> void
{
  store_->ExpectOwner();
  const std::shared_lock lock(original.mutex_);
  original.entries_.ForEach([&](const Entry& theirs) -> void {
    const auto& type = *theirs.part.description;
    const auto& component = *theirs.component.load();
    if (!component.IsCloneable()) {
      Refuse("{} cannot be cloned: its component {} cannot",
        original.GetTypeNamePretty(), NameOf(type.id));
    }
    auto& entry = entries_.At(type.id);
    auto clone = AdoptComponent(type, component.Clone());
    PutIn(entry, Prepare(type, clone), clone.Get());
  });
}

// If there is no memory left to note what waits for readers, the program ends.
// NOLINTNEXTLINE(bugprone-exception-escape)
auto Composition::RemoveAll() noexcept -> void
{
  // Backwards, so that a component goes before what it needs. A destructor may
  // still ask this thing, and even change it.
  while (auto* const last = entries_.Last()) {
    std::unique_lock lock(mutex_);
    const auto leaving = TakeOut(*last);
    lock.unlock(); // its destructor may ask this thing
    LetGo(leaving);
  }
}

//=== Show ===----------------------------------------------------------------//

auto Composition::Describe() const -> std::vector<std::string>
{
  const std::shared_lock lock(mutex_);
  std::vector<std::string> lines;
  entries_.ForEach([&](const Entry& entry) -> void {
    const auto& needs = entry.part.description->needs;
    lines.push_back(fmt::format("  [{}] {}{}{}", entry.type.load(),
      NameOf(entry.type), needs.empty() ? "" : ", needs ",
      fmt::join(needs | std::views::transform(NameOf), ", ")));
  });

  const auto* const metadata = ComponentAt(ObjectMetadata::ClassTypeId());
  lines.insert(lines.begin(),
    fmt::format("{} \"{}\" has {} components:", GetTypeNamePretty(),
      metadata != nullptr
        ? static_cast<const ObjectMetadata*>(metadata)->GetName()
        : std::string_view {},
      lines.size()));
  return lines;
}

auto Composition::PrintComponents(std::ostream& out) const -> void
{
  for (const auto& line : Describe()) {
    out << line << '\n';
  }
}

auto Composition::LogComponents() const -> void
{
  for (const auto& line : Describe()) {
    LOG_F(INFO, "{}", line);
  }
}
