//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <mutex>
#include <utility>
#include <vector>

#include <Oxygen/Base/Logging.h>
#include <Oxygen/Base/ReadingDomain.h>

using oxygen::ItemKeeper;
using oxygen::ReadingDomain;
using oxygen::ReadingScope;

namespace {
std::atomic<std::uint64_t> next_domain_id { 1 }; // NOLINT(*-non-const-global-*)
} // namespace

ReadingDomain::ReadingDomain()
  : id_(next_domain_id.fetch_add(1))
{
}

// Scopes find records without a lock, so these are plain pointers.
// NOLINTBEGIN(cppcoreguidelines-owning-memory)

// NOLINTNEXTLINE(bugprone-exception-escape): only a broken lock could throw.
ReadingDomain::~ReadingDomain()
{
  Collect();
  DCHECK_F(retired_.empty(), "readers end, and {} items still wait for them",
    retired_.size());
  for (auto* record = records_.load(); record != nullptr;) {
    delete std::exchange(record, record->next);
  }
}

auto ReadingDomain::Retire(ItemKeeper& keeper, const ItemKeeper::Item item)
  -> void
{
  std::unique_lock lock(mutex_);
  Wait(keeper, item);
  Collect(lock);
}

auto ReadingDomain::RetireLater(ItemKeeper& keeper, const ItemKeeper::Item item)
  -> void
{
  const std::scoped_lock lock(mutex_);
  Wait(keeper, item);
}

auto ReadingDomain::Collect() -> void
{
  std::unique_lock lock(mutex_);
  Collect(lock);
}

auto ReadingDomain::Wait(ItemKeeper& keeper, const ItemKeeper::Item item)
  -> void
{
  retired_.push_back({
    .keeper = &keeper,
    .item = item,
    .when = now_.fetch_add(1),
  });
  WarnIfManyWait();
}

auto ReadingDomain::Collect(std::unique_lock<std::mutex>& lock) -> void
{
  while (!retired_.empty() && retired_.front().when < FindOldestScope().since) {
    const auto next = retired_.front();
    retired_.pop_front();
    destroying_.push_back(next.keeper);

    lock.unlock(); // the destructor may come back here
    next.keeper->Destroy(next.item);
    lock.lock();

    destroying_.erase(std::ranges::find(destroying_, next.keeper));
    destroyed_.notify_all();
  }
  if (retired_.empty()) {
    warned_ = false;
  }
}

auto ReadingDomain::CollectAllOf(ItemKeeper& keeper) -> void
{
  std::unique_lock lock(mutex_);
  for (;;) {
    const auto items = TakeAllOf(keeper);
    if (!items.empty()) {
      lock.unlock(); // the destructors may come back here
      for (const auto item : items) {
        keeper.Destroy(item);
      }
      lock.lock();
    } else if (std::ranges::contains(destroying_, &keeper)) {
      destroyed_.wait(lock);
    } else {
      return;
    }
  }
}

auto ReadingDomain::TakeAllOf(const ItemKeeper& keeper)
  -> std::vector<ItemKeeper::Item>
{
  std::vector<ItemKeeper::Item> items;
  std::erase_if(retired_, [&](const Retired& retired) -> bool {
    const auto is_of_keeper = retired.keeper == &keeper;
    if (is_of_keeper) {
      items.push_back(retired.item);
    }
    return is_of_keeper;
  });
  return items;
}

auto ReadingDomain::WaitingCount() const -> std::size_t
{
  const std::scoped_lock lock(mutex_);
  return retired_.size();
}

auto ReadingDomain::FindOldestScope() const -> OldestScope
{
  OldestScope oldest { .since = std::numeric_limits<Time>::max(), .name = "" };
  for (const auto* record = records_.load(); record != nullptr;
    record = record->next) {
    const auto since = record->since.load();
    if (since != kNoScope && since < oldest.since) {
      oldest = { .since = since, .name = record->name.load() };
    }
  }
  return oldest;
}

auto ReadingDomain::WarnIfManyWait() -> void
{
  if (warned_ || retired_.size() < kManyWaiting) {
    return;
  }
  warned_ = true;
  LOG_F(WARNING,
    "{} removed items stay in memory, because the reading scope `{}` is open",
    retired_.size(), FindOldestScope().name);
}

auto ReadingDomain::TakeRecord() -> Record&
{
  const auto try_take = [](Record& record) -> bool {
    auto is_used = false;
    return !record.used.load(std::memory_order_relaxed)
      && record.used.compare_exchange_strong(is_used, true);
  };

  // The record that this thread used last is nearly always free. The number of
  // the domain, and not its address, says whether the record is still there.
  thread_local Record* last { nullptr };
  thread_local std::uint64_t last_domain { 0 };
  if (last_domain == id_ && try_take(*last)) {
    return *last;
  }

  last_domain = id_;
  for (auto* record = records_.load(); record != nullptr;
    record = record->next) {
    if (try_take(*record)) {
      last = record;
      return *last;
    }
  }
  last = new Record;
  last->next = records_.load();
  while (!records_.compare_exchange_weak(last->next, last)) { }
  return *last;
}

// NOLINTEND(cppcoreguidelines-owning-memory)

ReadingScope::ReadingScope(ReadingDomain& domain, const char* const name)
  : domain_(&domain)
  , record_(&domain.TakeRecord())
{
  record_->name.store(name, std::memory_order_relaxed);
  // This has to stay sequentially consistent, as the removal of an item is:
  // either the removal sees this scope, or this scope sees the removal.
  record_->since.store(domain.now_.load());
}

ReadingScope::~ReadingScope()
{
  if (record_ != nullptr) {
    record_->since.store(ReadingDomain::kNoScope, std::memory_order_release);
    record_->used.store(false, std::memory_order_release);
  }
}
