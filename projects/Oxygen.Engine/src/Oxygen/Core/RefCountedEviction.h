//===----------------------------------------------------------------------===//
// Distributed under the 3-Clause BSD License. See accompanying file LICENSE or
// copy at https://opensource.org/licenses/BSD-3-Clause.
// SPDX-License-Identifier: BSD-3-Clause
//===----------------------------------------------------------------------===//

#pragma once

#include <cstddef>
#include <functional>
#include <list>
#include <optional>
#include <utility>

#include <Oxygen/Composition/TypeErased.h>
#include <Oxygen/Core/CachePolicyContract.h>

namespace oxygen {

template <typename K> struct RefCountedEviction {
  using KeyType = K;
  using ValueType = TypeErased;
  using RefcountType = std::size_t;
  struct EntryType {
    KeyType key;
    ValueType value;
    RefcountType ref_count { 0 };
  };
  using ContainerType = std::list<EntryType>;
  using IteratorType = typename ContainerType::iterator;
  using ConstIteratorType = typename ContainerType::const_iterator;
  using CostType = std::size_t;
  using CostFunction = std::function<size_t(const ValueType&)>;

  [[nodiscard]] auto Cost(const ValueType& value) const -> size_t
  {
    if (cost_fn_) {
      return cost_fn_(value);
    }
    return 1;
  }

  explicit RefCountedEviction(const CostType budget, CostFunction cost_fn = {})
    : budget_(budget)
    , cost_fn_(std::move(cost_fn))
  {
  }

  auto SetBudget(const CostType budget) -> void { budget_ = budget; }
  [[nodiscard]] auto Budget() const noexcept -> CostType { return budget_; }
  [[nodiscard]] auto Consumed() const noexcept -> CostType { return consumed_; }

  auto Clear() -> void
  {
    eviction_list_.clear();
    consumed_ = 0;
  }

  auto MakeEntry(const KeyType& key, const ValueType& value) const -> EntryType
  {
    return { .key = key, .value = value };
  }

  [[nodiscard]] auto IsEnd(const IteratorType& it) const noexcept -> bool
  {
    return it == eviction_list_.end();
  }

  auto Store(EntryType&& entry) -> IteratorType
  {
    entry.ref_count = 1;
    const CostType item_cost = Cost(entry.value);
    if ((budget_ != 0U) && consumed_ + item_cost > budget_) {
      return eviction_list_.end();
    }
    eviction_list_.emplace_front(std::move(entry));
    consumed_ += item_cost;
    return eviction_list_.begin();
  }

  auto Evict(IteratorType& it) -> std::optional<EntryType>
  {
    if (it->ref_count == 1) {
      consumed_ -= Cost(it->value);
      auto evicted_entry = *it;
      it = eviction_list_.erase(it);
      return evicted_entry;
    }
    return std::nullopt;
  }

  auto CheckOut(IteratorType& it) -> void { ++it->ref_count; }

  //! Retire a publication irrespective of outstanding usages.
  auto Erase(IteratorType& it) -> EntryType
  {
    auto retired = *it;
    consumed_ -= Cost(retired.value);
    it = eviction_list_.erase(it);
    return retired;
  }

  auto CheckIn(IteratorType& it) -> std::optional<EntryType>
  {
    auto& refcount = it->ref_count;
    if (refcount > 0) {
      --refcount;
      if (refcount == 0) {
        consumed_ -= Cost(it->value);
        auto evicted_entry = *it;
        it = eviction_list_.erase(it);
        return evicted_entry;
      }
    }
    return std::nullopt;
  }

  auto EnforceBudget(std::function<void(const K&)> /*erase_map*/)
    -> PolicyBudgetStatus
  {
    return PolicyBudgetStatus::kUnsatisfiedBestEffort;
  }

  auto TryReplace(IteratorType& it, const ValueType& value) -> bool
  {
    if (it->ref_count == 1) {
      const auto old_cost = Cost(it->value);
      const auto new_cost = Cost(value);
      if ((budget_ != 0) && (consumed_ - old_cost + new_cost > budget_)) {
        return false;
      }
      consumed_ = consumed_ - old_cost + new_cost;
      it->value = value;
      return true;
    }
    return false;
  }

  [[nodiscard]] auto KeyOf(const IteratorType& it) const -> const KeyType&
  {
    return it->key;
  }
  [[nodiscard]] auto ValueOf(const IteratorType& it) const -> const ValueType&
  {
    return it->value;
  }
  [[nodiscard]] auto RefCountOf(const IteratorType& it) const -> std::size_t
  {
    return it->ref_count;
  }
  [[nodiscard]] auto EntryKey(const EntryType& entry) const -> const KeyType&
  {
    return entry.key;
  }
  [[nodiscard]] auto EntryValue(const EntryType& entry) const
    -> const ValueType&
  {
    return entry.value;
  }

private:
  CostType budget_ {};
  CostType consumed_ { 0 };
  ContainerType eviction_list_;
  CostFunction cost_fn_;
};

} // namespace oxygen
